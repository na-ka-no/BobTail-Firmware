/*
 * nakano 設定モジュール：マクロ（設定アプリで中身を書き換えられるマクロ）
 *
 * ZMK 本体のマクロ（zmk,behavior-macro）は、中身をキーマップに書いてファームを作り直す必要がある。
 * こちらは中身をキーボードのフラッシュに保存し、設定アプリから書き換える。
 * キーマップでは &nkmacro <番号>（1 から）で割り当てる。押したときに最後まで流す（離したときは何もしない）。
 *
 * 1つのマクロは「手順」の並び。手順の種類：
 *   1 = キーを押して離す（タップ）  値 = &kp と同じキーの値（修飾キー込み）
 *   2 = キーを押したままにする      値 = 同上
 *   3 = キーを離す                  値 = 同上
 *   4 = 待つ                        値 = ミリ秒
 * キーは ZMK 本体の &kp（key_press）を ZMK 本体の「behavior の順番待ち」（behavior_queue）で順に動かす。
 * ZMK 本体のマクロも同じ仕組みで動いている。
 *
 * SPDX-License-Identifier: MIT
 */

#define DT_DRV_COMPAT nakano_behavior_macro

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>

#include <drivers/behavior.h>
#include <zmk/behavior.h>
#include <zmk/behavior_queue.h>
#include <zmk/keymap.h>
#include <zmk/events/position_state_changed.h>

#include "macro_rt.h"

LOG_MODULE_DECLARE(nakano_cfg, CONFIG_ZMK_LOG_LEVEL);

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

#define SLOTS CONFIG_NAKANO_MACRO_SLOTS
#define STEPS CONFIG_NAKANO_MACRO_STEPS
#define NAME_MAX 16
#define WAIT_MAX 10000 /* 1回の「待つ」の上限（ミリ秒） */
#define TIME_MAX 1000  /* キーを押している時間・手順の間隔の上限（ミリ秒） */

enum {
    STEP_NONE = 0,
    STEP_TAP = 1,
    STEP_PRESS = 2,
    STEP_RELEASE = 3,
    STEP_WAIT = 4,
};

struct mstep {
    uint8_t type;
    uint32_t val;
} __packed;

struct mslot {
    uint16_t tap_ms;  /* タップでキーを押している時間 */
    uint16_t wait_ms; /* 手順と手順の間隔 */
    uint8_t count;
    uint8_t name_len;
    char name[NAME_MAX];
    struct mstep steps[STEPS];
} __packed;

BUILD_ASSERT(CONFIG_ZMK_BEHAVIORS_QUEUE_SIZE > STEPS * 2,
             "マクロの手順の上限の 2 倍より、CONFIG_ZMK_BEHAVIORS_QUEUE_SIZE を大きくしてください");

static struct mslot slots[SLOTS];
static struct mstep staging[STEPS]; /* 書き込み途中の手順（mac commit で確定） */

#define DEF_TAP_MS 30
#define DEF_WAIT_MS 15

static void slot_init(struct mslot *m) {
    memset(m, 0, sizeof(*m));
    m->tap_ms = DEF_TAP_MS;
    m->wait_ms = DEF_WAIT_MS;
}

static bool step_valid(const struct mstep *s) {
    switch (s->type) {
    case STEP_TAP:
    case STEP_PRESS:
    case STEP_RELEASE:
        return s->val != 0;
    case STEP_WAIT:
        return s->val <= WAIT_MAX;
    default:
        return false;
    }
}

/* ---- 実行 ---- */

/* nkmacro に書いた key-press = <&kp>; none = <&none>;（使っていない behavior はビルドで省かれるので、参照しておく） */
#define KP_NAME DEVICE_DT_NAME(DT_INST_PHANDLE(0, key_press))
#define NONE_NAME DEVICE_DT_NAME(DT_INST_PHANDLE(0, none))

