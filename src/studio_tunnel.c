/*
 * nakano 設定モジュール：ZMK Studio の通信を設定用 HID に通す
 *
 * ZMK Studio（キーマップの編集）は、本来 USB のシリアルか Bluetooth の専用サービスで通信する。
 * Windows のブラウザは、PC と Bluetooth でつながったキーボードの専用サービスに接続できないため、
 * 設定アプリが使っている設定用 HID（WebHID で開ける）に Studio の通信をそのまま通す。
 *
 * ZMK 本体の正式な拡張の仕組み（ZMK_RPC_TRANSPORT、zmk/studio/rpc.h）で「通り道」を1つ足している。
 * 中身（キーマップの読み書き、保存）は ZMK 本体の Studio がそのまま処理する。
 *
 * ZMK 本体は、PC への出力先（USB か Bluetooth）と同じ種類の通り道を1つだけ選ぶ。
 * そこで USB 用・Bluetooth 用の両方に、この通り道を名前順で先に並ぶように登録し、
 * 返事の送り先を次のように振り分ける：
 *   - 直前 30 秒以内に設定用 HID から Studio の通信が来ていた → 設定用 HID に返す
 *   - それ以外 → ZMK 本体の元の通り道（USB シリアル / Bluetooth 専用サービス）にそのまま渡す
 * これで zmk.studio（公式の Web 版）も今までどおり使える。
 *
 * SPDX-License-Identifier: MIT
 */

#include <errno.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/ring_buffer.h>

#include <zmk/studio/rpc.h>
#include <zmk/endpoints_types.h>

#include "cfg_channel.h"
#include "studio_tunnel.h"

LOG_MODULE_DECLARE(nakano_cfg, CONFIG_ZMK_LOG_LEVEL);

/* HID のレポート1つに入る Studio のバイト数 */
#define CHUNK (NAKANO_CFG_REPORT_SIZE - 1)
BUILD_ASSERT(CHUNK < NAKANO_TUNNEL_FLAG, "長さが最上位ビットにかからないこと");

/* 設定用 HID から来ていれば、この時間はそちらに返す */
#define ROUTE_HOLD_MS 30000

enum route {
    ROUTE_OFFICIAL = 0,
    ROUTE_USB = NAKANO_TUNNEL_USB,
    ROUTE_BLE = NAKANO_TUNNEL_BLE,
};

static atomic_t last_src;          /* 最後に Studio の通信が来た設定用 HID（0 = なし） */
static atomic_t last_rx_ms;        /* その時刻（k_uptime_get_32） */
static enum route msg_route;       /* 今送っている返事の送り先（返事1つごとに決める） */
static const struct zmk_rpc_transport *msg_official;

/* 受け取ったバイト列は一度ここに入れ、専用のワークキューで ZMK 本体の受信バッファに移す
 * （本体の受信バッファは小さいので、空くまで待つ必要がある。HID のコールバック内では待てない） */
RING_BUF_DECLARE(tunnel_rx_buf, 512);
static struct k_spinlock rx_lock;

K_THREAD_STACK_DEFINE(tunnel_stack, 1024);
static struct k_work_q tunnel_wq;
static struct k_work rx_work;
static struct k_work tx_work;

/* 設定用 HID が無い構成でもリンクできるように（あればそちらが使われる） */
__weak int nakano_cfg_hid_usb_write(const uint8_t *report) { return -ENODEV; }
__weak int nakano_cfg_hid_ble_write(const uint8_t *report) { return -ENODEV; }

/* ---- 受信 ---- */

void nakano_studio_tunnel_rx(enum nakano_tunnel_src src, const uint8_t *data, size_t len) {
    k_spinlock_key_t key = k_spin_lock(&rx_lock);
    uint32_t put = ring_buf_put(&tunnel_rx_buf, data, len);
    k_spin_unlock(&rx_lock, key);
    if (put < len) {
        LOG_WRN("studio tunnel rx buffer full, %u bytes dropped", (unsigned)(len - put));
    }
    atomic_set(&last_src, src);
    atomic_set(&last_rx_ms, (atomic_val_t)k_uptime_get_32());
    k_work_submit_to_queue(&tunnel_wq, &rx_work);
}

static void rx_work_handler(struct k_work *work) {
    struct ring_buf *dst = zmk_rpc_get_rx_buf();
    for (;;) {
        uint8_t tmp[32];
        k_spinlock_key_t key = k_spin_lock(&rx_lock);
        uint32_t n = ring_buf_peek(&tunnel_rx_buf, tmp, sizeof(tmp));
        k_spin_unlock(&rx_lock, key);
        if (n == 0) {
            return;
        }
        uint32_t done = 0;
        while (done < n) {
            uint32_t put = ring_buf_put(dst, tmp + done, n - done);
            if (put > 0) {
                done += put;
                zmk_rpc_rx_notify();
            } else {
                k_sleep(K_MSEC(1)); /* 本体が読み進めるのを待つ */
            }
        }
        key = k_spin_lock(&rx_lock);
        ring_buf_get(&tunnel_rx_buf, NULL, n);
        k_spin_unlock(&rx_lock, key);
    }
}

