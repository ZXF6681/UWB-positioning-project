/*
 * out_port.c —— 输出出口实现
 *
 * 唯一出口：BLE Notify 给微信小程序。
 * 全程非阻塞：手机没连/没订阅时直接丢弃本帧，绝不影响 500ms 周期与串口接收。
 */
#include "app_config.h"
#include "ble_spp.h"
#include "out_port.h"

bool out_send_packet(const uint8_t *pkt, size_t len)
{
    return ble_spp_notify(pkt, len);
}

bool out_is_ready(void)
{
    return ble_spp_is_connected() && ble_spp_is_subscribed();
}
