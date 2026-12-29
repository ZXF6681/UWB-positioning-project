/*
 * uwb_uart.c —— UART1 接收 + Modbus RTU 帧解析
 *
 * PG 定位系统（D-DWM-PG）以 **Modbus RTU** 输出定位数据。本文件按参考资料
 * `D-DWM-PG#C配置资料包V6.6\STM32解析Modbus协议\...\User\usart.c` 的
 * MODBUS() / Anchor_Resolve_OutputStr() / Tag_Resolve_OutputStr() 精确复现，
 * 并额外补上官方例程里缺失的边界检查。
 *
 * 相比原 STM32 工程（它用「等 0x01 + 严格数 52 字节」同步，载荷内出现 0x01
 * 就会永久错位）的改进：
 *   1. 标准 Modbus 同步：找 01 03 → 读长度 N → 等齐 N+5 字节 → 校验 CRC16。
 *   2. CRC 失败只滑动 1 字节重新找同步，不会卡死。
 *   3. 半帧停滞超时后丢弃重同步。
 *   4. 全程有边界检查，绝不越界读。
 */
#include <string.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "esp_timer.h"
#include "esp_log.h"

#include "driver/uart.h"

#include "app_config.h"
#include "uwb_uart.h"
#include "log_switch.h"

/* ---------------- 共享定位结果（互斥保护） ---------------- */
static SemaphoreHandle_t s_xy_mutex;
static int16_t  s_x;
static int16_t  s_y;
static int16_t  s_z;
static bool     s_has_fix;
/* 最近一次带测距表的标签帧（A~P 共 16 路，单位 cm，测不到的是 0） */
static uint16_t s_dist[ANCHOR_LIST_COUNT];
static bool     s_has_dist;

/* ---------------- 统计 ---------------- */
static volatile uint32_t s_frame_count;
static volatile uint32_t s_crc_error_count;
static volatile uint32_t s_resync_count;
static volatile uint32_t s_anchor_frames;
static volatile uint32_t s_tag_frames;
static volatile uint32_t s_nofix_count;

/* ---------------- 接收拼包缓冲 ---------------- */
static uint8_t s_buf[UWB_BUF_SIZE];
static size_t  s_len;

static const char *TAG = APP_LOG_TAG;

/* ======================= 对外接口 ======================= */

bool uwb_get_xy(int16_t *x, int16_t *y)
{
    return uwb_get_xyz(x, y, NULL);
}

bool uwb_get_xyz(int16_t *x, int16_t *y, int16_t *z)
{
    bool ok = false;

    if (x == NULL || y == NULL) {
        return false;
    }
    if (xSemaphoreTake(s_xy_mutex, portMAX_DELAY) == pdTRUE) {
        if (s_has_fix) {
            *x = s_x;
            *y = s_y;
            if (z != NULL) {
                *z = s_z;
            }
            ok = true;
        }
        xSemaphoreGive(s_xy_mutex);
    }
    return ok;
}

bool uwb_get_distances(uint16_t *dist)
{
    bool ok = false;

    if (dist == NULL) {
        return false;
    }
    if (xSemaphoreTake(s_xy_mutex, portMAX_DELAY) == pdTRUE) {
        if (s_has_dist) {
            for (int i = 0; i < ANCHOR_LIST_COUNT; i++) {
                dist[i] = s_dist[i];
            }
            ok = true;
        } else {
            for (int i = 0; i < ANCHOR_LIST_COUNT; i++) {
                dist[i] = 0;
            }
        }
        xSemaphoreGive(s_xy_mutex);
    }
    return ok;
}

uint32_t uwb_frame_count(void)        { return s_frame_count; }
uint32_t uwb_crc_error_count(void)    { return s_crc_error_count; }
uint32_t uwb_resync_count(void)       { return s_resync_count; }
uint32_t uwb_anchor_frame_count(void) { return s_anchor_frames; }
uint32_t uwb_tag_frame_count(void)    { return s_tag_frames; }
uint32_t uwb_nofix_count(void)        { return s_nofix_count; }

/* ======================= Modbus CRC16 =======================
 * 多项式 0xA001、初值 0xFFFF、低位在前，与资料 usart.c 的 CRC_Calculate 等价。
 * 返回值低字节即为帧中倒数第 2 字节，高字节为倒数第 1 字节。
 */
