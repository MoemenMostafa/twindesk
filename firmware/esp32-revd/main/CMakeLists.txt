# Rev D: the rev A ESP32 HID host (esp32-bt) + rev A's switching logic (km_core) + a two-host BLE HID
# peripheral (hogp). esp32-bt's link.c (UART to RP2040-A) is replaced by km_glue.c.
if(CONFIG_KM_PCS_VIA_C3)
    set(pc_src "pclink.c" "setup_dev.c")
else()
    set(pc_src "hogp.c" "ptr_track.c")
endif()
idf_component_register(
    SRCS "main.c" "status_led.c" "dev_watch.c" "${pc_src}" "km_glue.c" "keymap.c" "setup_os.c" "ptr_curves.c" "kbd_debounce.c" "idle_power.c"
         "../../esp32-bt/main/bt_gap.c" "../../esp32-bt/main/bt_hid.c" "../../esp32-bt/main/devices.c"
         "../../common/hid_parser.c" "../../common/km_proto.c" "../../common/signal_stat.c"
         "../../rp2040-a/src/km_core.c"
    INCLUDE_DIRS "." "../../esp32-bt/main" "../../common" "../../rp2040-a/src"
    REQUIRES bt nvs_flash esp_hid esp_timer driver esp_driver_uart esp_driver_gpio)
