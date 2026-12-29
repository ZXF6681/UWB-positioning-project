/*
 * out_port.h —— 输出出口
 *
 * 原 STM32 用 USART1(9600) 把 7 字节包发给 HC-08；HC-08 已弃用，
 * 现在唯一出口是 BLE Notify（微信小程序）。
 * 保留本层是为了以后要加第二个出口（例如 WiFi/UDP 备份链路）时只改一处。
 */
#ifndef __OUT_PORT_H__
#define __OUT_PORT_H__

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* 输出一帧定位包。返回 true 表示至少有一个出口成功发出。 */
bool out_send_packet(const uint8_t *pkt, size_t len);

/* 当前是否至少有一个对端可收（用于日志提示） */
bool out_is_ready(void);

#endif /* __OUT_PORT_H__ */