static uint16_t modbus_crc16(const uint8_t *data, size_t len)
{
    uint16_t crc = 0xFFFF;

    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)data[i];
        for (int bit = 0; bit < 8; bit++) {
            if (crc & 0x0001) {
                crc = (uint16_t)((crc >> 1) ^ 0xA001);
            } else {
                crc = (uint16_t)(crc >> 1);
            }
        }
    }
    return crc;
}

static inline int16_t be_i16(const uint8_t *p)
{
    return (int16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static void store_result(int16_t x, int16_t y, int16_t z, bool fix)
{
    xSemaphoreTake(s_xy_mutex, portMAX_DELAY);
    s_x = x;
    s_y = y;
    s_z = z;
    s_has_fix = fix;
    xSemaphoreGive(s_xy_mutex);
}

/* ======================= 逐帧记录（CSV） =======================
 * 把一帧的完整信息记录下来，供串口录制后离线分析。
 * 解析函数只负责填结构体，打日志集中在这里，便于统一格式。
 */
typedef struct {
    char     type;                              /* 'A' = 基站帧, 'T' = 标签帧 */
    bool     fix;                               /* 定位解算是否成功 */
    int16_t  x, y, z;
    uint32_t cal_flag;
    uint16_t proto;
    uint16_t loc_flag;
    uint16_t tag_id;
    uint16_t dist[ANCHOR_LIST_COUNT];           /* 16 路测距，缺省填 0 */
    bool     has_dist;
} uwb_frame_info_t;

#if APP_LOG_CSV
/* ER 日志限速状态 */
static uint32_t s_er_count;
static int64_t  s_er_sec = -1;

/* 打印一条 RX 记录（每帧一行）。
 * 三个条件都要满足才打印：编译开关 APP_LOG_RX、运行期 LOG_ON、日志开关。 */
static void log_rx_frame(const uwb_frame_info_t *f)
{
#if APP_LOG_RX
    static char line[640];

    if (!log_enabled()) {
        return;
    }

    int n = snprintf(line, sizeof(line),
                     "RX,%u,%c,%d,%d,%d,%d,0x%08X,0x%04X,%u,%u",
                     (unsigned)(esp_timer_get_time() / 1000),
                     f->type, (int)f->fix, (int)f->x, (int)f->y, (int)f->z,
                     (unsigned)f->cal_flag, (unsigned)f->proto,
                     (unsigned)f->loc_flag, (unsigned)f->tag_id);

    if (n < 0 || n >= (int)sizeof(line)) {
        return;
    }
    /* 16 路测距固定输出 16 列，保证 CSV 列数稳定 */
    for (int i = 0; i < ANCHOR_LIST_COUNT; i++) {
        int w = snprintf(line + n, sizeof(line) - (size_t)n, ",%u",
                         (unsigned)f->dist[i]);
        if (w < 0 || w >= (int)(sizeof(line) - (size_t)n)) {
            break;
        }
        n += w;
    }
    ESP_LOGI(TAG, "%s", line);
#else
    (void)f;    /* APP_LOG_RX = 0：只看 TX，不收包逐帧日志 */
#endif
}

/* 打印一条 ER 记录（限速） */
static void log_error(const char *reason)
{
    int64_t now_sec = esp_timer_get_time() / 1000000;
    if (now_sec != s_er_sec) {
        s_er_sec = now_sec;
        s_er_count = 0;
    }
    if (s_er_count >= APP_LOG_ER_MAX_PER_SEC) {
        return;                 /* 超过限速则丢弃，避免刷爆串口 */
    }
    s_er_count++;
    ESP_LOGW(TAG, "ER,%u,%s",
             (unsigned)(esp_timer_get_time() / 1000), reason);
}
#else
static void log_rx_frame(const uwb_frame_info_t *f) { (void)f; }
static void log_error(const char *reason)           { (void)reason; }
#endif /* APP_LOG_CSV */

/* 填默认值，避免未赋字段是随机值 */
static void info_init(uwb_frame_info_t *f, char type)
{
    memset(f, 0, sizeof(*f));
    f->type = type;
}

/* 把一帧里的 16 路测距存进共享变量（基站帧和标签帧都会调用） */
static void save_distances(const uint16_t dist[ANCHOR_LIST_COUNT])
{
    xSemaphoreTake(s_xy_mutex, portMAX_DELAY);
    memcpy(s_dist, dist, sizeof(s_dist));
    s_has_dist = true;
    xSemaphoreGive(s_xy_mutex);
}

/* ======================= A 基站帧解析 =======================
 * 复现 Anchor_Resolve_OutputStr()。
 * r 指向寄存器区首字节（即原框架里的 recv_buffer[read_idx]），reg_len = 寄存器区字节数。
 *
 * 寄存器区布局：
 *   r[0..1]    CA DA          帧类型标识
 *   r[2..3]    output_protocal 能力位
 *   r[4..5]    Tag_ID          标签 ID
 *   r[6..9]    Cal_Flag        状态标志（32 位，bit16 = 定位解算成功）
 *   r[10..]    按能力位依次为 x/y/z、16 路距离、接收强度、时间戳
 */
static void parse_anchor(const uint8_t *r, size_t reg_len)
{
    uwb_frame_info_t info;

    info_init(&info, 'A');
    s_anchor_frames++;

    if (reg_len < 10) {
        log_error("ANCHOR_SHORT");
        return;     /* 连头部都不全，直接放弃 */
    }

    info.proto    = ((uint16_t)r[2] << 8) | r[3];
    info.tag_id   = ((uint16_t)r[4] << 8) | r[5];
    info.cal_flag = ((uint32_t)r[6] << 24) | ((uint32_t)r[7] << 16) |
                    ((uint32_t)r[8] << 8)  | (uint32_t)r[9];

    size_t idx = 10;

    if (info.proto & ANC_PROTOCAL_RTLS) {
        /* x/y/z 共 6 字节 */
        if (idx + 6 > reg_len) {
            log_error("ANCHOR_XYZ_OOB");
            return;
        }
        if (info.cal_flag & ANC_CAL_FLAG_RTLS_OK) {
            info.fix = true;
            info.x = be_i16(&r[idx]);
            info.y = be_i16(&r[idx + 2]);
            info.z = be_i16(&r[idx + 4]);
            store_result(info.x, info.y, info.z, true);
        } else {
            /* 帧合法但解算未成功：坐标无效，按 0 处理（与官方例程一致） */
            s_nofix_count++;
            store_result(0, 0, 0, false);
        }
        idx += 6;
    } else {
        /* 该帧不含定位数据 */
        s_nofix_count++;
        store_result(0, 0, 0, false);
    }

    /* 16 路测距（可选段）
     *
     * 说明：标签帧（AC DA）和基站帧（CA DA）都带这段测距表，
     * 分别对应标签测到各基站的距离 / 主基站测到各基站的距离。
     * 两种都要保存下来——原先是只在标签帧里保存，结果只接基站时
     * 日志里的 A~F 一直是 0。现在两种帧都会更新，标签帧后到会覆盖基站帧。 */
    if (info.proto & ANC_PROTOCAL_DIST) {
        if (idx + (size_t)ANCHOR_LIST_COUNT * 2 > reg_len) {
            log_error("ANCHOR_DIST_OOB");
        } else {
            for (int i = 0; i < ANCHOR_LIST_COUNT; i++) {
                info.dist[i] = ((uint16_t)r[idx + i * 2] << 8) |
                                (uint16_t)r[idx + i * 2 + 1];
            }
            info.has_dist = true;
            idx += (size_t)ANCHOR_LIST_COUNT * 2;
        }
    }
    /* 后续的接收强度/时间戳段本工程暂不使用，不解析 */

    /* 基站帧的测距表也要落到共享变量里，否则只接基站时 A~F 恒为 0 */
    if (info.has_dist) {
        save_distances(info.dist);
    }

    log_rx_frame(&info);
}

/* ======================= 标签帧解析 =======================
 * 复现 Tag_Resolve_OutputStr()。
 *   r[0..1]    AC DA          帧类型标识
 *   r[2..3]    output_protocal
 *   r[4..5]    Cal_Flag        （注意：标签帧是 16 位）
 *   r[6..]     [可选] 16 路距离 -> [2B Location_FLAG] -> [可选] x/y/z
 */
static void parse_tag(const uint8_t *r, size_t reg_len)
{
    uwb_frame_info_t info;

    info_init(&info, 'T');
    s_tag_frames++;

    if (reg_len < 6) {
        log_error("TAG_SHORT");
        return;
    }

    info.proto    = ((uint16_t)r[2] << 8) | r[3];
    info.cal_flag = ((uint16_t)r[4] << 8) | r[5];   /* 标签帧是 16 位 */
    size_t idx = 6;

    if (info.proto & TAG_OUTPUT_DIST) {
        if (idx + (size_t)ANCHOR_LIST_COUNT * 2 > reg_len) {
            log_error("TAG_DIST_OOB");
            return;
        }
        for (int i = 0; i < ANCHOR_LIST_COUNT; i++) {
            info.dist[i] = ((uint16_t)r[idx + i * 2] << 8) |
                            (uint16_t)r[idx + i * 2 + 1];
        }
        info.has_dist = true;
        idx += (size_t)ANCHOR_LIST_COUNT * 2;   /* 16 路 × 2 字节 = 32 */
    }

    if (idx + 2 > reg_len) {
        log_error("TAG_LOCFLAG_OOB");
        return;
    }
    info.loc_flag = ((uint16_t)r[idx] << 8) | r[idx + 1];
    idx += 2;

    if (info.proto & TAG_OUTPUT_RTLS) {
        if (idx + 6 > reg_len) {
            log_error("TAG_XYZ_OOB");
            return;
        }
        if (info.loc_flag != 0) {
            info.fix = true;
            info.x = be_i16(&r[idx]);
            info.y = be_i16(&r[idx + 2]);
            info.z = be_i16(&r[idx + 4]);
            store_result(info.x, info.y, info.z, true);
        } else {
            s_nofix_count++;
            store_result(0, 0, 0, false);
        }
    } else {
        s_nofix_count++;
        store_result(0, 0, 0, false);
    }

    /* 标签帧的测距表也要保存（标签帧后到会覆盖同期的基站帧结果） */
    if (info.has_dist) {
        save_distances(info.dist);
    }

    log_rx_frame(&info);
}

/* ======================= 一帧 CRC 通过后的分发 ======================= */
static void handle_frame(const uint8_t *frame, size_t total)
{
    /* 寄存器区从第 4 个字节开始，长度 = 总长 - 3(头) - 2(CRC) */
    const uint8_t *reg = &frame[3];
    size_t reg_len = total - 5;

    s_frame_count++;

    if (reg_len < 2) {
        return;
    }
    if (reg[0] == UWB_FRAME_TYPE_ANCHOR && reg[1] == UWB_FRAME_TYPE_MARKER) {
        parse_anchor(reg, reg_len);
    } else if (reg[0] == UWB_FRAME_TYPE_TAG && reg[1] == UWB_FRAME_TYPE_MARKER) {
        parse_tag(reg, reg_len);
    }
    /* 其它类型（如别的基站/无关 Modbus 设备）静默忽略 */
}

/* ======================= 缓冲管理 ======================= */
static void buf_consume(size_t n)
{
    if (n >= s_len) {
        s_len = 0;
    } else {
        memmove(s_buf, s_buf + n, s_len - n);
        s_len -= n;
    }
}

/*
 * 在缓冲里尽量多地解出完整 Modbus 帧。
 * 策略：
 *   - 滑动查找 01 03 作为同步点，前面无关字节直接丢弃；
 *   - 凑齐 N+5 字节后校验 CRC，通过则解析并整帧消费；
 *   - CRC 失败只丢 1 字节重新同步（避免假同步点卡死整条流）。
 */
static void parse_buffer(void)
{
    for (;;) {
        /* 至少要有 4 字节才可能判断出帧头 + 长度 */
        if (s_len < 4) {
            return;
        }

        /* 1) 查找同步点 01 03 */
        size_t sync = 0;
        bool found = false;
        while (sync + 1 < s_len) {
            if (s_buf[sync] == UWB_MODBUS_ID &&
                s_buf[sync + 1] == UWB_MODBUS_FC_READ) {
                found = true;
                break;
            }
            sync++;
        }
        if (!found) {
            /* 没找到：保留最后 1 字节（可能是被截断的 0x01） */
            if (s_len > 1) {
                buf_consume(s_len - 1);
            }
            return;
        }
        if (sync > 0) {
            buf_consume(sync);
            if (s_len < 4) {
                return;
            }
        }

        /* 2) 取寄存器字节数与整帧长度 */
        uint16_t reg_bytes = s_buf[2];
        if (reg_bytes == 0 || reg_bytes > UWB_MAX_REG_BYTES) {
            /* 长度不合理：丢掉当前 0x01 重新找同步 */
            buf_consume(1);
            s_crc_error_count++;
            log_error("LEN");
            continue;
        }
        size_t total = (size_t)reg_bytes + 5;

        /* 3) 等齐整帧；不够就先返回，等下一批字节 */
        if (s_len < total) {
            return;
        }

        /* 4) CRC 校验（低字节在前） */
        uint16_t crc = modbus_crc16(s_buf, total - 2);
        if (s_buf[total - 2] != (uint8_t)(crc & 0xFF) ||
            s_buf[total - 1] != (uint8_t)(crc >> 8)) {
            s_crc_error_count++;
            log_error("CRC");
            buf_consume(1);     /* 滑动 1 字节重新同步 */
            continue;
        }

        /* 5) CRC 通过：解析并整帧消费 */
        handle_frame(s_buf, total);
        buf_consume(total);
    }
}

/* ======================= 接收任务 ======================= */
static void uwb_uart_task(void *arg)
{
    (void)arg;

    static uint8_t chunk[128];
    int64_t last_byte_us = esp_timer_get_time();

    for (;;) {
        int n = uart_read_bytes(APP_UWB_UART, chunk, sizeof(chunk),
                                pdMS_TO_TICKS(APP_UWB_READ_TIMEOUT_MS));

        if (n > 0) {
            last_byte_us = esp_timer_get_time();

            if (s_len + (size_t)n > UWB_BUF_SIZE) {
                /* 缓冲溢出：说明持续收到非 Modbus 数据，整体丢弃重来 */
                s_resync_count++;
                log_error("BUF_OVF");
                s_len = 0;
            }
            memcpy(s_buf + s_len, chunk, (size_t)n);
            s_len += (size_t)n;

            parse_buffer();
            continue;
        }

        /* 一段时间没有新字节：若还压着半帧，说明帧不完整，丢弃重同步 */
        if (s_len > 0) {
            int64_t gap_ms = (esp_timer_get_time() - last_byte_us) / 1000;
            if (gap_ms >= UWB_FRAME_TIMEOUT_MS) {
                s_resync_count++;
                log_error("TIMEOUT");
                s_len = 0;
            }
        }
    }
}

/* ======================= 初始化 ======================= */
void uwb_uart_init(void)
{
    s_xy_mutex = xSemaphoreCreateMutex();
    configASSERT(s_xy_mutex != NULL);

    const uart_config_t cfg = {
        .baud_rate  = APP_UWB_BAUD,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    ESP_ERROR_CHECK(uart_driver_install(APP_UWB_UART,
                                        APP_UWB_RX_BUF_SIZE,
                                        APP_UWB_TX_BUF_SIZE,
                                        0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(APP_UWB_UART, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(APP_UWB_UART,
                                 APP_UWB_PIN_TX, APP_UWB_PIN_RX,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    xTaskCreate(uwb_uart_task, "uwb_rx", 4096, NULL, 10, NULL);

    ESP_LOGI(TAG, "UWB 串口就绪: UART%d TX=GPIO%d RX=GPIO%d %d 8N1",
             (int)APP_UWB_UART, (int)APP_UWB_PIN_TX, (int)APP_UWB_PIN_RX,
             APP_UWB_BAUD);
    ESP_LOGI(TAG, "协议: Modbus RTU（ID=0x%02X 功能码=0x%02X，帧型 %02X%02X=基站 / %02X%02X=标签）",
             UWB_MODBUS_ID, UWB_MODBUS_FC_READ,
             UWB_FRAME_TYPE_ANCHOR, UWB_FRAME_TYPE_MARKER,
             UWB_FRAME_TYPE_TAG, UWB_FRAME_TYPE_MARKER);
}
