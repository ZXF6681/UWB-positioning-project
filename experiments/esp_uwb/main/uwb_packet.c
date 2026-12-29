/*
 * uwb_packet.c —— 电子围栏判定与 7 字节包构造
 *
 * 7 字节包格式（对小程序的大端有符号 16 位约定不变）：
 *   pkt[0..1]  X 高、X 低   大端有符号，单位 cm
 *   pkt[2..3]  Y 高、Y 低
 *   pkt[4]     是否在电子围栏内   1 = 在内, 0 = 在外
 *   pkt[5]     报警标志           1 = 报警（方向由 APP_FENCE_ALARM_WHEN_OUTSIDE 决定）
 *   pkt[6]     保留，固定 0x00
 *
 * 历史说明：原 STM32 工程里 pkt[4] 是「房间号 0~3」，由三层嵌套阈值算出。
 * 本次实验改为一块矩形电子围栏，pkt[4] 变为"是否在围栏内"的二值标志。
 */
#include "uwb_packet.h"
#include "app_config.h"

int16_t uwb_i16_be(uint8_t high, uint8_t low)
{
    uint16_t raw = ((uint16_t)high << 8) | (uint16_t)low;
    return (int16_t)raw;
}

uint8_t uwb_fence_inside(int16_t x, int16_t y)
{
    /* 闭区间：四条边上的点算"在围栏内" */
    if (x >= FENCE_X1 && x <= FENCE_X2 &&
        y >= FENCE_Y1 && y <= FENCE_Y2) {
        return 1;
    }
    return 0;
}

uint8_t uwb_fence_alarm(int16_t x, int16_t y)
{
    uint8_t inside = uwb_fence_inside(x, y);

#if APP_FENCE_ALARM_WHEN_OUTSIDE
    return inside ? 0 : 1;      /* 越界报警：离开围栏才报警 */
#else
    return inside ? 1 : 0;      /* 进入报警：进入围栏就报警 */
#endif
}

void uwb_build_packet(int16_t x, int16_t y, uint8_t out[UWB_PACKET_LEN])
{
    uint16_t ux = (uint16_t)x;
    uint16_t uy = (uint16_t)y;

    out[0] = (uint8_t)(ux >> 8);            /* X 高 */
    out[1] = (uint8_t)(ux & 0xFF);          /* X 低 */
    out[2] = (uint8_t)(uy >> 8);            /* Y 高 */
    out[3] = (uint8_t)(uy & 0xFF);          /* Y 低 */
    out[4] = uwb_fence_inside(x, y);        /* 是否在围栏内 */
    out[5] = uwb_fence_alarm(x, y);         /* 报警标志 */
    out[6] = 0x00;                          /* 保留 */
}
