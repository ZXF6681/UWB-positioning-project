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
 * 开启后可以输出三类行：
 *   RX,<ms>,<type>,<fix>,<x>,<y>,<z>,<cal>,<proto>,<loc>,<tagid>,<d0..d15>
 *   TX,<相对时间>,<围栏内>,<报警>,<x>,<y>,<pkt14hex>,<ok>,A=..,..,F=..
 *   ER,<ms>,<reason>
 * 行首 `I (12345) UWB: ` 是 ESP-IDF 自带前缀，分析脚本会自动跳过。
 * 关掉后回到原来每 500ms 一条的中文汇总日志。
 */
#define APP_LOG_CSV             1

/* 是否输出 UWB 收包逐帧日志（RX,xxx,A,...）。
 * 0 = 只看 TX（发包）数据，串口更清爽、带宽占用大约减半。
 * 排查“到底有没有收到 UWB 数据”时改成 1 再烧；平时不需要看。
 * 注意：RX 行关掉后，A~F 测距仍会照常出现在 TX 行末尾，不影响实验数据。 */
#define APP_LOG_RX              0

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
 * 单位 cm。本文件里只作为场地记录/注释，不参与计算。
 * 注意 y 轴方向：A、D 是 y=0 那一侧，B、C 是 y=1080 那一侧。
 *
 *    B(0,1080) ─────────────── C(600,1080)
 *       │                            │
 *       │                    ┌─────┐ │
 *       │      电子围栏       │     │ │   ← 围栏 x 到 900，伸出右边界 300 cm
 *       │  (240,180)~(900,720)└─────┘ │
 *       │                            │
 *    A(0,0)  ─────────────── D(600,0)
 *
 * 基站摆放范围：x 0~600 cm，y 0~1080 cm。围栏右边界 x=780 超出基站连线，见下面说明。
 */
#define SITE_ANCHOR_A_X         0
#define SITE_ANCHOR_A_Y         0
#define SITE_ANCHOR_B_X         0
#define SITE_ANCHOR_B_Y         1080
#define SITE_ANCHOR_C_X         600
#define SITE_ANCHOR_C_Y         1080
#define SITE_ANCHOR_D_X         600
#define SITE_ANCHOR_D_Y         0

/* ======================= 电子围栏（报警区域） =======================
 * 一个轴对齐矩形，单位 cm，**四边都含**（闭区间）：
 *     FENCE_X1 <= x <= FENCE_X2  且  FENCE_Y1 <= y <= FENCE_Y2
 *
 * 本次实验参数：两个对角点 (240, 180) 与 (900, 720)，
 * 即 x ∈ [240, 900]，y ∈ [180, 720]（宽 660 cm，高 540 cm）。
 *
 * ⚠ 注意：围栏右边界 x=900 超出了基站摆放的 x 范围（A/B 在 x=0，C/D 在 x=600，
 *   即基站连线只覆盖 x 0~600）。围栏右半边（x 600~900，共 300 cm）落在外侧，
 *   UWB 只能靠外推，精度会明显变差。如果不是预期的场地布置，请核对围栏坐标
 *   或把 C/D 基站往右挪。
 *
 * 结果写入 7 字节包的哪一位，见 uwb_packet.c 的 uwb_build_packet()：
 *     pkt[4] = 是否在围栏内（1=在内, 0=在外）
 *     pkt[5] = 报警标志（1=报警）
 */
#define FENCE_X1                240
#define FENCE_Y1                180
#define FENCE_X2                900
#define FENCE_Y2                720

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