/* ---- 送信（設定用 HID へ） ---- */

static void tx_work_handler(struct k_work *work) {
    struct ring_buf *src = zmk_rpc_get_tx_buf();
    enum route r = msg_route;
    uint8_t report[NAKANO_CFG_REPORT_SIZE];

    for (;;) {
        memset(report, 0, sizeof(report));
        uint32_t n = ring_buf_get(src, &report[1], CHUNK);
        if (n == 0) {
            return;
        }
        report[0] = NAKANO_TUNNEL_FLAG | n;
        int err = (r == ROUTE_BLE) ? nakano_cfg_hid_ble_write(report)
                                   : nakano_cfg_hid_usb_write(report);
        if (err) {
            LOG_WRN("studio tunnel tx failed: %d", err);
        }
    }
}

/* ---- ZMK 本体の Studio から見た「通り道」 ---- */

/* 本体の元の通り道（自分以外で同じ種類のもの） */
extern struct zmk_rpc_transport a_nakano_usb_tunnel;
extern struct zmk_rpc_transport a_nakano_ble_tunnel;

static const struct zmk_rpc_transport *official_for(enum zmk_transport t) {
    STRUCT_SECTION_FOREACH(zmk_rpc_transport, tr) {
        if (tr->transport == t && tr != &a_nakano_usb_tunnel && tr != &a_nakano_ble_tunnel) {
            return tr;
        }
    }
    return NULL;
}

static void *decide_route(enum zmk_transport t) {
    int src = atomic_get(&last_src);
    uint32_t age = k_uptime_get_32() - (uint32_t)atomic_get(&last_rx_ms);
    if (src != 0 && age < ROUTE_HOLD_MS) {
        msg_route = (enum route)src;
        msg_official = NULL;
        return NULL;
    }
    msg_route = ROUTE_OFFICIAL;
    msg_official = official_for(t);
    return (msg_official && msg_official->tx_user_data) ? msg_official->tx_user_data() : NULL;
}

static void tunnel_tx_notify(struct ring_buf *buf, size_t added, bool msg_done, void *user_data) {
    if (msg_route == ROUTE_OFFICIAL) {
        if (msg_official) {
            msg_official->tx_notify(buf, added, msg_done, user_data);
        } else {
            /* 送り先がない。捨てないと本体が空くのを待ち続けてしまう */
            ring_buf_get(buf, NULL, ring_buf_size_get(buf));
        }
        return;
    }
    if (msg_done || ring_buf_size_get(buf) >= CHUNK) {
        k_work_submit_to_queue(&tunnel_wq, &tx_work);
    }
}

static int start_official(enum zmk_transport t) {
    const struct zmk_rpc_transport *o = official_for(t);
    return (o && o->rx_start) ? o->rx_start() : 0;
}

static int stop_official(enum zmk_transport t) {
    const struct zmk_rpc_transport *o = official_for(t);
    return (o && o->rx_stop) ? o->rx_stop() : 0;
}

static int usb_rx_start(void) { return start_official(ZMK_TRANSPORT_USB); }
static int usb_rx_stop(void) { return stop_official(ZMK_TRANSPORT_USB); }
static void *usb_tx_user_data(void) { return decide_route(ZMK_TRANSPORT_USB); }
static int ble_rx_start(void) { return start_official(ZMK_TRANSPORT_BLE); }
static int ble_rx_stop(void) { return stop_official(ZMK_TRANSPORT_BLE); }
static void *ble_tx_user_data(void) { return decide_route(ZMK_TRANSPORT_BLE); }

/* 名前の先頭を "a_" にして、本体の通り道（gatt, uart）より先に並べる（名前順に並ぶ） */
ZMK_RPC_TRANSPORT(a_nakano_usb_tunnel, ZMK_TRANSPORT_USB, usb_rx_start, usb_rx_stop,
                  usb_tx_user_data, tunnel_tx_notify);
ZMK_RPC_TRANSPORT(a_nakano_ble_tunnel, ZMK_TRANSPORT_BLE, ble_rx_start, ble_rx_stop,
                  ble_tx_user_data, tunnel_tx_notify);

static int tunnel_init(void) {
    k_work_queue_init(&tunnel_wq);
    k_work_queue_start(&tunnel_wq, tunnel_stack, K_THREAD_STACK_SIZEOF(tunnel_stack),
                       CONFIG_NAKANO_STUDIO_TUNNEL_PRIORITY, NULL);
    k_thread_name_set(&tunnel_wq.thread, "nakano_studio");
    k_work_init(&rx_work, rx_work_handler);
    k_work_init(&tx_work, tx_work_handler);
    return 0;
}

/* ZMK 本体の Studio の初期化（APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY）より前 */
SYS_INIT(tunnel_init, POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT);
