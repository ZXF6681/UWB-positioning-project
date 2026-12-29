/*
 * led_marker.c —— 计时起点标记：秒表归零 + LED 闪 + BOOT 键触发
 *
 * 一、为什么用 LED
 *   实验要和手机视频对齐，最稳的办法是“画面里能看到的事件”。
 *   按下标记 -> LED 亮 -> 视频里找到灯亮的那一帧 -> 它就是 t=0。
 *   误差只剩一帧（30 fps ≈ 33 ms），远小于人工看时间水印。
 *
 * 二、LED 的选择（关键）
 *   本机 IDF 5.1.2 没有 espressif/led_strip 组件（那是 5.2 之后才进 IDF 的），
 *   所以这里**不强依赖具体灯型**：
 *     APP_LED_TYPE = 0  : 普通 GPIO 驱动的 LED（高电平亮），零依赖、一定能量
 *     APP_LED_TYPE = 1  : WS2812 类 RGB 灯（用 RMT 直接发时序，不依赖 led_strip）
 *   引脚在 app_config.h 的 APP_LED_GPIO 里配，默认 GPIO48（S3-DevKitC 的 RGB 灯）。
 *
 * 三、时序保证
 *   led_marker_fire() 里先取 esp_timer 时间戳（= 零点），
 *   用同一个时间戳归零秒表，再点亮 LED、打日志。
 *   零点与灯亮之间只隔几次函数调用（< 1 ms）。
 *
 * 四、触发方式
 *   - 串口命令 MARK（tools\mark.py 会发）；
 *   - 按板子 BOOT 键（GPIO0，低电平有效），无需 PC 配合。
 */
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "driver/gpio.h"

#include "app_config.h"
#include "net_time.h"
#include "led_marker.h"

static const char *TAG = "MARK";

/* ======================= LED ======================= */

#if APP_LED_TYPE == 1
/* ---- WS2812 时序（RMT 方式，仅作“亮一下”用，不追求精确颜色） ---- */
#include "driver/rmt_tx.h"

#define WS2812_RES_HZ        10000000    /* 10 MHz 分辨率 */

#define WS2812_NS(hz, ns)    ((uint16_t)(((uint64_t)(ns) * (hz)) / 1000000000ULL))

static rmt_channel_handle_t s_rmt_chan;
static rmt_encoder_handle_t s_rmt_enc;
static bool                 s_ws_inited;

static void ws2812_send(uint8_t r, uint8_t g, uint8_t b)
{
    if (!s_ws_inited) {
        rmt_tx_channel_config_t ch_cfg = {
            .gpio_num = APP_LED_GPIO,
            .clk_src = RMT_CLK_SRC_DEFAULT,
            .resolution_hz = WS2812_RES_HZ,
            .mem_block_symbols = 64,
            .trans_queue_depth = 4,
        };
        if (rmt_new_tx_channel(&ch_cfg, &s_rmt_chan) != ESP_OK ||
            rmt_enable(s_rmt_chan) != ESP_OK) {
            ESP_LOGE(TAG, "RMT 初始化失败，LED 不可用");
            return;
        }
        rmt_bytes_encoder_config_t enc_cfg = {
            .bit0 = { .level0 = 1, .duration0 = WS2812_NS(WS2812_RES_HZ, 350),
                      .level1 = 0, .duration1 = WS2812_NS(WS2812_RES_HZ, 800) },
            .bit1 = { .level0 = 1, .duration0 = WS2812_NS(WS2812_RES_HZ, 900),
                      .level1 = 0, .duration1 = WS2812_NS(WS2812_RES_HZ, 300) },
            .flags.msb_first = 1,
        };
        if (rmt_new_bytes_encoder(&enc_cfg, &s_rmt_enc) != ESP_OK) {
            ESP_LOGE(TAG, "RMT 编码器创建失败，LED 不可用");
            return;
        }
        s_ws_inited = true;
    }

    /* WS2812 的顺序是 G,R,B，每字节高位先发 */
    uint8_t grb[3] = { g, r, b };
    rmt_transmit_config_t tx_cfg = { .loop_count = 0 };
    rmt_transmit(s_rmt_chan, s_rmt_enc, grb, sizeof(grb), &tx_cfg);
    rmt_tx_wait_all_done(s_rmt_chan, pdMS_TO_TICKS(20));
}