/* ======================= 时间来源：由主机下发（板子不联网） =======================
 * ESP32 不再连接 Wi-Fi / SNTP —— 现场连手机热点很不稳定，而且会占射频。
 * PC 联网后 Windows 会自动 NTP 校时，所以由 PC 把系统时间通过串口发给板子，
 * 板子收到后建立“时间锚点”，之后用 esp_timer 外推，50 Hz 下毫秒稳定、单调递增。
 *
 * 手工发一次：
 *     SETTIME=2026-11-28 11:45:23.456
 * 或者在 PC 上用 tools/settime.py 自动发送（见该脚本说明）：
 *     python tools\settime.py -p COM8
 *
 * 精度说明：主晶振约 ±20 ppm，每秒漂移 0.02 ms。录制开始前发一次，几百秒内误差 < 10 ms。
 *          想把误差压到 1 ms 级，可以让 settime.py 在录制全程持续发送（它每 0.2 s 一次）。
 */
#define APP_LOG_DIST_A_TO_F     1

/* ======================= BLE 输出开关（录制日志时用） =======================
 * 0 = 【日志录制模式】完全不启动 BLE：不初始化 NimBLE、不广播、不连接。
 * 1 = 【正常运行模式】启动 BLE，50 Hz 把 7 字节包 Notify 给微信小程序。
 *
 * 注意：这个开关是**启动时决定**的。NimBLE 一旦初始化，IDF 没有公开 API 能安全卸载，
 * 所以不能运行中切换，只能改这里重新烧录。
 */
#define APP_ENABLE_BLE          1

/* ======================= 计时起点 LED 标记 =======================
 * 录日志过程中按下标记（串口发 MARK / 按板子 BOOT 键），板子会：
 *   1) 把秒表归零（t = 0:00:00.000）
 *   2) 日志打一行 MARK,<来源>,t=0:00:00.000,tick=...
 *   3) 点亮 LED 一段时间，方便你在视频里找到“这一帧”
 *
 * 灯型：
 *   APP_LED_TYPE = 0  普通 GPIO LED（高电平亮）—— 零依赖，接个 LED 就能用
 *   APP_LED_TYPE = 1  WS2812 类 RGB 灯（RMT 时序，默认白色）
 *
 * 引脚：
 *   ESP32-S3-DevKitC 板载 RGB 灯一般在 GPIO48；部分旧版板子是 GPIO38。
 *   若你的板子不是这两种，改成你实际接 LED 的引脚。
 *   如果你打算外接一颗普通 LED，把 APP_LED_TYPE 设为 0 并改成那个引脚。
 *
 * 若板子上的 RGB 灯不亮（灯型/引脚不匹配），日志里的 MARK 行仍然有效，
 * 只是少了视频对时的参照。
 */
#define APP_LED_TYPE            1       /* 1 = WS2812 RGB，0 = 普通 GPIO LED */
#define APP_LED_GPIO            48      /* S3-DevKitC 板载 RGB 灯；老版板子可能是 38 */
#define APP_LED_MARK_MS         200     /* 闪灯持续时长（ms），要够长才能被摄像头拍到 */
#define APP_LED_BOOT_BUTTON     1       /* 1 = 允许按 BOOT 键(GPIO0)触发标记 */
#define APP_BOOT_GPIO           0       /* BOOT 键，低电平有效 */

/* ======================= 串口逐条日志开关（在线可切） =======================
 * 与 APP_ENABLE_BLE 相反：日志默认开，现场最焦头烂额时肯定希望有日志。
 * 置 0 后不再输出逐条 TX/RX，只保留 5 秒一次的状态行；串口里发 LOG_ON / LOG_OFF 也可切。
 */
#define APP_LOG_ENABLE          1

/* ======================= 自测开关 =======================
 * 置 1：不上真 UWB 也能验证「BLE → 小程序」整条链路。
 * 默认坐标 (500, 400) 落在电子围栏内（x∈[240,900], y∈[180,720]），
 * 便于确认 pkt[4]=1、pkt[5]=0。改成 (200, 100) 可验证围栏外。
 * 置 0：使用真实 UWB 串口数据（正式模式）。
 */
#define APP_SELFTEST_XY         0
#define APP_SELFTEST_X          500
#define APP_SELFTEST_Y          400

#endif /* __APP_CONFIG_H__ */
