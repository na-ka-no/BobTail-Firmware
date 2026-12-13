if(CONFIG_NAKANO_BATTERY_VOLTAGE_DIVIDER)
  zephyr_library()
  zephyr_library_sources(drivers/battery/nakano_battery_voltage_divider.c)
endif()

# ---------------------------------------------------------------------------
# 設定モジュール
#
# キー入力の通知を受け取る順番が大事なので、別ライブラリではなくアプリ本体（app）に組み込む。
# ZMK はリスナー（通知の受け手）を「リンクされる順」に呼ぶ。
#   - jis.c       … PC に送る直前（hid_listener）より前に動く必要がある → 先頭に置く
#   - combo_rt.c  … ZMK 本体のコンボと同じく「hold-tap の後、keymap の前」に置く必要がある
#                   → ZMK の src/keymap.c の直前に差し込む（下の関数）
# ---------------------------------------------------------------------------
function(nakano_place_combo_source)
  get_property(combo_src GLOBAL PROPERTY NAKANO_COMBO_SRC)
  get_target_property(srcs app SOURCES)
  set(out "")
  set(done FALSE)
  foreach(s IN LISTS srcs)
    if(NOT done AND s MATCHES "(^|/)src/keymap\\.c$")
      list(APPEND out ${combo_src})
      set(done TRUE)
    endif()
    list(APPEND out ${s})
  endforeach()
  if(NOT done)
    message(FATAL_ERROR "nakano: ZMK の src/keymap.c が見つからないため、コンボの処理を正しい順番に置けません")
  endif()
  set_property(TARGET app PROPERTY SOURCES ${out})
endfunction()

if(CONFIG_NAKANO_SETTINGS)
  target_sources(app PRIVATE
    src/cfg_settings.c
    src/jis.c
    src/tb_settings.c
    src/enc_behavior.c
  )
  set_property(GLOBAL PROPERTY NAKANO_COMBO_SRC ${CMAKE_CURRENT_LIST_DIR}/src/combo_rt.c)
  cmake_language(DEFER DIRECTORY ${APPLICATION_SOURCE_DIR} CALL nakano_place_combo_source)
endif()

if(CONFIG_NAKANO_CONFIG)
  target_sources(app PRIVATE
    src/cfg_core.c
    src/cfg_channel.c
    src/cfg_diag.c
  )
  target_sources_ifdef(CONFIG_NAKANO_CONFIG_HID_USB app PRIVATE src/cfg_hid_usb.c)
  target_sources_ifdef(CONFIG_NAKANO_CONFIG_HID_BLE app PRIVATE src/cfg_hid_ble.c)
  target_sources_ifdef(CONFIG_NAKANO_SLEEP app PRIVATE src/power.c)
  target_sources_ifdef(CONFIG_NAKANO_STUDIO_TUNNEL app PRIVATE src/studio_tunnel.c)
endif()
