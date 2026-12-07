idf_component_register(
    SRCS "main.c"
         "ble_adv_scanner.c"
         "uart_link_esp32.c"
         "../../common/circular_buffer.c"
         "../../common/uart_frame_protocol.c"
    INCLUDE_DIRS "." "../../common"
    REQUIRES bt nvs_flash esp_driver_uart esp_driver_gpio esp_timer
)
