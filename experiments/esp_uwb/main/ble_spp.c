/*
 * ble_spp.c —— NimBLE BLE 从机实现
 *
 * 对端是微信小程序，其行为（已从源码确认）决定了这里的实现要点：
 *   1. 扫描时不按 service 过滤 → 任何广播都能被扫到；
 *   2. 列表显示 dev.name → 广播必须带设备名；
 *   3. 连接后枚举全部 service，并对“每个 notify 特征”都自动订阅
 *      → 因此本项目只提供“一个” notify 特征，避免重复订阅/重复刷 UI；
 *   4. 数据按大端有符号 16 位解析 u8[0..3]，单位厘米 → 7 字节整包直接发即可。
 *
 * UUID 采用参考资料 25_BLE（MYBLE）里验证过的方案：
 *   Service 0x00FF / 写入口 0xFF01 / 出口(Notify) 0xFF02
 */
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_log.h"
#include "nvs_flash.h"

#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "host/ble_gatt.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#include "app_config.h"
#include "ble_spp.h"

static const char *TAG = APP_LOG_TAG;

/* 属性值句柄，注册时由 NimBLE 回填 */
static uint16_t s_rx_val_handle;    /* 0xFF01 手机 → ESP32 */
static uint16_t s_tx_val_handle;    /* 0xFF02 ESP32 → 手机 */

/* 连接与订阅状态 */
static uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static bool     s_connected;
static bool     s_subscribed;
static bool     s_adv_active;
static uint16_t s_mtu = 23;

static void ble_start_advertising(void);
static int  ble_gap_event(struct ble_gap_event *event, void *arg);

/* ======================= GATT 访问回调 ======================= */
static int gatt_access_cb(uint16_t conn_handle, uint16_t attr_handle,
                          struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;

    switch (ctxt->op) {
    case BLE_GATT_ACCESS_OP_WRITE_CHR: {
        /* 手机 → ESP32，本期只打印，预留给后续命令通道 */
        uint16_t len = OS_MBUF_PKTLEN(ctxt->om);
        ESP_LOGI(TAG, "收到手机下行数据 %u 字节（暂未处理）", (unsigned)len);
        return 0;
    }
    case BLE_GATT_ACCESS_OP_READ_CHR: {
        /* 读特征时回最后一次数据，便于用通用 App 调试 */
        int rc = os_mbuf_append(ctxt->om, "", 0);
        return (rc == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    default:
        return BLE_ATT_ERR_UNLIKELY;
    }
}

/* ======================= GATT 服务定义 ======================= */
static const struct ble_gatt_svc_def s_gatt_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(APP_BLE_SVC_UUID),
        .characteristics = (struct ble_gatt_chr_def[]){
            {
                /* 0xFF01：手机 → ESP32（Write），预留命令通道 */
                .uuid       = BLE_UUID16_DECLARE(APP_BLE_CHR_RX_UUID),
                .access_cb  = gatt_access_cb,
                .flags      = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
                .val_handle = &s_rx_val_handle,
            },
            {
                /* 0xFF02：ESP32 → 手机（Read + Notify），7 字节包走这里。
                 * 注意：整个工程“只应有这一个” notify 特征。 */
                .uuid       = BLE_UUID16_DECLARE(APP_BLE_CHR_TX_UUID),
                .access_cb  = gatt_access_cb,
                .flags      = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &s_tx_val_handle,
            },
            { 0 }   /* 特征数组结束标识 */
        },
    },
    { 0 }           /* 服务数组结束标识 */
};

/* ======================= 广播 ======================= */
static void ble_start_advertising(void)
{
    if (s_adv_active) {
        return;
    }

    struct ble_hs_adv_fields fields;
    memset(&fields, 0, sizeof(fields));

    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;

    /* 小程序依赖 dev.name，必须带完整设备名 */
    fields.name = (uint8_t *)APP_BLE_DEVICE_NAME;
    fields.name_len = (uint8_t)strlen(APP_BLE_DEVICE_NAME);
    fields.name_is_complete = 1;

    fields.tx_pwr_lvl_is_present = 1;
    fields.tx_pwr_lvl = BLE_HS_ADV_TX_PWR_LVL_AUTO;

    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "设置广播内容失败 rc=%d", rc);
        return;
    }

    struct ble_gap_adv_params adv_params;
    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;   /* 可连接、不定向 */
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;   /* 通用可发现 */

    rc = ble_gap_adv_start(BLE_OWN_ADDR_PUBLIC, NULL, BLE_HS_FOREVER,
                           &adv_params, ble_gap_event, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "启动广播失败 rc=%d", rc);
        return;
    }

    s_adv_active = true;
    ESP_LOGI(TAG, "广播已启动，设备名 \"%s\"，等待手机连接…", APP_BLE_DEVICE_NAME);
}

