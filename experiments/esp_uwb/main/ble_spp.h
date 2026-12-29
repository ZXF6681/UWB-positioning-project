/*
 * ble_spp.h —— BLE 从机（NimBLE），把 7 字节定位包 Notify 给微信小程序
 *
 * 替代原 STM32 的 HC-08 角色。HC-08 已弃用，直接由 ESP32-S3 原生 BLE 承担。
 */
#ifndef __BLE_SPP_H__
#define __BLE_SPP_H__

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* 初始化 NimBLE、注册 GATT 服务并开始广播。返回后协议栈已启动。 */
void ble_spp_start(void);

/*
 * 发送一帧数据（Notify）。
 * 返回 true 表示已交给协议栈发出；false 表示当前没有已连接且已订阅的对端，
 * 或者发送失败 —— 两种情况都不阻塞、可直接忽略。
 */
bool ble_spp_notify(const uint8_t *data, size_t len);

/* 是否有手机已连接 */
bool ble_spp_is_connected(void);

/* 是否已订阅 Notify 特征（小程序会自动订阅，正常应很快为 true） */
bool ble_spp_is_subscribed(void);

#endif /* __BLE_SPP_H__ */
