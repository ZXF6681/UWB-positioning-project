/*
 * imu_port.c —— IMU 预留实现
 *
 * 默认（APP_ENABLE_IMU_UART = 0）：什么都不做，UART2 保持未初始化。
 * 开启后（= 1）：按 app_config.h 约定的引脚/波特率初始化 UART2 并打日志，
 *   数据解析逻辑待真正接入 IMU 协议时再补。
 */
#include "driver/uart.h"
#include "esp_log.h"

#include "app_config.h"
#include "imu_port.h"

static const char *TAG = APP_LOG_TAG;

void imu_init(void)
{
#if APP_ENABLE_IMU_UART
    const uart_config_t cfg = {
        .baud_rate  = APP_IMU_BAUD,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    ESP_ERROR_CHECK(uart_driver_install(APP_IMU_UART, APP_IMU_RX_BUF_SIZE, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(APP_IMU_UART, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(APP_IMU_UART,
                                 APP_IMU_PIN_TX, APP_IMU_PIN_RX,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    ESP_LOGI(TAG, "IMU 串口预留已启用: UART%d TX=GPIO%d RX=GPIO%d @%d",
             (int)APP_IMU_UART, (int)APP_IMU_PIN_TX, (int)APP_IMU_PIN_RX,
             APP_IMU_BAUD);
#else
    /* 不初始化、不占资源：UART2 完整留给将来的 IMU */
    ESP_LOGI(TAG, "IMU 串口预留: UART%d TX=GPIO%d RX=GPIO%d @%d（未启用）",
             (int)APP_IMU_UART, (int)APP_IMU_PIN_TX, (int)APP_IMU_PIN_RX,
             APP_IMU_BAUD);
#endif
}

bool imu_read_latest(uint8_t *buf, uint16_t buf_len, uint16_t *out_len)
{
    (void)buf;
    (void)buf_len;
    (void)out_len;
    /* 预留：接入 IMU 后在此实现读取与解析 */
    return false;
}