/* i 番目の手順のすぐ後に続く「待つ」の合計 */
static uint32_t waits_after(const struct mslot *m, int i) {
    uint32_t w = 0;
    for (int k = i + 1; k < m->count && m->steps[k].type == STEP_WAIT; k++) {
        w += m->steps[k].val;
    }
    return w;
}

static int queue(const struct zmk_behavior_binding_event *ev, const char *dev, uint32_t val,
                 bool press, uint32_t wait) {
    struct zmk_behavior_binding b = {.behavior_dev = dev, .param1 = val};
    int err = zmk_behavior_queue_add(ev, b, press, wait);
    if (err) {
        LOG_ERR("macro: behavior queue full (%d), rest dropped", err);
    }
    return err;
}

static int run_slot(int n, struct zmk_behavior_binding_event event) {
    if (n < 1 || n > SLOTS) {
        return -EINVAL;
    }
    const struct mslot *m = &slots[n - 1];
#if IS_ENABLED(CONFIG_ZMK_SPLIT)
    event.source = ZMK_POSITION_STATE_CHANGE_SOURCE_LOCAL;
#endif
    /* 先頭の「待つ」は、何もしない behavior（&none）を待ち時間つきで入れる */
    int i = 0;
    uint32_t lead = 0;
    for (; i < m->count && m->steps[i].type == STEP_WAIT; i++) {
        lead += m->steps[i].val;
    }
    if (lead && queue(&event, NONE_NAME, 0, true, lead)) {
        return -ENOMEM;
    }
    for (; i < m->count; i++) {
        const struct mstep *s = &m->steps[i];
        uint32_t after = m->wait_ms + waits_after(m, i);
        int err = 0;
        switch (s->type) {
        case STEP_TAP:
            err = queue(&event, KP_NAME, s->val, true, m->tap_ms);
            if (!err) {
                err = queue(&event, KP_NAME, s->val, false, after);
            }
            break;
        case STEP_PRESS:
            err = queue(&event, KP_NAME, s->val, true, after);
            break;
        case STEP_RELEASE:
            err = queue(&event, KP_NAME, s->val, false, after);
            break;
        default:
            break; /* 待つ（前の手順に足してある） */
        }
        if (err) {
            return err;
        }
    }
    return 0;
}