static void led_set(bool on)
{
    ws2812_send(on ? 255 : 0, on ? 255 : 0, on ? 255 : 0);   /* 白色 */
}

#else
/* ---- 普通 GPIO LED ---- */
static void led_set(bool on)
{
    gpio_set_level(APP_LED_GPIO, on ? 1 : 0);
}
#endif /* APP_LED_TYPE */

static void led_init(void)
{
#if APP_LED_TYPE == 1
    /* WS2812 的引脚由 RMT 接管，这里不动 */
    (void)0;
#else
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << APP_LED_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io);
    led_set(false);
#endif
}

/* LED 闪一下：后台任务控制时长，不阻塞调用者（避免卡住 50 Hz 主循环和命令任务） */
static volatile int64_t s_led_off_at_us;

static void led_blink_task(void *arg)
{
    (void)arg;
    bool lit = false;

    for (;;) {
        int64_t now = esp_timer_get_time();
        int64_t off_at = s_led_off_at_us;

        if (off_at > now) {
            if (!lit) {
                led_set(true);
                lit = true;
            }
        } else if (lit) {
            led_set(false);
            lit = false;
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

/* ======================= 标记 ======================= */

int64_t led_marker_fire(const char *source)
{
    /* 1) 取零点 —— 这是整个链路唯一的时间来源 */
    int64_t tick = esp_timer_get_time();

    /* 2) 一次性触发：本轮已经按过就直接忽略（不闪灯、不改时间） */
    int64_t t0 = 0;
    if (!net_time_mark(tick, &t0)) {
        ESP_LOGW(TAG, ">> 忽略 %s：本轮计时已启动（每轮只允许触发一次，"
                      "重新开始请发 REARM）",
                 source ? source : "?");
        return 0;
    }

    /* 3) 点亮 LED：零点与灯亮之间只有几次函数调用（< 1 ms） */
    s_led_off_at_us = t0 + (int64_t)APP_LED_MARK_MS * 1000;

    /* 4) 日志标记（此刻秒表刚归零，所以固定写 0:00:00.000） */
    ESP_LOGW(TAG, ">> MARK,%s,t=0:00:00.000,tick=%lldus",
             source ? source : "?", (long long)t0);

    return t0;
}

/* ======================= BOOT 键 ======================= */

#if APP_LED_BOOT_BUTTON
static void boot_button_task(void *arg)
{
    (void)arg;

    const gpio_num_t btn = APP_BOOT_GPIO;
    int stable = 1;                 /* 上拉，松开为高 */
    int64_t last_fire = 0;

    for (;;) {
        int lvl = gpio_get_level(btn);

        if (lvl == 0 && stable == 1) {
            /* 检测到按下：消抖 20 ms */
            vTaskDelay(pdMS_TO_TICKS(20));
            if (gpio_get_level(btn) == 0) {
                int64_t now = esp_timer_get_time();
                /* 防连击：两次标记至少间隔 300 ms */
                if (now - last_fire > 300000) {
                    last_fire = now;
                    led_marker_fire("BUTTON");
                }
                stable = 0;
                vTaskDelay(pdMS_TO_TICKS(30));   /* 等松手 */
            }
        } else if (lvl == 1) {
            stable = 1;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
#endif

/* ======================= 初始化 ======================= */

void led_marker_init(void)
{
    led_init();
    /* 栈要够大：ws2812_send() 走 RMT 驱动，调用链比较深（曾经 2048 溢出） */
    xTaskCreate(led_blink_task, "led", 4096, NULL, 4, NULL);

#if APP_LED_BOOT_BUTTON
    gpio_config_t btn = {
        .pin_bit_mask = 1ULL << APP_BOOT_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&btn);
    xTaskCreate(boot_button_task, "boot_btn", 4096, NULL, 3, NULL);
#endif

    ESP_LOGI(TAG, "标记就绪: LED=GPIO%d(%s, %dms)%s",
             APP_LED_GPIO, APP_LED_TYPE == 1 ? "WS2812" : "普通GPIO",
             APP_LED_MARK_MS,
             APP_LED_BOOT_BUTTON ? "，BOOT 键可触发" : "");
}
