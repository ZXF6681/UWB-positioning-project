/*
 * uwb_packet.h —— 电子围栏判定与 7 字节包构造（纯逻辑，无硬件依赖）
 *
 * 7 字节包：
 *   [0..3] X/Y 大端有符号 16 位（单位 cm）
 *   [4]    是否在电子围栏内（1=在内）
 *   [5]    报警标志（1=报警）
 *   [6]    保留 0x00
 */
#ifndef __UWB_PACKET_H__
#define __UWB_PACKET_H__

#include <stdint.h>
#include <stddef.h>

#define UWB_PACKET_LEN          7

/* 把两个大端字节拼成有符号 16 位 */
int16_t uwb_i16_be(uint8_t high, uint8_t low);

/* 是否落在电子围栏矩形内（闭区间）。返回 1=在内, 0=在外 */
uint8_t uwb_fence_inside(int16_t x, int16_t y);

/* 报警标志。返回 1=报警，方向由 APP_FENCE_ALARM_WHEN_OUTSIDE 决定 */
uint8_t uwb_fence_alarm(int16_t x, int16_t y);

/* 构造 7 字节包，out 至少 UWB_PACKET_LEN 字节 */
void uwb_build_packet(int16_t x, int16_t y, uint8_t out[UWB_PACKET_LEN]);

#endif /* __UWB_PACKET_H__ */
