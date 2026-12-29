# PG3.9 定位系统 · C 配置 V6.8

第一次搭建系统，建议先看 [系统说明书](D-DWM-PG说明书%28CodeV6.8%29.pdf)，再按 [搭建步骤](PG定位系统搭建说明/PG定位系统搭建说明.pdf) 布置基站和标签，最后对照 [参数配置](PG定位系统参数配置说明/PG定位系统参数配置说明.pdf) 检查设置。

[下载非视频资料包](https://github.com/ZXF6681/UWB-positioning-project/releases/download/pg39-docs-v6.8/PG3.9-V6.8-materials.zip) · [六个教学视频](源码视频教程/) · [原始文件对应表](资料清单.csv)

## 按任务查资料

| 我要做什么 | 资料与工程 |
|---|---|
| 查看硬件和接口 | [硬件框架](PG定位系统硬件框架概述.pdf) · [电路原理图](D-DWM-PG3.9%28U%29原理图.pdf) · [PCB 孔位图](PG3.9孔位图.PcbDoc) · [DW3000 数据手册与 API](DW3000资料/) |
| 理解测距与定位 | [程序框架](PG定位系统原理及程序框架介绍.pdf) · [滤波算法](PG滑动取极值的滤波算法说明.pdf) · [LinkPG 通讯结构](LinkPG通讯结构和空间说明.pdf) |
| 排查精度与信号 | [精度测试](PG定位系统精度测试文件.pdf) · [干扰与遮挡](UWB信号干扰遮挡影响因素.pdf) · [基站接收强度](基站接收强度说明书.pdf) · [晶振修改](PG晶振修改说明.pdf) |
| 连接标签和手机 | [手环与工牌](PG定位系统手环工牌标签使用说明/) · [OTG 模块和安卓工具](OTG模块使用说明书/) |
| 烧录固件 | [ST-LINK 教程](ST-LINK驱动与说明/PG模块使用ST-LINK下载程序步骤.pdf) · [ST-LINK 驱动](ST-LINK驱动与说明/) · [串口下载教程](串口下载固件说明/串口下载程序步骤.pdf) · [GD32F1 工具](串口下载固件说明/GD32F1程序下载说明/) |
| 调试串口与协议 | [串口驱动](串口驱动/) · [串口助手](串口助手软件/) · [Arduino 示例](Arduino解析PGModbus协议/) · [STM32 示例](STM32解析PGModbus协议/) |
| 记录和展示轨迹 | [导出定位数据](PG系统导出定位数据说明/PG系统导出定位数据说明书.pdf) · [篮球场示例地图](地图示例-篮球场.jpg) |

## 开发入口

先看 [Keil 与 Visual Studio 工程打开说明](Keil及VS上位机工程文件打开说明.pdf) 和 [版本更新说明](D-DWM-PG3.9定位系统源码_C配置/更新说明.docx)。

| 模块 | 工程入口 | 源码位置 |
|---|---|---|
| 基站与标签固件 | [stm32F103xx.uvprojx](../PG3.9_32底层源码C配置/Project/stm32F103xx.uvprojx) | [主程序](../PG3.9_32底层源码C配置/User/main.c) · [TWR 测距](../PG3.9_32底层源码C配置/TWR/) |
| Windows 上位机 | [PGRtls.sln](D-DWM-PG3.9定位系统源码_C配置/C配置上位机源码/PGRtls.sln) | [C# 工程](D-DWM-PG3.9定位系统源码_C配置/C配置上位机源码/PGRtls/) · [编译说明](上位机源码编译说明.pdf) |
| STM32 协议解析 | [Project.uvprojx](STM32解析PGModbus协议/32底层源码/Project.uvprojx) | [main.c](STM32解析PGModbus协议/32底层源码/User/main.c) |
| Arduino 协议解析 | [Project.ino](Arduino解析PGModbus协议/Parse_Modbus/Project/Project.ino) | [使用说明](Arduino解析PGModbus协议/Arduino说明.docx) |

基站与标签工程放在仓库根目录，和本资料目录并列。下载离线包后请保留这两个目录的相对位置。上位机工程使用 .NET Framework 4.7.2，已取消本机签名文件引用和固定发布路径。如需签名，请使用自己的证书。

## 教学视频

| 序号 | 点击下载原始 MP4 | 大小 |
|---:|---|---:|
| 1 | [UWB 定位与 PG 系统测距原理](https://github.com/ZXF6681/UWB-positioning-project/releases/download/pg39-docs-v6.8/01-uwb-positioning.mp4) | 103.2 MiB |
| 2 | [嵌入式源码讲解](https://github.com/ZXF6681/UWB-positioning-project/releases/download/pg39-docs-v6.8/02-embedded-source.mp4) | 236.8 MiB |
| 3 | [上位机源码讲解](https://github.com/ZXF6681/UWB-positioning-project/releases/download/pg39-docs-v6.8/03-pc-source.mp4) | 121.1 MiB |
| 4 | [ST-LINK 下载程序](https://github.com/ZXF6681/UWB-positioning-project/releases/download/pg39-docs-v6.8/04-stlink.mp4) | 44.2 MiB |
| 5 | [GD32 串口烧录](https://github.com/ZXF6681/UWB-positioning-project/releases/download/pg39-docs-v6.8/05-gd32.mp4) | 2.3 MiB |
| 6 | [导出定位数据](https://github.com/ZXF6681/UWB-positioning-project/releases/download/pg39-docs-v6.8/06-data-export.mp4) | 43.5 MiB |

## 文件说明

- [资料清单](资料清单.csv) 按原路径列出所有文件的公开位置、处理方式和公开版本 SHA-256。视频单独下载，其他资料可从本页顶部整包下载。
- 上位机 ZIP 已重新打包，不包含临时签名文件、个人发布历史和绝对路径清单。两套 Keil 工程均已去掉固定调试器序列号和个人界面缓存。Office 临时锁文件已省略。
- 驱动、安装包、固件与源码来自随附资料，未逐项安装或实机测试。请按硬件型号与操作系统选择，保留各文件的版权与使用声明。
