# ハナスメーター: Muse Gadget SDK（変更は sdk-ble.patch だけ）に components/hana を足して 1 つのファームにする。
cmake_minimum_required(VERSION 3.16)
if(NOT DEFINED ENV{MUSE_SDK})
    message(FATAL_ERROR "MUSE_SDK（muse-gadget-sdk の場所）がない。build.sh から使う")
endif()
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/components")
set(PRODUCT_CONTROL_COMPONENT hana)
set(PRODUCT_CONTROL_EXTENSION_HEADER hana_control.h)
set(PRODUCT_CONTROL_EXTENSION_IMPL hana_control.inc)
include("$ENV{MUSE_SDK}/esp32/cmake/project.cmake")
idf_build_set_property(DEPENDENCIES_LOCK "dependencies.lock.${IDF_TARGET}")    # チップごとに分ける（入れ替えるたびに書き換わらないように）
# 通信間隔の変更を、iPhone とアダプタで同時に出せるように（NimBLE の既定は 1 件で、重なると断られる）
idf_build_set_property(COMPILE_DEFINITIONS "MYNEWT_VAL_BLE_GAP_MAX_PENDING_CONN_PARAM_UPDATE=3" APPEND)
project(hanasumeter)
include("$ENV{MUSE_SDK}/esp32/cmake/validate_config.cmake")

# 字の束は、Bluetooth 版では使わない区画（ota_1）に置く。idf.py flash でいっしょに書く（同じ中身なら --skip-flashed で飛ばせる）
if(CONFIG_MUSE_GADGET_BLE_STANDALONE AND NOT CONFIG_HOMEHUB_OTA_ENABLED AND NOT CONFIG_MUSE_GADGET_BLE_SMP)
    set(FONTPACK "${CMAKE_CURRENT_LIST_DIR}/components/canvas/fonts/fonts.bin")
    esptool_py_flash_to_partition(flash "ota_1" "${FONTPACK}")
    idf_component_get_property(main_args esptool_py FLASH_ARGS)
    idf_component_get_property(sub_args esptool_py FLASH_SUB_ARGS)
    esptool_py_flash_target(font-flash "${main_args}" "${sub_args}")    # 束だけ: idf.py font-flash
    esptool_py_flash_to_partition(font-flash "ota_1" "${FONTPACK}")
endif()
