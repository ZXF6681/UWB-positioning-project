# UWB 定位项目

本仓库包含 PG3.9 定位系统的 C 配置 V6.8 资料、上位机和基站与标签源码，以及用于比赛展示和论文实验的 ESP 程序。

**[按任务查找硬件与软件资料](PG3.9-V6.8/)** · [下载非视频资料包](https://github.com/ZXF6681/UWB-positioning-project/releases/download/pg39-docs-v6.8/PG3.9-V6.8-materials.zip) · [下载教学视频](PG3.9-V6.8/源码视频教程/)

| 组员任务 | 常用入口 |
|---|---|
| 搭建系统 | [说明书](PG3.9-V6.8/D-DWM-PG说明书%28CodeV6.8%29.pdf) · [搭建步骤](PG3.9-V6.8/PG定位系统搭建说明/) · [参数配置](PG3.9-V6.8/PG定位系统参数配置说明/) |
| 硬件设计 | [原理图](PG3.9-V6.8/D-DWM-PG3.9%28U%29原理图.pdf) · [孔位图](PG3.9-V6.8/PG3.9孔位图.PcbDoc) · [芯片手册](PG3.9-V6.8/DW3000资料/) |
| 固件开发与下载 | [STM32 基站与标签](PG3.9_32底层源码C配置/) · [ST-LINK](PG3.9-V6.8/ST-LINK驱动与说明/) · [串口烧录](PG3.9-V6.8/串口下载固件说明/) |
| 上位机与数据 | [Windows 上位机](PG3.9-V6.8/D-DWM-PG3.9定位系统源码_C配置/) · [导出定位数据](PG3.9-V6.8/PG系统导出定位数据说明/) |
| 论文实验 | [实验固件与操作步骤](experiments/) · [数据记录工具](experiments/tools/) · [PowerShell 命令原文](experiments/记录日志时，需要在powershell中运行的语句.txt) |
| 比赛展示与协议 | [ESP 展示程序](esp_uwb/) · [Arduino 解析](PG3.9-V6.8/Arduino解析PGModbus协议/) · [STM32 解析](PG3.9-V6.8/STM32解析PGModbus协议/) |

原资料包中的基站与标签工程沿用仓库已有目录。视频单独放在 [Releases](https://github.com/ZXF6681/UWB-positioning-project/releases/tag/pg39-docs-v6.8)，克隆源码时无需下载视频。
