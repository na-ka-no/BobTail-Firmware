/*
 * nakano 設定モジュール：診断（トラックボールの不具合切り分け用）
 *
 * トラックボールのドライバが出した移動イベントを数える。
 *   events が増える   → センサーとドライバは動いている。問題はその先（ZMK側の処理）
 *   events が 0 のまま → センサーとの通信か、ドライバの起動で止まっている
 *
 * SPDX-License-Identifier: MIT
 */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/input/input.h>

#include "cfg_channel.h"

#if DT_NODE_EXISTS(DT_NODELABEL(trackball)) && DT_NODE_HAS_COMPAT(DT_NODELABEL(trackball), nakano_pmw3610)
#include <pmw3610_diag.h>
#define HAVE_PMW3610_DIAG 1
#endif

#if DT_NODE_EXISTS(DT_NODELABEL(trackball))

static const struct device *const trackball = DEVICE_DT_GET(DT_NODELABEL(trackball));

static atomic_t event_count;
static atomic_t rel_x_sum;
static atomic_t rel_y_sum;
static atomic_t wheel_count;

static void trackball_event_cb(struct input_event *evt, void *user_data) {
    atomic_inc(&event_count);
    if (evt->type == INPUT_EV_REL) {
        switch (evt->code) {
        case INPUT_REL_X:
            atomic_add(&rel_x_sum, evt->value);
            break;
        case INPUT_REL_Y:
            atomic_add(&rel_y_sum, evt->value);
            break;
        case INPUT_REL_WHEEL:
        case INPUT_REL_HWHEEL:
            atomic_inc(&wheel_count);
            break;
        }
    }
}

INPUT_CALLBACK_DEFINE(trackball, trackball_event_cb, NULL);

void nakano_cfg_diag(char *reply, size_t size) {
#ifdef HAVE_PMW3610_DIAG
    struct pmw3610_diag d;
    pmw3610_diag_get(trackball, &d);
    snprintf(reply, size,
             "ok diag events=%ld x=%ld y=%ld wheel=%ld | step=%d err=%d ready=%d pid=0x%02x "
             "irq=%u reads=%u readerr=%d pin=%d mode=%s",
             (long)atomic_get(&event_count), (long)atomic_get(&rel_x_sum),
             (long)atomic_get(&rel_y_sum), (long)atomic_get(&wheel_count), d.init_step,
             d.init_err, d.ready, d.product_id, (unsigned)d.irq_count, (unsigned)d.report_count,
             d.last_report_err, d.motion_pin_active, d.edge_irq ? "edge" : "level");
#else
    snprintf(reply, size, "ok diag ready=%d events=%ld x=%ld y=%ld wheel=%ld",
             device_is_ready(trackball) ? 1 : 0, (long)atomic_get(&event_count),
             (long)atomic_get(&rel_x_sum), (long)atomic_get(&rel_y_sum),
             (long)atomic_get(&wheel_count));
#endif
}

#ifdef HAVE_PMW3610_DIAG
/* 撮った画像（tbframe）。1回の返事に 80 画素ずつ */
#define FRAME_CHUNK 80
static uint8_t frame[PMW3610_FRAME_PIXEL_COUNT];
static bool frame_valid;
#endif

int nakano_cfg_trackball_cmd(const char *cmd, char *reply, size_t size) {
#ifdef HAVE_PMW3610_DIAG
    if (!strcmp(cmd, "irq edge") || !strcmp(cmd, "irq level")) {
        pmw3610_diag_set_edge_irq(trackball, cmd[4] == 'e');
        snprintf(reply, size, "ok irq %s", cmd + 4);
        return 0;
    }
    if (!strcmp(cmd, "tbq")) {
        /* センサーの見え方（前回の tbq 以降）。設定アプリのメーター用 */
        struct pmw3610_quality q;
        pmw3610_diag_take_quality(trackball, &q);
        /* 画素の明るさ（読めなければ -1）。この命令はシステムのワークキューで動くので、
         * センサーの動きの読み取りと重ならない */
        uint8_t avg = 0, mx = 0, mn = 0;
        bool pix_ok = pmw3610_diag_read_pixels(trackball, &avg, &mx, &mn) == 0;
        snprintf(reply, size, "ok tbq %u %u %u %u %u %u %u %d %d %d %d", q.squal, q.shutter,
                 q.squal_min, q.squal_max, q.shutter_max, (unsigned)q.reads, (unsigned)q.dropped,
                 q.smart_state, pix_ok ? avg : -1, pix_ok ? mx : -1, pix_ok ? mn : -1);
        return 0;
    }
    if (!strcmp(cmd, "tbframe")) {
        /* センサーの画像を撮って、ここに置いておく（tbframe get で少しずつ読む） */
        int err = pmw3610_diag_capture_frame(trackball, frame);
        frame_valid = (err == 0);
        snprintf(reply, size, err ? "err tbframe %d" : "ok tbframe %d", err ? err : PMW3610_FRAME_PIXEL_COUNT);
        return 0;
    }
    if (!strncmp(cmd, "tbframe get ", 12)) {
        int off = atoi(cmd + 12);
        if (!frame_valid || off < 0 || off >= PMW3610_FRAME_PIXEL_COUNT) {
            snprintf(reply, size, "err tbframe get");
            return 0;
        }
        int n = MIN(FRAME_CHUNK, PMW3610_FRAME_PIXEL_COUNT - off);
        int w = snprintf(reply, size, "ok tbframe %d ", off);
        for (int i = 0; i < n && w + 2 < (int)size; i++) {
            w += snprintf(reply + w, size - w, "%02x", frame[off + i]);
        }
        return 0;
    }
    if (!strcmp(cmd, "laser") || !strncmp(cmd, "laser set ", 10)) {
        /* レーザー関係のレジスタ。切り替え（laser set <R_BIN_SEL_REG> <COMPL_RBIN_SEL>）は実験用ファームだけ */
        if (cmd[5] == ' ') {
#if IS_ENABLED(CONFIG_PMW3610_LASER_EXPERIMENT)
            int a = -1, b = -1;
            if (sscanf(cmd + 10, "%d %d", &a, &b) != 2 || a < 0 || a > 1 || b < 0 || b > 1) {
                snprintf(reply, size, "err laser set needs 0/1 0/1");
                return 0;
            }
            int err = pmw3610_laser_set_rbin(trackball, a, b);
            if (err) {
                snprintf(reply, size, "err laser %s", err == -EIO ? "fault reverted" : "failed");
                return 0;
            }
#else
            snprintf(reply, size, "err laser experiment not built");
            return 0;
#endif
        }
        struct pmw3610_laser l;
        if (pmw3610_laser_get(trackball, &l)) {
            snprintf(reply, size, "err laser read failed");
            return 0;
        }
        snprintf(reply, size, "ok laser 0x%02x 0x%02x %d %d %d", l.vcsel_ctl, l.lsr_control,
                 l.lp_valid, l.fault, l.experiment);
        return 0;
    }
    if (!strcmp(cmd, "tbinit")) {
        pmw3610_diag_restart(trackball);
        snprintf(reply, size, "ok tbinit (wait 1s, then diag)");
        return 0;
    }
#endif
    return -ENOENT;
}

#else

void nakano_cfg_diag(char *reply, size_t size) { snprintf(reply, size, "ok diag no-trackball"); }

int nakano_cfg_trackball_cmd(const char *cmd, char *reply, size_t size) { return -ENOENT; }

#endif
