/*
 * log_switch.c —— 运行期日志开关 + 串口命令值守
 *
 * 目的：
 *   串口控制台 460800，逐条 TX/RX 日志在 50 Hz 下会吃掉 10%~15% 带宽，
 *   再加上 UWB 每帧一条 RX 行，控制台很容易被写满（日志丢行、错乱）。
 *   现场需要“临时关掉日志”时，不必重新烧固件：在串口里发 LOG_OFF 即可。
 *
 *   ！！ 注意：BLE_ON / BLE_OFF 这类“重配射频”的命令只在【空闲、没有数据流】时
 *   执行。ESP32-S3 只有一个射频前端：NimBLE 协议栈一旦初始化，
 *   没有公开 API 能把它安全卸载（esp_bt_controller_disable/deinit 在 NimBLE 开启时
 *   帮助文档明确写着“not supported”）。所以 BLE 开关是**启动时决定**的（app_config.h
 *   里的 APP_ENABLE_BLE + NVS 里保存的状态，下次上电生效），运行中只允许切 LOG_ON/LOG_OFF。
 */
#include <string.h>
#include <ctype.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/ringbuf.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "driver/uart.h"
#include "hal/uart_ll.h"
#include "soc/uart_struct.h"

#include "app_config.h"
#include "log_switch.h"
#include "net_time.h"
#include "led_marker.h"

static const char *TAG = "CMD";

#define CMD_UART            UART_NUM_0         /* 控制台口，与 ESP_LOG 同一路 */
#define CMD_HW              UART_LL_GET_HW(CMD_UART)
#define CMD_RX_BUF          1024
#define CMD_LINE_MAX        64               /* 要容纳 SETTIME=2026-11-28 11:45:23.456 */

static volatile bool s_log_on = APP_LOG_ENABLE;

/* BLE 运行状态由 main.c 维护，这里只读取（见 main.c 的 ble_active_switch） */
extern volatile bool g_ble_active;

bool log_enabled(void)
{
    return s_log_on;
}

void log_switch_set(bool on)
{
    s_log_on = on;
}

/* ======================= 命令解析 ======================= */

static void exec_command(const char *line)
{
    char cmd[CMD_LINE_MAX];
    size_t n = strlen(line);
    size_t k = 0;

    /* 去掉空白，统一转大写 */
    for (size_t i = 0; i < n && k < sizeof(cmd) - 1; i++) {
        unsigned char c = (unsigned char)line[i];
        if (isspace(c)) {
            continue;
        }
        cmd[k++] = (char)toupper(c);
    }
    cmd[k] = '\0';

    if (cmd[0] == '\0') {
        return;
    }

    if (strcmp(cmd, "MARK") == 0 || strcmp(cmd, "T0") == 0) {
        /* 计时起点（与按 BOOT 键等价，同样每轮只生效一次） */
        led_marker_fire("SERIAL");

    } else if (strcmp(cmd, "REARM") == 0 || strcmp(cmd, "RESET") == 0) {
        /* 新一轮实验：回到“待启动”，时间重新显示 --:--:--.---，等待下一次 BOOT/MARK */
        net_time_rearm();
        log_switch_set(true);
        ESP_LOGW(TAG, ">> 已重新武装：时间隐藏，按 BOOT 键（或发 MARK）开始本轮计时");

    } else if (strcmp(cmd, "LOG_START") == 0 || strcmp(cmd, "START") == 0) {
        /* 兼容旧命令：等同 REARM + 立即触发一次 */
        net_time_rearm();
        log_switch_set(true);
        led_marker_fire("LOG_START(串口)");

    } else if (strcmp(cmd, "LOG_ON") == 0) {
        log_switch_set(true);
        ESP_LOGW(TAG, ">> 逐条日志已开启（秒表未归零，用 LOG_START 重新计时）");

    } else if (strcmp(cmd, "LOG_OFF") == 0) {
        log_switch_set(false);
        ESP_LOGW(TAG, ">> 逐条日志已关闭（5 秒状态行仍保留）");

    } else if (strcmp(cmd, "STATUS") == 0 || strcmp(cmd, "HELP") == 0) {
        int h = 0, m = 0, s = 0, ms = 0;
        bool run = net_time_now(&h, &m, &s, &ms);
        ESP_LOGW(TAG, ">> 日志=%s  秒表=%s", s_log_on ? "开" : "关",
                 run ? "运行中" : (net_time_armed() ? "待启动(等 BOOT)" : "已停止"));
        if (run) {
            ESP_LOGW(TAG, ">> 当前相对时间: %d:%02d:%02d.%03d", h, m, s, ms);
        }
        ESP_LOGW(TAG, ">> 可用命令: REARM(新一轮) / MARK(立即起点) / LOG_ON / LOG_OFF / STATUS");
    } else {
        ESP_LOGW(TAG, ">> 未识别命令 \"%s\"（支持: REARM / MARK / LOG_ON / LOG_OFF / STATUS）", cmd);
    }
}

/* ======================= 值守任务 ======================= */

static void cmd_console_task(void *arg)
{
    (void)arg;

    char line[CMD_LINE_MAX];
    size_t n = 0;

    for (;;) {
        /* ！！ 直接读 UART0 的硬件 FIFO（hal/uart_ll.h）。
         *
         * 为什么不直接用 uart_read_bytes：
         *   - 带超时会全程持有 UART 互斥锁，把控制台写日志堵死 -> 看门狗复位；
         *   - 控制台自己从不读 RX，RX 的 128 字节硬件 FIFO 会一直溢出，
         *     命令字节在进入驱动环形缓冲之前就被丢弃了。
         * 直接取 FIFO 里的字节，既不抢锁、也绕开「控制台不读 RX」的问题。
         * 每轮最多取 64 字节，顺便清空，防止积压。 */
        uint8_t chunk[64];
        int got = 0;
        uint32_t avail = uart_ll_get_rxfifo_len(CMD_HW);
        while (got < (int)sizeof(chunk) && avail > 0) {
            uart_ll_read_rxfifo(CMD_HW, &chunk[got], 1);
            got++;
            avail--;
        }
        if (got == 0) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        for (int k = 0; k < got; k++) {
            uint8_t c = chunk[k];
            if (c == '\r' || c == '\n') {
                if (n > 0) {
                    line[n] = '\0';
                    exec_command(line);
                    n = 0;
                }
            } else if (c < 0x20 || c > 0x7E) {
                /* 串口噪声/回显残渣，忽略 */
            } else if (n < sizeof(line) - 1) {
                line[n++] = (char)c;
            } else {
                n = 0;      /* 超长，丢弃 */
            }
        }
    }
}

void cmd_console_start(void)
{
    /* ！！ 不要在这里 uart_driver_install(UART_NUM_0)。
     * ESP-IDF 自己的控制台已经在 UART0 上装过驱动，再装会返回 ESP_ERR_INVALID_STATE；
     * 而控制台的 stdout 是直接写 UART0 寄存器的，不经过驱动队列，
     * 日志一多就会把“我们自己写进 TX 队列”的数据悄悄丢掉（表现为 SETTIME 命令不生效）。
     *
     * 正确做法：复用控制台已经装好的驱动，只读 RX、不碰写方向，且读取不阻塞
     * （见 cmd_console_task 里的注释）。 */

    xTaskCreate(cmd_console_task, "cmd", 3072, NULL, 3, NULL);
}
