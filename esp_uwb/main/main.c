/*
 * main.c —— UWB 定位中继 + 电子围栏判定（ESP32-S3）
 *
 * 移植自 STM32 工程「定位模块数据传输（stm32 1） - 3房间」，后按本次实验改造。
 *
 * 原流程：USART2(115200) 收 UWB 帧 → 每 500ms 判房间 → USART1(9600) 发 7 字节给 HC-08 → 手机
 * 现流程：UART1(115200) 收 UWB 帧 → 每 20ms(50Hz) 判电子围栏 → BLE Notify 发 7 字节给微信小程序
 *
 * HC-08 已彻底弃用；UART2 空出来预留给 IMU。
 *
 * 7 字节包：X高 X低 Y高 Y低 围栏内标志 报警标志 0x00
 *   pkt[4] = 1 表示目标在电子围栏矩形内
 *   pkt[5] = 1 表示报警（方向由 APP_FENCE_ALARM_WHEN_OUTSIDE 决定）
 */
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_log.h"
#include "esp_timer.h"

#include "app_config.h"
#include "uwb_packet.h"
#include "uwb_uart.h"
#include "ble_spp.h"
#include "out_port.h"
#include "imu_port.h"

static const char *TAG = APP_LOG_TAG;

#define APP_SEND_PERIOD_US  ((uint64_t)APP_SEND_PERIOD_MS * 1000ULL)

