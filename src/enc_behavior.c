/*
 * nakano 設定モジュール：エンコーダー（回したときの動作を設定アプリで切り替える）
 *
 * ZMK 本体の sensor-rotate と同じ仕組みで、キーマップの sensor-bindings に置いて使う。
 *   bindings には「時計回り, 反時計回り」の組を、動作の種類の数だけ並べる（enc.mode で選ぶ）
 *   enc.inv  … 向きを逆にする
 *   enc.taps … 1クリックあたり何回動作させるか
 *
 * 回転量を何クリック分かに換算する部分は ZMK の behavior_sensor_rotate_common.c（MIT）と同じ考え方。
 *
 * SPDX-License-Identifier: MIT
 */

#define DT_DRV_COMPAT nakano_behavior_sensor_rotate_runtime

#include <stdlib.h>

#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <drivers/behavior.h>
#include <zmk/behavior.h>
#include <zmk/behavior_queue.h>
#include <zmk/keymap.h>
#include <zmk/sensors.h>
#include <zmk/virtual_key_position.h>
#include <zmk/events/position_state_changed.h>

#include "cfg_settings.h"

LOG_MODULE_DECLARE(nakano_cfg, CONFIG_ZMK_LOG_LEVEL);

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

#define MAX_MODES 8

struct enc_rt_config {
    struct zmk_behavior_binding bindings[MAX_MODES * 2];
    int binding_count;
    int tap_ms;
};

struct enc_rt_data {
    struct sensor_value remainder[ZMK_KEYMAP_SENSORS_LEN][ZMK_KEYMAP_LAYERS_LEN];
    int triggers[ZMK_KEYMAP_SENSORS_LEN][ZMK_KEYMAP_LAYERS_LEN];
};

static int enc_accept_data(struct zmk_behavior_binding *binding,
                           struct zmk_behavior_binding_event event,
                           const struct zmk_sensor_config *sensor_config, size_t channel_data_size,
                           const struct zmk_sensor_channel_data *channel_data) {
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    struct enc_rt_data *data = dev->data;
    const struct sensor_value value = channel_data[0].value;
    int sensor_index = ZMK_SENSOR_POSITION_FROM_VIRTUAL_KEY_POSITION(event.position);
    int triggers;

    if (value.val1 == 0) {
        triggers = value.val2;
    } else {
        struct sensor_value remainder = data->remainder[sensor_index][event.layer];
        remainder.val1 += value.val1;
        remainder.val2 += value.val2;
        if (abs(remainder.val2) >= 1000000) {
            remainder.val1 += remainder.val2 / 1000000;
            remainder.val2 %= 1000000;
        }
        int trigger_degrees = 360 / sensor_config->triggers_per_rotation;
        triggers = remainder.val1 / trigger_degrees;
        remainder.val1 %= trigger_degrees;
        data->remainder[sensor_index][event.layer] = remainder;
    }

    data->triggers[sensor_index][event.layer] = triggers;
    return 0;
}

static int enc_process(struct zmk_behavior_binding *binding, struct zmk_behavior_binding_event event,
                       enum behavior_sensor_binding_process_mode mode) {
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    const struct enc_rt_config *cfg = dev->config;
    struct enc_rt_data *data = dev->data;
    const int sensor_index = ZMK_SENSOR_POSITION_FROM_VIRTUAL_KEY_POSITION(event.position);

    if (mode != BEHAVIOR_SENSOR_BINDING_PROCESS_MODE_TRIGGER) {
        data->triggers[sensor_index][event.layer] = 0;
        return ZMK_BEHAVIOR_TRANSPARENT;
    }

    int triggers = data->triggers[sensor_index][event.layer];
    if (triggers == 0) {
        return ZMK_BEHAVIOR_TRANSPARENT;
    }

    int modes = cfg->binding_count / 2;
    int m = nakano_setting_get(NS_ENC_MODE);
    if (m < 0 || m >= modes) {
        m = 0;
    }
    bool cw = triggers > 0;
    if (nakano_setting_get(NS_ENC_INV)) {
        cw = !cw;
    }
    struct zmk_behavior_binding b = cfg->bindings[m * 2 + (cw ? 0 : 1)];
    int count = abs(triggers) * nakano_setting_get(NS_ENC_TAPS);

#if IS_ENABLED(CONFIG_ZMK_SPLIT)
    event.source = ZMK_POSITION_STATE_CHANGE_SOURCE_LOCAL;
#endif

    for (int i = 0; i < count; i++) {
        zmk_behavior_queue_add(&event, b, true, cfg->tap_ms);
        zmk_behavior_queue_add(&event, b, false, 0);
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api enc_api = {
    .sensor_binding_accept_data = enc_accept_data,
    .sensor_binding_process = enc_process,
};

#define _ENTRY(idx, n)                                                                             \
    {                                                                                              \
        .behavior_dev = DEVICE_DT_NAME(DT_INST_PHANDLE_BY_IDX(n, bindings, idx)),                  \
        .param1 = COND_CODE_0(DT_INST_PHA_HAS_CELL_AT_IDX(n, bindings, idx, param1), (0),          \
                              (DT_INST_PHA_BY_IDX(n, bindings, idx, param1))),                     \
        .param2 = COND_CODE_0(DT_INST_PHA_HAS_CELL_AT_IDX(n, bindings, idx, param2), (0),          \
                              (DT_INST_PHA_BY_IDX(n, bindings, idx, param2))),                     \
    }

#define ENC_INST(n)                                                                                \
    BUILD_ASSERT(DT_INST_PROP_LEN(n, bindings) % 2 == 0 &&                                         \
                     DT_INST_PROP_LEN(n, bindings) <= MAX_MODES * 2,                               \
                 "bindings は「時計回り, 反時計回り」の組で、最大8組");                               \
    static const struct enc_rt_config enc_rt_config_##n = {                                        \
        .bindings = {LISTIFY(DT_INST_PROP_LEN(n, bindings), _ENTRY, (, ), n)},                     \
        .binding_count = DT_INST_PROP_LEN(n, bindings),                                            \
        .tap_ms = DT_INST_PROP_OR(n, tap_ms, 5),                                                   \
    };                                                                                             \
    static struct enc_rt_data enc_rt_data_##n = {};                                                \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, &enc_rt_data_##n, &enc_rt_config_##n, POST_KERNEL,      \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &enc_api);

DT_INST_FOREACH_STATUS_OKAY(ENC_INST)

#endif
