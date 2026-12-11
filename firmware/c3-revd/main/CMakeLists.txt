idf_component_register(
    SRCS "main.c" "../../esp32-revd/main/hogp.c" "../../common/km_proto.c"
    INCLUDE_DIRS "." "../../esp32-revd/main" "../../common"
    REQUIRES bt nvs_flash esp_driver_uart esp_timer)
