/*
 * app_config.h —— 全部可调参数集中于此
 *
 * 移植自 STM32 工程「定位模块数据传输（stm32 1） - 3房间」
 *   原 STM32：USART2(115200) 收 UWB → 每 500ms 判区域 → USART1(9600) 发 7 字节给 HC-08 → 手机
 *   本工程：UART1(115200) 收 UWB → 每 500ms 判区域 → BLE Notify 发 7 字节给微信小程序
 *
 * HC-08 已彻底弃用，相关串口输出全部移除。
 */
#ifndef __APP_CONFIG_H__
#define __APP_CONFIG_H__

#include "driver/uart.h"
#include "driver/gpio.h"

/* ======================= 日志 ======================= */
#define APP_LOG_TAG             "UWB"

/* ---- 结构化 CSV 日志（供串口录制后用 tools/analyze_log.py 分析） ----
 * 开启后输出三类行，便于正则解析、也便于 Excel/MATLAB 导入：
 *   RX,<ms>,<type>,<fix>,<x>,<y>,<z>,<cal>,<proto>,<loc>,<tagid>,<d0..d15>
 *   TX,<ms>,<zone>,<x>,<y>,<pkt7hex>
 *   ER,<ms>,<reason>
 * 行首 `I (12345) UWB: ` 是 ESP-IDF 自带前缀，分析脚本会自动跳过。
 * 关掉后回到原来每 500ms 一条的中文汇总日志。
 */
#define APP_LOG_CSV             1

/* ER（异常）日志限速：每秒最多多少条，避免连续坏帧把串口刷爆 */
#define APP_LOG_ER_MAX_PER_SEC  5

/* ======================= UWB 串口（UART1，输入） =======================
 * 原 STM32 用 USART2 PA3(RX)/PA2(TX)，115200 8N1。
 * ESP32-S3 UART1 默认脚为 GPIO17(TX)/GPIO18(RX)，此处用 IO MUX 默认脚，最稳。
 * 接线：UWB 模块 TX → ESP32 GPIO18；UWB 模块 RX ← ESP32 GPIO17。
 * 若实际接线不同，仅需改下面两个宏。
 */
#define APP_UWB_UART            UART_NUM_1
#define APP_UWB_PIN_TX          GPIO_NUM_17
#define APP_UWB_PIN_RX          GPIO_NUM_18
#define APP_UWB_BAUD            115200

/* UART 驱动缓冲区（字节） */
#define APP_UWB_RX_BUF_SIZE     1024
#define APP_UWB_TX_BUF_SIZE     256
/* 接收任务轮询超时（ms）。20ms 让任务及时让出，同时不影响帧同步 */
#define APP_UWB_READ_TIMEOUT_MS 20

/* ======================= UWB 协议：Modbus RTU =======================
 * PG 定位系统（D-DWM-PG / DW1000）通过 **Modbus RTU** 输出定位数据。
 * 依据：资料包 `D-DWM-PG#C配置资料包V6.6\STM32解析Modbus协议\...\User\usart.c`
 * 的 MODBUS() / Anchor_Resolve_OutputStr() / Tag_Resolve_OutputStr()，
 * 并用一组真实抓包做过 CRC 校验与逐字段比对。
 *
 * 帧结构：
 *   [0]        0x01            从站地址
 *   [1]        0x03            功能码：读保持寄存器
 *   [2]        N               后续寄存器数据的字节数
 *   [3 .. 2+N] 寄存器数据      N 字节（前 2 字节是数据类型标识）
 *   [3+N]      CRC 低字节
 *   [4+N]      CRC 高字节
 * 总长 = N + 5
 *
 * 寄存器区前两字节标识帧类型：
 *   CA DA -> A 基站数据（Anchor_Resolve_OutputStr）
 *   AC DA -> 标签数据 （Tag_Resolve_OutputStr）
 *
 * 注意：原 STM32 工程用「等 0x01 + 严格数 52 字节」来同步是**错的**，
 * 它只是在第一帧时碰巧对齐；载荷内出现 0x01 就会错位。这里改成
 * 标准 Modbus 解析：找 01 03 -> 读长度 -> 等齐 -> 校验 CRC。
 */
#define UWB_MODBUS_ID           0x01    /* 从站地址 */
#define UWB_MODBUS_FC_READ      0x03    /* 功能码：读保持寄存器 */

#define UWB_FRAME_TYPE_ANCHOR   0xCA    /* 寄存器区首字节：A 基站 */
#define UWB_FRAME_TYPE_TAG      0xAC    /* 寄存器区首字节：标签 */
#define UWB_FRAME_TYPE_MARKER   0xDA    /* 两帧型共用的第二字节 */

#define UWB_MAX_REG_BYTES       250     /* Modbus 单帧寄存器字节上限 */
#define UWB_BUF_SIZE            512     /* 接收拼包缓冲 */

/* ---- 协议能力位（对应资料 usart.c:8-14） ---- */
/* A 基站帧的 output_protocal */
#define ANC_PROTOCAL_RTLS       (1 << 0)    /* 含定位数据 x/y/z */
#define ANC_PROTOCAL_DIST       (1 << 1)    /* 含 16 路测距数据 */
#define ANC_PROTOCAL_RXDIAG     (1 << 2)    /* 含接收强度信息 */
#define ANC_PROTOCAL_TIMESTAMP  (1 << 3)    /* 含时间戳 */

/* 标签帧的 output_protocal */
#define TAG_OUTPUT_DIST         (1 << 0)
#define TAG_OUTPUT_RTLS         (1 << 1)

#define ANCHOR_LIST_COUNT       16          /* 最多 A~H 共 16 个基站 */
#define ANC_CAL_FLAG_RTLS_OK    (1u << 16)  /* Cal_Flag: 定位解算成功 */

