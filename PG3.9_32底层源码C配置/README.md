# PG3.9 定位系统 · STM32 底层源码（C 配置）

用 Keil µVision 打开 [Project/stm32F103xx.uvprojx](Project/stm32F103xx.uvprojx)，选择 **DWM3000** 目标。工程配置的芯片是 STM32F103CB，编译器是 ARM Compiler 5.06 update 6（build 750）。请保留各子目录的相对位置。

| 目录 | 内容 |
| --- | --- |
| [User](User/) | [主程序](User/main.c)、串口、SPI、显示和 MODBUS 等外设与协议代码 |
| [TWR](TWR/) | 基站和标签的测距流程、滤波与定位计算 |
| [Decawave](Decawave/) | UWB 器件驱动和平台适配 |
| [Libraries](Libraries/) · [MathLib](MathLib/) · [USB](USB/) | STM32 外设库、CMSIS、数学库和 USB 支持 |
| [Project](Project/) | Keil 工程与调试配置 |
| [Output](Output/) | 资料包自带的两份 HEX 固件和分散加载文件 |
| Doc · Listings | 预留文档目录和 Keil 列表输出目录 |

工程编译会写入 `Output/stm32F103xx.hex`。仓库中的固件来自原资料包，烧录前请核对硬件型号和固件版本。部分源码注释使用中文本地编码，如显示乱码可尝试 GBK 打开。

保留了原文件中的作者和使用声明，参见 [CMSIS 许可文件](Libraries/CMSIS/License.doc)。[OLED 源文件](User/OLED/oled.c)和[对应头文件](User/OLED/oled.h)注明仅供学习，其他用途需获得作者许可。

导入时已省略 Keil 个人界面缓存，移除调试配置中固定的 ST-LINK 序列号。调试时请在 Keil 中选择自己的探针。