/* ======================= GAP 事件 ======================= */
static int ble_gap_event(struct ble_gap_event *event, void *arg)
{
    (void)arg;

    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            s_conn_handle = event->connect.conn_handle;
            s_connected = true;
            s_subscribed = false;
            s_adv_active = false;
            ESP_LOGI(TAG, "手机已连接（conn_handle=%d）", s_conn_handle);
        } else {
            ESP_LOGW(TAG, "连接失败 status=%d，重新广播", event->connect.status);
            s_adv_active = false;
            ble_start_advertising();
        }
        return 0;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "连接已断开 reason=%d，重新广播", event->disconnect.reason);
        s_connected = false;
        s_subscribed = false;
        s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
        s_adv_active = false;
        ble_start_advertising();
        return 0;

    case BLE_GAP_EVENT_SUBSCRIBE:
        /* 小程序会对每个 notify 特征自动订阅；这里记录出口特征的订阅状态 */
        if (event->subscribe.attr_handle == s_tx_val_handle) {
            s_subscribed = event->subscribe.cur_notify;
            ESP_LOGI(TAG, "手机%s订阅 Notify 特征（handle=%d）",
                     s_subscribed ? "已" : "已取消", s_tx_val_handle);
        }
        return 0;

    case BLE_GAP_EVENT_MTU:
        s_mtu = event->mtu.value;
        ESP_LOGI(TAG, "MTU 协商为 %u（7 字节包远小于此值，单包即可发出）",
                 (unsigned)s_mtu);
        return 0;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        s_adv_active = false;
        if (!s_connected) {
            /* 广播超时/被主动停止：继续广播，保证随时可连 */
            ble_start_advertising();
        }
        return 0;

    case BLE_GAP_EVENT_CONN_UPDATE:
        ESP_LOGI(TAG, "连接参数已更新");
        return 0;

    case BLE_GAP_EVENT_REPEAT_PAIRING:
        /* 对端重新配对：删掉旧密钥后允许 */
        {
            struct ble_gap_conn_desc desc;
            if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc) == 0) {
                ble_store_util_delete_peer(&desc.peer_id_addr);
            }
        }
        return BLE_GAP_REPEAT_PAIRING_RETRY;

    default:
        return 0;
    }
}

/* ======================= 协议栈同步 ======================= */
static void ble_on_sync(void)
{
    uint8_t own_addr_type = BLE_OWN_ADDR_PUBLIC;

    if (ble_hs_id_infer_auto(0, &own_addr_type) != 0) {
        own_addr_type = BLE_OWN_ADDR_PUBLIC;
    }

    ESP_LOGI(TAG, "BLE 协议栈已就绪");
    ble_start_advertising();
}

static void ble_on_reset(int reason)
{
    ESP_LOGW(TAG, "BLE 协议栈复位，reason=%d", reason);
}

static void ble_host_task(void *param)
{
    (void)param;
    nimble_port_run();              /* 永不返回 */
    nimble_port_freertos_deinit();
}

/* ======================= 对外接口 ======================= */
void ble_spp_start(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    ESP_ERROR_CHECK(nimble_port_init());

    /* 广播名同时写入 GAP 服务，保证任何服务发现方式都能看到名字 */
    ble_svc_gap_device_name_set(APP_BLE_DEVICE_NAME);

    ble_hs_cfg.sync_cb  = ble_on_sync;
    ble_hs_cfg.reset_cb = ble_on_reset;

    int rc = ble_gatts_count_cfg(s_gatt_svcs);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gatts_count_cfg 失败 rc=%d", rc);
        return;
    }
    rc = ble_gatts_add_svcs(s_gatt_svcs);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gatts_add_svcs 失败 rc=%d", rc);
        return;
    }

    nimble_port_freertos_init(ble_host_task);

    ESP_LOGI(TAG, "BLE 服务: 0x%04X / 写入口 0x%04X / 出口(Notify) 0x%04X",
             APP_BLE_SVC_UUID, APP_BLE_CHR_RX_UUID, APP_BLE_CHR_TX_UUID);
}

bool ble_spp_notify(const uint8_t *data, size_t len)
{
    if (data == NULL || len == 0) {
        return false;
    }
    if (!s_connected || !s_subscribed ||
        s_conn_handle == BLE_HS_CONN_HANDLE_NONE) {
        return false;   /* 没连或没订阅：静默丢弃，绝不阻塞主循环 */
    }

    struct os_mbuf *om = ble_hs_mbuf_from_flat(data, (uint16_t)len);
    if (om == NULL) {
        ESP_LOGW(TAG, "mbuf 分配失败，本帧丢弃");
        return false;
    }

    int rc = ble_gatts_notify_custom(s_conn_handle, s_tx_val_handle, om);
    if (rc != 0) {
        /* 常见原因：mbuf 池耗尽 / 连接刚好断开，丢弃本帧即可 */
        ESP_LOGW(TAG, "Notify 发送失败 rc=%d（本帧丢弃）", rc);
        return false;
    }
    return true;
}

bool ble_spp_is_connected(void)
{
    return s_connected;
}

bool ble_spp_is_subscribed(void)
{
    return s_subscribed;
}
