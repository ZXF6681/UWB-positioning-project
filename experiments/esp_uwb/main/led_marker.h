/*
 * led_marker.h —— 计时起点 LED 标记
 *
 * 用途：你在录日志过程中按下标记的那一刻，板子闪一下灯。
 *   1) 那一刻记为秒表零点（t = 0:00:00.000）；
 *   2) 同时日志里打一行 MARK,0:00:00.000；
 *   3) 同时点亮 LED 一段时间（默认 200 ms）。
 * 这样视频里看到灯亮的帧，就是计时起点，误差只剩一帧（30 fps ≈ 33 ms）。
 *
 * 触发方式（两种都支持）：
 *   - 串口发 MARK（用 tools\mark.py，或录制脚本按 M 键）；
 *   - 按板子上的 BOOT 键（GPIO0，低有效，内部上拉）。
 */
#ifndef __LED_MARKER_H__
#define __LED_MARKER_H__

#include <stdint.h>

/* 初始化 LED 与 BOOT 按键，并启动按键监听任务 */
void led_marker_init(void);

/*
 * 打一次标记：秒表归零 + LED 闪 + 日志标记。
 * 返回秒表零点用的 esp_timer 时间戳。
 * 必须在命令任务或按键任务里调用（内部含日志输出）。
 */
int64_t led_marker_fire(const char *source);

#endif /* __LED_MARKER_H__ */
