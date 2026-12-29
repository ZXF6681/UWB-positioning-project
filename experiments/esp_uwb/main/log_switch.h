/*
 * log_switch.h —— 运行期日志开关 + 串口命令值守
 *
 * 为什么要它：
 *   串口控制台是 460800，逐条 TX/RX 日志在 50 Hz 下能吃掉 10%~15% 带宽，
 *   再叠加 UWB 每帧一条 RX 行，控制台很容易被打满（表现为日志丢行/错乱）。
 *   现场需要“临时关掉日志、又不想重新烧固件”时，用 LOG_OFF / LOG_ON 在线切换即可。
 *
 * 同时负责对时命令：
 *   SETTIME=2026-11-28 11:45:23.456   —— 由 PC 把系统时间发给板子（板子不联网）
 */
#ifndef __LOG_SWITCH_H__
#define __LOG_SWITCH_H__

#include <stdbool.h>

/* 当前是否允许输出逐条 RX/TX 日志（5 秒状态行不受影响） */
bool log_enabled(void);

/* 在线切换（供命令处理使用） */
void log_switch_set(bool on);

/* 启动命令值守任务：监听 UART0，支持
 *   SETTIME=YYYY-MM-DD HH:MM:SS.mmm / LOG_ON / LOG_OFF / STATUS */
void cmd_console_start(void);

#endif /* __LOG_SWITCH_H__ */