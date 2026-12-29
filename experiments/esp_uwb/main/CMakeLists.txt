idf_component_register(SRCS "led_marker.c" "log_switch.c" "main.c"
                            "uwb_packet.c"
                            "uwb_uart.c"
                            "ble_spp.c"
                            "out_port.c"
                            "imu_port.c"
                            "net_time.c"
                            "log_switch.c"
                            "led_marker.c"
                    INCLUDE_DIRS "."
                    # esp_driver_uart / esp_driver_gpio only exist since IDF 5.3.
                    # This machine runs IDF 5.1.2, where driver/uart.h and
                    # driver/gpio.h are provided by the "driver" component.
                    # On 5.3/5.4 "driver" is still kept as a backward-compatible
                    # umbrella component that publicly requires esp_driver_*,
                    # so "driver" builds on both 5.1 and 5.4.
                    # No esp_wifi / esp_netif needed any more: time comes from the PC.
                    # hal: 命令值守要直接读 UART0 硬件 FIFO（hal/uart_ll.h）。
                    REQUIRES nvs_flash bt esp_timer driver hal)
