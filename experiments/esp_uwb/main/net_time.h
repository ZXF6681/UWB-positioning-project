/*
 * net_time.h —— 相对时间基准（秒表）
 *
 * 为什么改成相对时间：
 *   之前用“PC 下发北京时间”给 ESP 对时，结果受 PC 时钟、手机时钟、按键反应
 *   等多重误差影响（实测有 0.5 s 级别的偏差），实验数据没法精确对齐。
 *   现在改成纯相对秒表：t=0 就是**日志开始那一刻**，之后只由 ESP 自己的
 *   硬件计时器推进，不依赖任何外部时钟，误差只剩晶振本身（±20 ppm）。
 *
 * 计时起点统一性：
 *   收到日志开始的命令（LOG_START）时，用**同一个 esp_timer 时间戳**做两件事：
 *     1) 打一行 START,0:00:00.000 作为计时零点标记；
 *     2) 把这一刻记为秒表零点。
 *   两者取自同一次 esp_timer_get_time() 调用，所以起点严格一致、可复现。
 */
#ifndef __NET_TIME_H__
#define __NET_TIME_H__

#include <stdbool.h>
#include <stdint.h>

/* 启动时间模块：进入“待启动”状态（此时不显示时间） */
void net_time_start(void);

/*
 * 触发计时起点（一次性）。
 * 第一次触发：把秒表归零、进入运行状态，并通过 t0_out 返回零点 tick；
 * 之后的触发被忽略（返回 false），直到 net_time_rearm()。
 * 返回 true 表示“这次触发生效了”。
 */
bool net_time_mark(int64_t tick_us, int64_t *t0_out);

/* 重新武装：回到“待启动”状态，允许再触发一次（一轮实验开始前调用） */
void net_time_rearm(void);

/* 本轮是否还允许触发（true = 还在等 BOOT 键） */
bool net_time_armed(void);

/*
 * 让秒表从现在（或给定的 tick）重新归零。
 * tick_us 传 0 表示“用当前时刻”。返回归零用的那个 esp_timer 时间戳。
 */
int64_t net_time_restart(int64_t tick_us);

/* 秒表是否已启动 */
bool net_time_running(void);

/* 秒表零点对应的 esp_timer 时间戳（微秒）；未启动时返回 0 */
int64_t net_time_epoch_us(void);

/*
 * 取相对时间，拆成 时/分/秒/毫秒。
 * 返回 false 表示秒表还没启动（此时输出填 0）。
 */
bool net_time_now(int *hours, int *minutes, int *seconds, int *millis);

#endif /* __NET_TIME_H__ */
