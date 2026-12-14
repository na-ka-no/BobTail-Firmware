/*
 * nakano 設定モジュール：電池残量の計算のしかたを、電池ドライバ（nakano,battery-voltage-divider）に渡す
 *
 * SPDX-License-Identifier: MIT
 */

#include <zephyr/devicetree.h>

#include "cfg_settings.h"
#include "../drivers/battery/nakano_battery.h"

int nakano_battery_cfg_mode(void) { return nakano_setting_get(NS_BAT_MODE); }
int nakano_battery_cfg_min_mv(void) { return nakano_setting_get(NS_BAT_MIN_MV); }
int nakano_battery_cfg_max_mv(void) { return nakano_setting_get(NS_BAT_MAX_MV); }
int nakano_battery_cfg_avg(void) { return nakano_setting_get(NS_BAT_AVG); }

#if DT_HAS_COMPAT_STATUS_OKAY(nakano_battery_voltage_divider)
void nakano_battery_settings_changed(void) { nakano_battery_recompute(); }
#endif
