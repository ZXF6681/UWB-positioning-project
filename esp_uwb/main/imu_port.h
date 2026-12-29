/*
 * imu_port.h —— IMU 预留接口
 *
 * HC-08 弃用后 UART2 完全空出来，独占给未来的 IMU 外设。
 *
 * 关于“把最强的串口留给 IMU”：
 *   ESP32-S3 的 UART0/1/2 硬件能力完全相同 —— 都可通过 GPIO 矩阵映射到任意引脚、
 *   最高 5 Mbps、都支持 UHCI DMA。所谓“强弱”在 S3 上并不存在，
 *   真正的区别是“有没有被控制台/其它外设占用”。
 *   因此最优安排就是：控制台占 UART0、UWB 占 UART1、IMU 独占 UART2。
 *
 * 当前 APP_ENABLE_IMU_UART = 0：不初始化、不占用任何资源。
 * 将来接 IMU 时置 1 并补全 imu_port.c 里的读取逻辑即可，其它文件无需改动。
 */
#ifndef __IMU_PORT_H__
#define __IMU_PORT_H__

#include <stdint.h>
#include <stdbool.h>

/* 初始化 IMU 串口（当前为可控空实现）。*/
void imu_init(void);

/* 预留：取最新一帧 IMU 数据。当前恒返回 false。 */
bool imu_read_latest(uint8_t *buf, uint16_t buf_len, uint16_t *out_len);

#endif /* __IMU_PORT_H__ */
