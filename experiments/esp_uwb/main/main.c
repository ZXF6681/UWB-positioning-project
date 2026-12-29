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
 *
 * 每次发包的串口日志（APP_LOG_CSV=1）：
 *   TX,<北京时间 HH:MM:SS.mmm>,<围栏内>,<报警>,<x>,<y>,<pkt14hex>,<ok>,A=<d>,B=<d>,...,F=<d>
 */
#include <stdio.h>
#include <time.h>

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
#include "net_time.h"
#include "log_switch.h"
#include "led_marker.h"

static const char *TAG = APP_LOG_TAG;

/* BLE 是否在本轮启动中实际运行（录制日志模式时为 false，供命令值守读取） */
volatile bool g_ble_active;

#define APP_SEND_PERIOD_US  ((uint64_t)APP_SEND_PERIOD_MS * 1000ULL)

/* 日志里打印前 N 个基站的测距（A~F） */
#define LOG_DIST_N  6

/* 把 A~F 六个基站的测距拼成 ",A=123,B=0,..."；顺带兼容 int 的格式化 */
static void format_distances(uint16_t dist[uwb_anchor_count()], char *out, size_t out_len)
{
    static const char names[] = "ABCDEF";
    size_t n = 0;

    out[0] = '\0';
#if APP_LOG_DIST_A_TO_F
    for (int i = 0; i < LOG_DIST_N; i++) {
        int w = snprintf(out + n, out_len - n, ",%c=%u", names[i], (unsigned)dist[i]);
        if (w < 0 || (size_t)w >= out_len - n) {
            break;
        }
        n += (size_t)w;
    }
#else
    (void)dist;
#endif
}

/* 把相对时间格式化成 "H:MM:SS.mmm"（时:分:秒.毫秒） */
static void format_stamp(char out[16])
{
    int h = 0, m = 0, s = 0, ms = 0;

    if (!net_time_now(&h, &m, &s, &ms)) {
        snprintf(out, 16, "--:--:--.---");
        return;
    }
    snprintf(out, 16, "%d:%02d:%02d.%03d", h, m, s, ms);
}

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
    ESP_LOGI(TAG, "时间: 相对秒表 时:分:秒.毫秒（0 点 = 上电/LOG_START，不依赖任何外部时钟）");
#if APP_ENABLE_BLE
    ESP_LOGI(TAG, "输出: BLE→手机（正常模式）+ 串口日志");
#else
    ESP_LOGI(TAG, "输出: 仅串口日志（BLE 关闭）");
#endif
#if APP_SELFTEST_XY
    ESP_LOGW(TAG, "自测模式已开启：坐标使用伪造值 (%d, %d)，不读 UWB 串口",
             APP_SELFTEST_X, APP_SELFTEST_Y);
#endif

    /* 1) 串口命令值守：现场可以发 MARK / LOG_OFF / LOG_ON */
    cmd_console_start();

    /* 2) UWB 串口（UART1） */
    uwb_uart_init();

    /* 3) IMU 串口预留（UART2，默认不启用） */
    imu_init();

    /* 4) 时间模块（相对秒表状态） */
    net_time_start();

    /* 5) BLE 从机（替代 HC-08）—— 录制日志模式下整块跳过，省电且减少干扰 */
#if APP_ENABLE_BLE
    g_ble_active = true;
    ble_spp_start();
    ESP_LOGI(TAG, "BLE 已启用（正常模式）：手机可连接并接收 7 字节包");
#else
    g_ble_active = false;
    ESP_LOGW(TAG, "BLE 已关闭（日志录制模式）：手机连不上是正常的");
