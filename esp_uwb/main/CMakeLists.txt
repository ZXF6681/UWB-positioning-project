idf_component_register(SRCS "main.c"
                            "uwb_packet.c"
                            "uwb_uart.c"
                            "ble_spp.c"
                            "out_port.c"
                            "imu_port.c"
                    INCLUDE_DIRS "."
                    REQUIRES nvs_flash bt driver esp_timer)
