if(CONFIG_NAKANO_BATTERY_VOLTAGE_DIVIDER)
  zephyr_library()
  zephyr_library_sources(drivers/battery/nakano_battery_voltage_divider.c)
endif()
