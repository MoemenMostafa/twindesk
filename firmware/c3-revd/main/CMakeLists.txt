idf_component_register(
    SRCS "main.c" "os_detect.c" "esp_bridge.c" "bridge_esc.c" "clip_xfer.c" "clip_hub.c" "clip_type.c" "../../esp32-revd/main/keymap.c" "../../esp32-revd/main/hogp.c" "../../esp32-revd/main/ptr_track.c" "../../common/km_proto.c" "../../common/signal_stat.c"
    INCLUDE_DIRS "." "../../esp32-revd/main" "../../common"
    REQUIRES bt nvs_flash esp_driver_uart esp_driver_gpio esp_driver_usb_serial_jtag esp_timer)
# Shared clipboard (hogp.c): only in this two-chip build.
target_compile_definitions(${COMPONENT_LIB} PRIVATE HOGP_CLIP=1)
