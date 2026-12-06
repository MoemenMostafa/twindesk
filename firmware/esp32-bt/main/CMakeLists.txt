# Shared protocol and HID parser are compiled in from ../common (not copied).
idf_component_register(
    SRCS "main.c" "link.c" "bt_gap.c" "bt_hid.c" "devices.c"
         "../../common/km_proto.c" "../../common/hid_parser.c"
    INCLUDE_DIRS "." "../../common"
    REQUIRES bt nvs_flash esp_hid driver)
