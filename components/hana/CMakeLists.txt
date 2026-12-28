# What Muse reads (300 KB) goes in packed: the constants of the firmware and the letters (fonts.bin) have to be seen at one time (tools/room.py)
set(PACKED)
foreach(f README_vm.md PROGRAMS.md CAR.md NEWCAR.md ICONS.md HARDWARE.md standard.js hanadata.py hanacar.py)
    set(z "${CMAKE_CURRENT_BINARY_DIR}/packed/${f}")
    list(APPEND PACKED "${z}")
    if(NOT CMAKE_BUILD_EARLY_EXPANSION)
        idf_build_get_property(python PYTHON)
        execute_process(COMMAND ${python} "${CMAKE_CURRENT_LIST_DIR}/../../tools/pack.py" "${CMAKE_CURRENT_LIST_DIR}/${f}" "${z}" RESULT_VARIABLE bad)
        if(bad)
            message(FATAL_ERROR "tools/pack.py could not pack ${f}")
        endif()
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/${f}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/pack.py")
    endif()
endforeach()
idf_component_register(
    SRCS "hana_main.c" "hana_decode.c" "hana_elm.c" "hana_csv.c" "hana_rules.c" "hana_voice.c" "hana_loud.c" "hana_hear.c" "hana_ble.c" "hana_board.c" "hana_hw.c" "hana_chips.c" "hana_motion.c" "hana_pins.c" "hana_guard.c" "hana_tune.c" "hana_store.c" "hana_sync.c"
         "hana_trend.c" "hana_car.c" "hana_raw.c" "hana_pack.c" "hana_garage.c" "hana_all.c" "hana_hill.c" "hana_nmea.c" "hana_gps.c" "hana_collect.c" "hana_prog.c" "hana_vm.c"
         "hana_ui.c" "hana_font_big.c" "hana_font_mid.c" "hana_font_jp.c" "hana_font_title.c" "hana_font_text.c"
    INCLUDE_DIRS "include" "integration"
    REQUIRES canvas
    PRIV_REQUIRES main bt nvs_flash esp_netif esp_timer esp_driver_i2c esp_app_format esp_partition esp_rom muse_restart muse_gadget_ble esp_driver_i2s esp_driver_spi esp_driver_gpio esp_driver_ledc esp_driver_rmt esp_driver_uart esp_adc esp_lcd esp_psram spi_flash mbedtls
    EMBED_FILES ${PACKED}
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
if(DEFINED ENV{HANA_BENCH})      # 試験用の本体（build.sh）: 登録の承認を USB からできる
    target_compile_definitions(${COMPONENT_LIB} PRIVATE HANA_BENCH=1)
endif()
if(DEFINED ENV{HANA_EMULATE})   # エミュレーターで動かす本体（test/boards/emulate.py）: 部品との境目だけを、まねに差し替える
    set(FAKE "${CMAKE_CURRENT_LIST_DIR}/../../test/boards")
    target_sources(${COMPONENT_LIB} PRIVATE "${FAKE}/emulate.c" "${FAKE}/fake_chips.c")
    target_include_directories(${COMPONENT_LIB} PRIVATE "${FAKE}")
    foreach(f i2c_new_master_bus i2c_del_master_bus i2c_master_bus_add_device i2c_master_bus_rm_device i2c_master_transmit i2c_master_receive i2c_master_transmit_receive i2c_master_probe
              spi_bus_initialize esp_lcd_new_panel_io_spi i2s_new_channel i2s_channel_init_std_mode i2s_channel_init_pdm_rx_mode i2s_channel_register_event_callback i2s_channel_enable i2s_channel_disable
              i2s_del_channel i2s_channel_write i2s_channel_read nimble_port_init muse_bootguard_set_still_reachable muse_bootguard_set_reachable adc_calc_hw_calibration_code
              hana_ble_ready hana_ble_connect hana_ble_connected hana_ble_disconnect hana_ble_remember hana_ble_forget hana_ble_name hana_ble_interval_ms hana_ble_io)
        target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=${f}")
    endforeach()
endif()
# SDK を書き換えずに相乗りする所（hana_main.c の __wrap_）
foreach(f led_status_init led_status_set_state led_status_set_title muse_bootguard_console_word)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=${f}")
endforeach()
if(CONFIG_MUSE_GADGET_BLE_STANDALONE)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=mg_ble_init")
endif()
