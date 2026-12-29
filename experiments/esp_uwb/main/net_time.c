/*
 * net_time.c —— 相对时间基准（秒表）
 *
 * 只做一件事：记录“秒表零点”，之后用 esp_timer 外推。
 *
 *   epoch_us = 零点时刻的 esp_timer_get_time()
 *   now_us   = esp_timer_get_time() - epoch_us
 *
 * esp_timer 是 ESP32 的硬件微秒计数器，直接读寄存器，不受 WiFi/BLE
 * 中断负载影响，也不会有系统时间被校时导致的跳变，因此：
 *   - 单调递增，永不倒退；
 *   - 50 Hz 输出下毫秒严格按 20 ms 步进；
 *   - 相对于真实时间的误差只有晶振本身（±20 ppm ≈ 每天 1.7 s）。
 *
 * 对“视频对时”来说更重要的是：**相对时间的 0 点可以由你精确指定**，
 * 只要把 LOG_START 和视频里的某个画面事件对上，整段数据就能换算到视频时间轴。
 */
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_log.h"
#include "esp_timer.h"

#include "net_time.h"

static const char *TAG = "TIME";

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static int64_t s_epoch_us;      /* 秒表零点（esp_timer 微秒） */
static bool    s_running;       /* 秒表是否已启动（启动后才显示时间） */
static bool    s_armed;         /* 本轮是否还允许被触发一次 */

void net_time_start(void)
{
    portENTER_CRITICAL(&s_lock);
    s_epoch_us = 0;
    s_running = false;          /* 待启动：显示 --:--:--.--- */
    s_armed = true;             /* 允许被触发一次 */
    portEXIT_CRITICAL(&s_lock);

    ESP_LOGI(TAG, "时间基准: 相对秒表，待启动（按 BOOT 键 / 发 MARK 开始计时）");
}

bool net_time_mark(int64_t tick_us, int64_t *t0_out)
{
    if (tick_us == 0) {
        tick_us = esp_timer_get_time();
    }

    portENTER_CRITICAL(&s_lock);
    bool armed = s_armed;
    if (armed) {
        s_armed = false;        /* 一次性：本轮只认第一次触发 */
        s_epoch_us = tick_us;
        s_running = true;
    }
    portEXIT_CRITICAL(&s_lock);

    if (armed && t0_out) {
        *t0_out = tick_us;
    }
    return armed;
}

void net_time_rearm(void)
{
    portENTER_CRITICAL(&s_lock);
    s_armed = true;
    s_running = false;          /* 回到"待启动"，时间显示 --:--:--.--- */
    s_epoch_us = 0;
    portEXIT_CRITICAL(&s_lock);
}

bool net_time_armed(void)
{
    bool a;
    portENTER_CRITICAL(&s_lock);
    a = s_armed;
    portEXIT_CRITICAL(&s_lock);
    return a;
}

int64_t net_time_restart(int64_t tick_us)
{
    if (tick_us == 0) {
        tick_us = esp_timer_get_time();
    }

    portENTER_CRITICAL(&s_lock);
    s_epoch_us = tick_us;
    s_running = true;
    portEXIT_CRITICAL(&s_lock);

    return tick_us;
}

bool net_time_running(void)
{
    bool r;
    portENTER_CRITICAL(&s_lock);
    r = s_running;
    portEXIT_CRITICAL(&s_lock);
    return r;
}

int64_t net_time_epoch_us(void)
{
    int64_t e;
    portENTER_CRITICAL(&s_lock);
    e = s_epoch_us;
    portEXIT_CRITICAL(&s_lock);
    return e;
}

bool net_time_now(int *hours, int *minutes, int *seconds, int *millis)
{
    int64_t epoch;
    bool running;

    portENTER_CRITICAL(&s_lock);
    epoch = s_epoch_us;
    running = s_running;
    portEXIT_CRITICAL(&s_lock);

    int64_t elapsed_us = running ? (esp_timer_get_time() - epoch) : 0;
    if (elapsed_us < 0) {
        elapsed_us = 0;         /* 理论上不会发生，防御一下 */
    }

    int64_t total_ms = elapsed_us / 1000;
    int64_t total_s  = total_ms / 1000;

    if (hours)   { *hours   = (int)(total_s / 3600); }
    if (minutes) { *minutes = (int)((total_s % 3600) / 60); }
    if (seconds) { *seconds = (int)(total_s % 60); }
    if (millis)  { *millis  = (int)(total_ms % 1000); }

    return running;
}
