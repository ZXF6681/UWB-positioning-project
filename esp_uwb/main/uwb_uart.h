/*
 * uwb_uart.h —— UWB 串口接收与 Modbus RTU 帧解析
 *
 * PG 定位系统通过 Modbus RTU 输出定位数据（详见 app_config.h 顶部说明）。
 */
#ifndef __UWB_UART_H__
#define __UWB_UART_H__

#include <stdint.h>
#include <stdbool.h>

/* 初始化 UART1 并启动接收解析任务 */
void uwb_uart_init(void);

/*
 * 取出最近一次成功解析出的定位坐标（单位：厘米，有符号）。
 * 返回 false 表示至今还没有收到过「解算成功」的合法帧。
 * 内部带互斥保护，保证 X/Y/Z 来自同一帧。
 */
bool uwb_get_xy(int16_t *x, int16_t *y);

/* 若需要 Z 轴，可用此接口 */
bool uwb_get_xyz(int16_t *x, int16_t *y, int16_t *z);

/* ---- 统计量，便于现场判断链路质量 ---- */
uint32_t uwb_frame_count(void);        /* CRC 通过的合法帧数 */
uint32_t uwb_crc_error_count(void);    /* 同步到 01 03 但 CRC 校验失败的次数 */
uint32_t uwb_resync_count(void);       /* 半帧超时丢弃 / 缓冲溢出的次数 */
uint32_t uwb_anchor_frame_count(void); /* A 基站帧数 */
uint32_t uwb_tag_frame_count(void);    /* 标签帧数 */
uint32_t uwb_nofix_count(void);        /* 帧合法但“定位解算未成功”的次数 */

#endif /* __UWB_UART_H__ */