/* 无字节超时（ms）：收到的半帧停滞超过该时长则丢弃重同步。
 * 115200 下一帧 93 字节约 8ms，50ms 很宽松。 */
#define UWB_FRAME_TIMEOUT_MS    50

/* ======================= 发送周期 =======================
 * 向小程序发送 7 字节包的周期。
 *   500 ms —— 原 STM32 行为（TIM4 10ms × 50）
 *    20 ms —— 本次实验要求：50 Hz
 * UWB 原始帧率约 57 Hz，50 Hz 基本做到近似逐帧转发。
 */
#define APP_SEND_PERIOD_MS      20

/* ======================= 实验场地：四个锚点布局 =======================
 * 单位 cm。本文件里只作为场地记录/注释，不参与计算；
 * 但基站在定位模块里的实际摆放必须与下面一致，否则模块输出的 (x,y) 不可信。
 *
 *       D(0,480) ─────────────────── C(600,480)
 *          │                             │
 *          │                             │
 *          │   电子围栏 (0,0)~(200,200)   │
 *          │   —— 紧贴 A 角（左下角）     │
 *          │                             │
 *       A(0,0)   ─────────────────── B(600,0)
 *
 * 场地范围：x ∈ [0, 600] cm，y ∈ [0, 480] cm（A 为原点）。
 */
#define SITE_ANCHOR_A_X         0
#define SITE_ANCHOR_A_Y         0
#define SITE_ANCHOR_B_X         600
#define SITE_ANCHOR_B_Y         0
#define SITE_ANCHOR_C_X         600
#define SITE_ANCHOR_C_Y         480
#define SITE_ANCHOR_D_X         0
#define SITE_ANCHOR_D_Y         480

/* ======================= 电子围栏（报警区域） =======================
 * 一个轴对齐矩形，单位 cm，**四边都含**（闭区间）：
 *     FENCE_X1 <= x <= FENCE_X2  且  FENCE_Y1 <= y <= FENCE_Y2
 *
 * 本次实验参数：x ∈ [0, 200]，y ∈ [0, 200]，单位 cm。
 * 即围栏左下角与 A 基站(0,0) 重合，只占场地左下角一块。
 * 注意 y 方向按坐标数值递增，与基站的物理摆放无关。
 *
 * 结果写入 7 字节包的哪一位，见 uwb_packet.c 的 uwb_build_packet()：
 *     pkt[4] = 是否在围栏内（1=在内, 0=在外）
 *     pkt[5] = 报警标志（1=报警）
 */
#define FENCE_X1                0
#define FENCE_Y1                0
#define FENCE_X2                200
#define FENCE_Y2                200

/* 报警触发方向：
 *   1 = 「越界报警」——离开围栏才报警（pkt[5] = !在围栏内）  ← 默认
 *   0 = 「进入报警」——进入围栏就报警（pkt[5] =  在围栏内）
 * 按你的业务需求改这一个宏即可，pkt[4] 始终表示"是否在围栏内"不受影响。
 */
#define APP_FENCE_ALARM_WHEN_OUTSIDE  1

/* ======================= BLE 输出 =======================
 * 对端的微信小程序行为（已确认）：
 *   - 扫描不按 service 过滤，任何广播都能被扫到；
 *   - 列表显示 dev.name，所以广播里必须带设备名；
 *   - 连接后枚举“全部” service，并对“每个 notify 特征”都自动订阅；
 *   - 数据按大端有符号 16 位解析 u8[0..3]，单位厘米，再 /100 得米。
 * 因此：只需一个 notify 特征；UUID 用你们参考例程 25_BLE 里验证过的 0x00FF 方案。
 * 不要增加第二个 notify 特征 —— 小程序会重复订阅并重复刷新 UI。
 */
#define APP_BLE_DEVICE_NAME     "ESP_UWB"

#define APP_BLE_SVC_UUID        0x00FF  /* 主服务 */
#define APP_BLE_CHR_RX_UUID     0xFF01  /* 手机 → ESP32（Write），本期仅占位 */
#define APP_BLE_CHR_TX_UUID     0xFF02  /* ESP32 → 手机（Read + Notify），数据走这里 */

/* ======================= IMU 预留（UART2） =======================
 * HC-08 弃用后 UART2 完全空出，独占给未来的 IMU。
 * ESP32-S3 的 UART0/1/2 硬件能力完全相同（都可 GPIO 矩阵任意映射、最高 5Mbps、都支持 DMA），
 * “把最强的留给 IMU”在这里等价于“给 IMU 一个不被控制台和输出占用的独立控制器”。
 * 默认关闭：imu_init() 为可控空实现，不初始化、不占资源。
 */
#define APP_ENABLE_IMU_UART     0
#define APP_IMU_UART            UART_NUM_2
#define APP_IMU_PIN_TX          GPIO_NUM_16
#define APP_IMU_PIN_RX          GPIO_NUM_15
#define APP_IMU_BAUD            115200
#define APP_IMU_RX_BUF_SIZE     1024

/* ======================= 自测开关 =======================
 * 置 1：不上真 UWB 也能验证「BLE → 小程序」整条链路。
 * 默认坐标 (100, 120) 落在电子围栏内（x∈[0,200], y∈[0,200]），
 * 便于确认 pkt[4]=1、pkt[5]=0。main.c 会在此基础上做小幅扫描，
 * 让坐标越过 200 cm 边界，可观察 pkt[4]/pkt[5] 的翻转。
 * 置 0：使用真实 UWB 串口数据（正式模式）。
 */
#define APP_SELFTEST_XY         0
#define APP_SELFTEST_X          100
#define APP_SELFTEST_Y          120

#endif /* __APP_CONFIG_H__ */
