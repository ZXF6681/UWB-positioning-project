# 论文实验 · ESP32-S3 时间戳与原始测距

本目录用于录制 UWB 定位实验数据。固件输出相对时间、位置和 A–F 六路原始测距。比赛展示程序位于[仓库根目录的 esp_uwb](../esp_uwb/)。

| 资料 | 入口 |
|---|---|
| 实验固件 | [ESP-IDF 工程](esp_uwb/) · [主程序](esp_uwb/main/main.c) · [配置参数](esp_uwb/main/app_config.h) |
| 日志工具 | [全部工具](tools/) · [串口录制](tools/record_serial.py) · [提取 TX 行](tools/extract_tx.py) · [统计分析](tools/analyze_log.py) |
| 原始操作记录 | [PowerShell 命令 TXT](记录日志时，需要在powershell中运行的语句.txt) |

原始 TXT 保留了本机路径、不同的示例端口、旧版对时步骤以及 `test` 和 `logs` 两种目录。使用当前固件时，按下面的步骤操作即可。

## 1. 准备串口

在 **ESP-IDF 5.1 PowerShell** 中进入仓库根目录。以下示例在同一个窗口依次运行。已配置 ESP-IDF 环境时无需再次加载脚本。普通 PowerShell 可参考 [idf-env.ps1](tools/idf-env.ps1) 中的路径参数，先确认与本机的安装位置一致。

```powershell
Set-Location .\experiments
python -m serial.tools.list_ports -v
$port = 'COM5'
```

把 `COM5` 换成实际的 ESP32 控制台串口。默认录制波特率为 **460800**，固件与 UWB 模块之间的 UART1 使用 115200。录制前关闭占用同一串口的监视器或串口助手。

## 2. 编译和烧录（已烧录可跳过）

确认目标板是 ESP32-S3。以下命令会向选定的设备写入固件。

```powershell
Push-Location .\esp_uwb
idf.py build
if ($LASTEXITCODE -eq 0) { idf.py -p $port flash }
Pop-Location
```

工程附带的 VS Code 设置使用原开发环境的安装路径和串口号。如用 VS Code，请先按本机环境调整。

## 3. 录制与计时

每轮使用不同的文件名，已有同名日志会被覆盖。脚本会创建日志目录。默认录制会发送 `LOG_START`，开启日志并让秒表重新计时。按 **Ctrl+C** 停止录制。

```powershell
$log = "logs\run_$(Get-Date -Format 'yyyyMMdd_HHmmss').txt"
python .\tools\record_serial.py -p $port -o $log
```

如需和视频动作同步，可改用下面的手动起点模式。先让设备重新上电或发送 `REARM`，待运行后开始录制。在目标时刻按终端中的 **M** 或板上的 **BOOT** 键。每轮仅认第一次触发，`--:--:--.---` 表示计时尚未开始。

```powershell
$log = "logs\manual_$(Get-Date -Format 'yyyyMMdd_HHmmss').txt"
python .\tools\record_serial.py -p $port -o $log --hotkey
```

当前固件使用[相对秒表](esp_uwb/main/net_time.c)，[命令处理代码](esp_uwb/main/log_switch.c)不处理旧版 `SETTIME`。实验无需运行 `settime.py`。

## 4. 从副本提取测距数据

在同一窗口继续操作，`$log` 指向刚录完的 TXT。若另开窗口，请进入 `experiments` 并将 `$log` 设为已录制的文件路径。

固件会输出 `TX,0:00:00.020,...`，两个解析脚本的时间格式要求两位小时。以下命令只在分析副本中为一位数小时补零，保留原始日志。

```powershell
$copy = $log -replace '\.txt$', '.analysis.txt'
Get-Content -LiteralPath $log -Encoding UTF8 | ForEach-Object {
    $_ -replace 'TX,([0-9]):', 'TX,0$1:'
} | Set-Content -LiteralPath $copy -Encoding UTF8
python .\tools\extract_tx.py $copy
python .\tools\analyze_log.py $copy
```

- **`*.analysis.tx.txt`** 保留 TX 行及 `A=…` 到 `F=…` 的测距字段。做原始测距分析时请使用此文件或原日志。
- `*.analysis_tx.csv` 和 `*.analysis_report.txt` 提供发送记录和统计结果。TX 统计 CSV 不包含六路测距列。
- 当前配置关闭了逐帧 RX 日志。若报告显示 RX 为零，请先检查 TX 行和实际测距字段。