#endif

    /* 6) LED 标记：录制中按 MARK / BOOT 键，闪灯 + 秒表归零 */
    led_marker_init();

    /* 7) 秒表进入“待启动”状态：上电后**不显示时间**，
     *    直到按下 BOOT 键（或发 MARK）才归零开始计时，且每轮只认第一次。
     *    开始新一轮实验前发 REARM（或重新上电）即可。 */
    ESP_LOGI(TAG, ">> 等待 BOOT 键：按下后开始计时（时间显示 --:--:--.--- 表示尚未开始）");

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
         * 先加到 int32_t 再回写，避免 int16_t 中间运算溢出（UB）。 */
        int32_t sx = (int32_t)APP_SELFTEST_X + (int32_t)(tick % 20) * 100;
        int32_t sy = (int32_t)APP_SELFTEST_Y + (int32_t)(tick % 10) * 100;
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
            /* 还没收到过任何合法 UWB 帧：与原 STM32 一致地从全 0 发包。
             * 50Hz 下 tick%10 只隔 200ms，改成按时间限速，避免刷屏。 */
            int64_t now_t = esp_timer_get_time();
            static int64_t next_warn_us;
            if (now_t >= next_warn_us) {
                next_warn_us = now_t + 5000000;   /* 5 秒最多一条 */
                ESP_LOGW(TAG, "尚未收到 UWB 数据（已尝试 %u 次），检查接线：UWB TX→GPIO%d",
                         (unsigned)tick, (int)APP_UWB_PIN_RX);
            }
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
        /* 时间戳：相对秒表 时:分:秒.毫秒（0 点 = LOG_START / 上电） */
        char stamp[16];
        format_stamp(stamp);

        /* 取 A~P 的测距值，这里只打印 A~F */
        uint16_t dist[uwb_anchor_count()];
        uwb_get_distances(dist);

        char dist_str[128];
        format_distances(dist, dist_str, sizeof(dist_str));

        /* 每次发送一条 TX 记录：相对时间 + 围栏内/报警标志 + 坐标 + 7 字节 + A~F 测距。
         * LOG_OFF 时可整体跳过，省下控制台带宽。 */
        if (log_enabled()) {
            ESP_LOGI(TAG, "TX,%s,%u,%u,%d,%d,%02X%02X%02X%02X%02X%02X%02X,%d%s",
                     stamp,
                     (unsigned)pkt[4], (unsigned)pkt[5],
                     (int)x, (int)y,
                     pkt[0], pkt[1], pkt[2], pkt[3], pkt[4], pkt[5], pkt[6],
                     ok ? 1 : 0, dist_str);
        }

        /* 中文汇总固定每 5 秒一条（与发送频率解耦，不受 LOG_OFF 影响） */
        if (esp_timer_get_time() >= next_status_us) {
            next_status_us = esp_timer_get_time() + 5000000;
            format_stamp(stamp);
            ESP_LOGI(TAG,
                     "状态[%s]: 已发%u 丢弃%u 报警%u | 帧%u(基站%u 标签%u) CRC错%u 超时%u 未解算%u | "
                     "秒表%s | 日志%s | BLE%s",
                     stamp,
                     (unsigned)sent_ok, (unsigned)sent_drop, (unsigned)alarm_cnt,
                     (unsigned)uwb_frame_count(),
                     (unsigned)uwb_anchor_frame_count(),
                     (unsigned)uwb_tag_frame_count(),
                     (unsigned)uwb_crc_error_count(),
                     (unsigned)uwb_resync_count(),
                     (unsigned)uwb_nofix_count(),
                     net_time_running() ? "运行中"
                                        : (net_time_armed() ? "等BOOT" : "已停止"),
                     log_enabled() ? "开" : "关",
                     g_ble_active
                         ? (ok ? "已发送" : (ble_spp_is_connected() ? "已连接未订阅" : "未连接"))
                         : "已禁用");
        }
#else
        char stamp[16];
        format_stamp(stamp);
        ESP_LOGI(TAG,
                 "[%s] X=%d Y=%d 围栏内=%u 报警=%u | 包=%02X %02X %02X %02X %02X %02X %02X | "
                 "已发%u 丢弃%u 报警%u | 帧%u(基站%u 标签%u) CRC错%u 超时%u 未解算%u | BLE%s",
                 stamp, x, y, (unsigned)pkt[4], (unsigned)pkt[5],
                 pkt[0], pkt[1], pkt[2], pkt[3], pkt[4], pkt[5], pkt[6],
                 (unsigned)sent_ok, (unsigned)sent_drop, (unsigned)alarm_cnt,
                 (unsigned)uwb_frame_count(),
                 (unsigned)uwb_anchor_frame_count(),
                 (unsigned)uwb_tag_frame_count(),
                 (unsigned)uwb_crc_error_count(),
                 (unsigned)uwb_resync_count(),
                 (unsigned)uwb_nofix_count(),
                 !g_ble_active ? "已禁用"
                               : (ok ? "已发送" : (ble_spp_is_connected() ? "已连接未订阅" : "未连接")));
#endif
    }
}