static int on_pressed(struct zmk_behavior_binding *binding, struct zmk_behavior_binding_event event) {
    run_slot(binding->param1, event);
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_released(struct zmk_behavior_binding *binding,
                       struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
static const struct behavior_parameter_value_metadata param1_values[] = {
    {
        .display_name = "番号",
        .type = BEHAVIOR_PARAMETER_VALUE_TYPE_RANGE,
        .range = {.min = 1, .max = SLOTS},
    },
};
static const struct behavior_parameter_metadata_set param_sets[] = {{
    .param1_values = param1_values,
    .param1_values_len = ARRAY_SIZE(param1_values),
}};
static const struct behavior_parameter_metadata metadata = {
    .sets_len = ARRAY_SIZE(param_sets),
    .sets = param_sets,
};
#endif

static const struct behavior_driver_api macro_api = {
    .binding_pressed = on_pressed,
    .binding_released = on_released,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .parameter_metadata = &metadata,
#endif
};

static int macro_init(const struct device *dev) {
    for (int i = 0; i < SLOTS; i++) {
        slot_init(&slots[i]);
    }
#if CONFIG_NAKANO_MACRO_TEST_PRELOAD
    /* 試験用（tests/macro）：マクロ1 に「A をタップ、50ms 待つ、Shift を押したまま B をタップ、Shift を離す」 */
    struct mslot *m = &slots[0];
    m->steps[0] = (struct mstep){STEP_WAIT, 20};
    m->steps[1] = (struct mstep){STEP_TAP, 0x00070004};
    m->steps[2] = (struct mstep){STEP_WAIT, 50};
    m->steps[3] = (struct mstep){STEP_PRESS, 0x000700E1};
    m->steps[4] = (struct mstep){STEP_TAP, 0x00070005};
    m->steps[5] = (struct mstep){STEP_RELEASE, 0x000700E1};
    m->count = 6;
#endif
    return 0;
}

BEHAVIOR_DT_INST_DEFINE(0, macro_init, NULL, NULL, NULL, POST_KERNEL,
                        CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &macro_api);

/* ---- 保存 ---- */

#if IS_ENABLED(CONFIG_SETTINGS)
static void save_slot(int n) {
    char key[24];
    snprintf(key, sizeof(key), "nakano/mac/%d", n);
    const struct mslot *m = &slots[n - 1];
    int err = m->count || m->name_len ? settings_save_one(key, m, sizeof(*m)) : settings_delete(key);
    if (err) {
        LOG_ERR("macro save failed: %d", err);
    }
}

static int mac_settings_set(const char *name, size_t len, settings_read_cb read_cb, void *cb_arg) {
    int n = atoi(name);
    if (n < 1 || n > SLOTS || len != sizeof(struct mslot)) {
        return 0; /* 手順の数の上限を変えたファームでは読まない */
    }
    struct mslot m;
    if (read_cb(cb_arg, &m, sizeof(m)) != sizeof(m) || m.count > STEPS || m.name_len > NAME_MAX) {
        return 0;
    }
    for (int i = 0; i < m.count; i++) {
        if (!step_valid(&m.steps[i])) {
            return 0;
        }
    }
    slots[n - 1] = m;
    return 0;
}
SETTINGS_STATIC_HANDLER_DEFINE(nakano_mac, "nakano/mac", NULL, mac_settings_set, NULL, NULL);
#else
static void save_slot(int n) {}
#endif

/* ---- 設定アプリの命令 ---- */

static int hex_nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* 「-」は空。それ以外は 16 進（UTF-8 のバイト列） */
static int parse_name(const char *s, char *out) {
    if (!strcmp(s, "-")) {
        return 0;
    }
    size_t len = strlen(s);
    if (len % 2 || len / 2 > NAME_MAX) {
        return -EINVAL;
    }
    for (size_t i = 0; i < len / 2; i++) {
        int hi = hex_nibble(s[i * 2]), lo = hex_nibble(s[i * 2 + 1]);
        if (hi < 0 || lo < 0) {
            return -EINVAL;
        }
        out[i] = (char)(hi << 4 | lo);
    }
    return len / 2;
}

static int format_slot(int n, char *reply, size_t size) {
    const struct mslot *m = &slots[n - 1];
    int w = snprintf(reply, size, "ok mac %d %u %u %u ", n, m->tap_ms, m->wait_ms, m->count);
    if (!m->name_len) {
        return w + snprintf(reply + w, size - w, "-");
    }
    for (int i = 0; i < m->name_len && w + 3 < (int)size; i++) {
        w += snprintf(reply + w, size - w, "%02x", (uint8_t)m->name[i]);
    }
    return w;
}

/* 「種類:16進の値」 */
static int parse_step(const char *t, struct mstep *s) {
    char *end;
    unsigned long type = strtoul(t, &end, 10);
    if (*end != ':') {
        return -EINVAL;
    }
    unsigned long val = strtoul(end + 1, &end, 16);
    if (*end) {
        return -EINVAL;
    }
    s->type = type;
    s->val = val;
    return step_valid(s) ? 0 : -EINVAL;
}

static int next_num(char **saveptr, long *out) {
    char *t = strtok_r(NULL, " ", saveptr);
    char *end;
    if (!t) {
        return -EINVAL;
    }
    *out = strtol(t, &end, 10);
    return *end ? -EINVAL : 0;
}

int nakano_macro_cmd(char *args, char *reply, size_t size) {
    char *saveptr;
    char *verb = strtok_r(args, " ", &saveptr);
    if (!verb) {
        return snprintf(reply, size, "err mac syntax");
    }
    if (!strcmp(verb, "info")) {
        return snprintf(reply, size, "ok mac info %d %d %d %d", SLOTS, STEPS, NAME_MAX, WAIT_MAX);
    }
    if (!strcmp(verb, "begin")) {
        memset(staging, 0, sizeof(staging));
        return snprintf(reply, size, "ok mac begin");
    }
    if (!strcmp(verb, "put")) {
        /* put <開始位置> <種類:値> ... */
        long start;
        if (next_num(&saveptr, &start) || start < 0 || start >= STEPS) {
            return snprintf(reply, size, "err mac put start");
        }
        int i = start;
        for (char *t; (t = strtok_r(NULL, " ", &saveptr));) {
            if (i >= STEPS) {
                return snprintf(reply, size, "err mac too many steps");
            }
            if (parse_step(t, &staging[i])) {
                return snprintf(reply, size, "err mac bad step %d", i);
            }
            i++;
        }
        return snprintf(reply, size, "ok mac put %d", i);
    }

    long n;
    if (next_num(&saveptr, &n) || n < 1 || n > SLOTS) {
        return snprintf(reply, size, "err mac number");
    }
    if (!strcmp(verb, "get")) {
        return format_slot(n, reply, size);
    }
    if (!strcmp(verb, "steps")) {
        /* steps <番号> <開始位置> → ok mac steps <番号> <開始位置> 種類:値 ...（入りきらなければ最後に +<続き>） */
        long start = 0;
        char *t = strtok_r(NULL, " ", &saveptr);
        if (t) {
            start = atoi(t);
        }
        const struct mslot *m = &slots[n - 1];
        int w = snprintf(reply, size, "ok mac steps %ld %ld", n, start);
        for (int i = start; i < m->count; i++) {
            char tok[16];
            int l = snprintf(tok, sizeof(tok), " %u:%x", m->steps[i].type, m->steps[i].val);
            if (w + l + 5 >= (int)size) {
                snprintf(reply + w, size - w, " +%d", i);
                return 0;
            }
            memcpy(reply + w, tok, l + 1);
            w += l;
        }
        return w;
    }
    if (!strcmp(verb, "commit")) {
        /* commit <番号> <押している時間> <間隔> <手順の数> <名前（16進 / ->） */
        long tap, wait, count;
        if (next_num(&saveptr, &tap) || next_num(&saveptr, &wait) ||
            next_num(&saveptr, &count)) {
            return snprintf(reply, size, "err mac commit syntax");
        }
        char *nm = strtok_r(NULL, " ", &saveptr);
        if (tap < 1 || tap > TIME_MAX || wait < 0 || wait > TIME_MAX || count < 0 ||
            count > STEPS || !nm) {
            return snprintf(reply, size, "err mac out of range");
        }
        for (int i = 0; i < count; i++) {
            if (!step_valid(&staging[i])) {
                return snprintf(reply, size, "err mac bad step %d", i);
            }
        }
        char name[NAME_MAX];
        int nl = parse_name(nm, name);
        if (nl < 0) {
            return snprintf(reply, size, "err mac name");
        }
        struct mslot *m = &slots[n - 1];
        slot_init(m);
        m->tap_ms = tap;
        m->wait_ms = wait;
        m->count = count;
        m->name_len = nl;
        memcpy(m->name, name, nl);
        memcpy(m->steps, staging, sizeof(struct mstep) * count);
        save_slot(n);
        return format_slot(n, reply, size);
    }
    if (!strcmp(verb, "clear")) {
        slot_init(&slots[n - 1]);
        save_slot(n);
        return format_slot(n, reply, size);
    }
    if (!strcmp(verb, "run")) {
        /* 設定アプリの「試す」。キーボードのキーを押したときと同じように流す */
        struct zmk_behavior_binding_event ev = {
            .layer = zmk_keymap_layer_default(), .position = 0, .timestamp = k_uptime_get()};
        int err = run_slot(n, ev);
        return err ? snprintf(reply, size, "err mac run %d", err)
                   : snprintf(reply, size, "ok mac run %ld", n);
    }
    return snprintf(reply, size, "err mac syntax");
}

#else

int nakano_macro_cmd(char *args, char *reply, size_t size) {
    return snprintf(reply, size, "err mac not supported");
}

#endif