void app_main(void)
{
    ESP_LOGI(TAG, "==== UWB 定位中继启动（ESP32-S3 / IDF %s）====", IDF_VER);
    ESP_LOGI(TAG, "发送周期 %d ms（%d Hz）", APP_SEND_PERIOD_MS,
             1000 / APP_SEND_PERIOD_MS);
    ESP_LOGI(TAG, "7 字节包：X高 X低 Y高 Y低 围栏内标志 报警标志 0x00");
    ESP_LOGI(TAG, "电子围栏: x∈[%d,%d] y∈[%d,%d] cm（闭区间），报警方向=%s",
             FENCE_X1, FENCE_X2, FENCE_Y1, FENCE_Y2,
             APP_FENCE_ALARM_WHEN_OUTSIDE ? "离开围栏报警" : "进入围栏报警");
    ESP_LOGI(TAG, "锚点: A(%d,%d) B(%d,%d) C(%d,%d) D(%d,%d) cm",
             SITE_ANCHOR_A_X, SITE_ANCHOR_A_Y, SITE_ANCHOR_B_X, SITE_ANCHOR_B_Y,
             SITE_ANCHOR_C_X, SITE_ANCHOR_C_Y, SITE_ANCHOR_D_X, SITE_ANCHOR_D_Y);
#if APP_SELFTEST_XY
    ESP_LOGW(TAG, "自测模式已开启：坐标使用伪造值 (%d, %d)，不读 UWB 串口",
             APP_SELFTEST_X, APP_SELFTEST_Y);
#endif

    /* 1) UWB 串口（UART1） */
    uwb_uart_init();

    /* 2) IMU 串口预留（UART2，默认不启用） */
    imu_init();

    /* 3) BLE 从机（替代 HC-08） */
    ble_spp_start();

    uint64_t next_send_us = (uint64_t)esp_timer_get_time() + APP_SEND_PERIOD_US;
    uint32_t tick = 0;              /* 发送周期计数 */
    uint32_t sent_ok = 0;
    uint32_t sent_drop = 0;         /* 手机未连接/未订阅而丢弃 */
    uint32_t alarm_cnt = 0;         /* 处于报警状态的发送次数 */
    int64_t  next_status_us = esp_timer_get_time() + 5000000;  /* 5 秒一条摘要 */

    for (;;) {
        uint64_t now_us = (uint64_t)esp_timer_get_time();
        if (now_us < next_send_us) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        next_send_us += APP_SEND_PERIOD_US;

        tick++;

        /* ---------- 取坐标 ---------- */
        int16_t x = 0;
        int16_t y = 0;
        bool have_data;

#if APP_SELFTEST_XY
        /* 自测：坐标缓慢变化，便于用小程序观察区域切换。
         * 步长 20cm，x 在 100~480cm、y 在 120~300cm 间扫描，
         * 可覆盖 200cm 边界及围栏内外的点。
         * 先加到 int32_t 再回写，避免 int16_t 中间运算溢出（UB）。 */
        int32_t sx = (int32_t)APP_SELFTEST_X + (int32_t)(tick % 20) * 20;
        int32_t sy = (int32_t)APP_SELFTEST_Y + (int32_t)(tick % 10) * 20;
        if (sx > 32767) {
            sx = 32767;
        }
        if (sy > 32767) {
            sy = 32767;
        }
        x = (int16_t)sx;
        y = (int16_t)sy;
        have_data = true;
#else
        have_data = uwb_get_xy(&x, &y);
#endif

        if (!have_data) {
            /* (0,0) 是有效的围栏角点。定位无效时跳过本次发送，避免误报进入。 */
            int64_t now_t = esp_timer_get_time();
            static int64_t next_warn_us;
            if (now_t >= next_warn_us) {
                next_warn_us = now_t + 5000000;   /* 5 秒最多一条 */
                ESP_LOGW(TAG, "无有效定位，跳过发送（周期 %u，已收 %u 帧，未解算 %u 帧）",
                         (unsigned)tick, (unsigned)uwb_frame_count(), (unsigned)uwb_nofix_count());
            }
            continue;
        }

        /* ---------- 组包并发送 ---------- */
        uint8_t pkt[UWB_PACKET_LEN];
        uwb_build_packet(x, y, pkt);

        bool ok = out_send_packet(pkt, sizeof(pkt));
        if (ok) {
            sent_ok++;
        } else {
            sent_drop++;
        }
        if (pkt[5]) {
            alarm_cnt++;
        }

        /* ---------- 日志 ---------- */
#if APP_LOG_CSV
        /* 每次发送一条 TX 记录：围栏内标志/报警标志 + 坐标 + 实际发出的 7 字节 */
        ESP_LOGI(TAG, "TX,%u,%u,%u,%d,%d,%02X%02X%02X%02X%02X%02X%02X,%d",
                 (unsigned)(now_us / 1000),
                 (unsigned)pkt[4], (unsigned)pkt[5],
                 (int)x, (int)y,
                 pkt[0], pkt[1], pkt[2], pkt[3], pkt[4], pkt[5], pkt[6],
                 ok ? 1 : 0);

        /* 中文汇总固定每 5 秒一条（与发送频率解耦） */
        if (esp_timer_get_time() >= next_status_us) {
            next_status_us = esp_timer_get_time() + 5000000;
            ESP_LOGI(TAG,
                     "状态: 已发%u 丢弃%u 报警%u | 帧%u(基站%u 标签%u) CRC错%u 超时%u 未解算%u | BLE%s",
                     (unsigned)sent_ok, (unsigned)sent_drop, (unsigned)alarm_cnt,
                     (unsigned)uwb_frame_count(),
                     (unsigned)uwb_anchor_frame_count(),
                     (unsigned)uwb_tag_frame_count(),
                     (unsigned)uwb_crc_error_count(),
                     (unsigned)uwb_resync_count(),
                     (unsigned)uwb_nofix_count(),
                     ok ? "已发送" : (ble_spp_is_connected() ? "已连接未订阅" : "未连接"));
        }
#else
        ESP_LOGI(TAG,
                 "X=%d Y=%d 围栏内=%u 报警=%u | 包=%02X %02X %02X %02X %02X %02X %02X | "
                 "已发%u 丢弃%u 报警%u | 帧%u(基站%u 标签%u) CRC错%u 超时%u 未解算%u | BLE%s",
                 x, y, (unsigned)pkt[4], (unsigned)pkt[5],
                 pkt[0], pkt[1], pkt[2], pkt[3], pkt[4], pkt[5], pkt[6],
                 (unsigned)sent_ok, (unsigned)sent_drop, (unsigned)alarm_cnt,
                 (unsigned)uwb_frame_count(),
                 (unsigned)uwb_anchor_frame_count(),
                 (unsigned)uwb_tag_frame_count(),
                 (unsigned)uwb_crc_error_count(),
                 (unsigned)uwb_resync_count(),
                 (unsigned)uwb_nofix_count(),
                 ok ? "已发送" : (ble_spp_is_connected() ? "已连接未订阅" : "未连接"));
#endif
    }
}
