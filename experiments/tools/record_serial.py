#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
串口日志录制器 —— 把 ESP32 UART0 的输出原样写入文件，供离线分析。

为什么不用串口助手/监视器：
  * 串口助手要手工点"保存"，切窗口容易丢数据；
  * idf.py monitor 本身不落盘，管道重定向又会干扰它的按键功能；
  * 本脚本专为长时间录制设计：自动重连、定时 flush、Ctrl+C 干净退出。

用法（必须用装了 pyserial 的那个 Python，见下面 REQUIRE）:
    python record_serial.py                      # 自动找口，默认 460800
    python record_serial.py -p COM5              # 指定串口
    python record_serial.py -p COM5 -o run1.txt  # 指定输出文件名
    python record_serial.py -p COM5 -q           # 静默（不实时回显）
    python record_serial.py -p COM5 -b 115200    # 旧固件（console 还是 115200）时用
    python record_serial.py -p COM5 --sync-with  # （已废弃）旧版 PC 对时，现用相对秒表

计时（默认行为）
    日志文件一打开，脚本会自动给板子发 LOG_START：
      * 板子秒表归零，并打出一行 >> LOG_START ... t=0:00:00.000
      * 所以文件里的第一条 TX 就是 t≈0，和板子的计时起点严格一致
    也就是说：**每次开始录制，板子时间都从 0:00:00.000 重新开始**。
    不想重置就用 --no-reset。

对时说明（--sync-with，已废弃）:
    早期用 PC 下发北京时间，现已被相对秒表取代，固件不再识别 SETTIME。
    保留参数只是为了旧命令不报错；新实验直接用默认行为即可。

注意: 波特率必须和固件的 CONFIG_ESP_CONSOLE_UART_BAUDRATE 一致，
      不一致会收到满屏乱码。本工程当前是 460800。

停止: Ctrl+C

REQUIRE: pyserial。ESP-IDF 自带的 Python 虚拟环境里就有。
    路径随 IDF 版本变化，形如 D:\\Espressif\\python_env\\idf5.x_py3.11_env\\Scripts\\python.exe
    （本机当前是 idf5.1_py3.11_env，因为本机只装了 ESP-IDF 5.1.2）
"""
import argparse
import datetime
import os
import sys
import time

# Windows 下用 msvcrt 做非阻塞按键检测（--hotkey 模式）。
# 非 Windows 平台 msvcrt 为 None，热键功能自动不可用。
try:
    import msvcrt
except ImportError:
    msvcrt = None

# Windows 控制台默认代码页是 GBK(cp936)。串口里一旦混入非 UTF-8 字节，
# decode(errors="replace") 会得到 U+FFFD，print 时 GBK 编不出来会抛
# UnicodeEncodeError，把整场录制打断。这里把 stdout 的 errors 改成 replace，
# 宁可显示 "?" 也不能中断录制（落盘的文件不受影响）。
if hasattr(sys.stdout, "reconfigure"):
    try:
        sys.stdout.reconfigure(errors="replace")
    except Exception:
        pass

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    sys.stderr.write(
        "缺少 pyserial。请用 ESP-IDF 的 Python 虚拟环境运行（路径随 IDF 版本变化）：\n"
        "  D:\\Espressif\\python_env\\idf5.1_py3.11_env\\Scripts\\python.exe record_serial.py ...\n"
        "（把 idf5.1 换成你本机 python_env 下实际存在的那个目录）\n")
    sys.exit(2)


def pick_port():
    """没有指定串口时尝试自动挑选。"""
    ports = list(list_ports.comports())
    if not ports:
        sys.stderr.write("未发现任何串口设备。请确认板子已插上、驱动已装。\n")
        sys.exit(2)
    if len(ports) == 1:
        p = ports[0]
        print(f"自动选择唯一串口: {p.device}  ({p.description})")
        return p.device
    print("发现多个串口，请用 -p 指定：")
    for p in ports:
        print(f"  {p.device:<8} {p.description}")
    sys.exit(2)


def main():
    ap = argparse.ArgumentParser(description="ESP32 串口日志录制")
    ap.add_argument("-p", "--port", help="串口名，如 COM5")
    ap.add_argument("-b", "--baud", type=int, default=460800,
                    help="波特率，默认 460800（与 sdkconfig 的 CONFIG_ESP_CONSOLE_UART_BAUDRATE 一致；"
                         "若固件还是旧的 115200，请显式传 -b 115200）")
    ap.add_argument("-o", "--out", help="输出文件，默认 log_<时间>.txt")
    ap.add_argument("-q", "--quiet", action="store_true", help="不实时回显到终端")
    ap.add_argument("--stamp", action="store_true",
                    help="每行前加主机时间戳（分析脚本同样能识别）")
    ap.add_argument("--no-reset", dest="no_reset", action="store_true",
                    help="打开文件后不给板子发 LOG_START（默认会发，让秒表从 0 开始）")
    ap.add_argument("--hotkey", dest="hotkey", action="store_true",
                    help="录制中按 M 键立即给板子打计时起点标记（秒表归零+LED闪）")
    ap.add_argument("--sync-with", dest="sync_with", action="store_true",
                    help="录制期间定时向板子发 SETTIME=<PC时间>（默认每 1.0s），"
                         "给固件日志里的时间戳提供权威时间源")
    ap.add_argument("--sync-interval", type=float, default=1.0,
                    help="--sync-with 的发送间隔（秒），默认 1.0")
    ap.add_argument("--sync-once", dest="sync_once", action="store_true",
                    help="只在开始时发一次 SETTIME（之后靠板子自己的计时器）")
    args = ap.parse_args()

    port = args.port or pick_port()
    if args.out:
        out_path = args.out
    else:
        ts = datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
        out_path = f"log_{ts}.txt"

    # 输出目录不存在时自动创建：`-o logs\run_01.txt` 是很自然的写法，
    # 但 open() 不会帮你建父目录，会抛 FileNotFoundError。
    out_dir = os.path.dirname(os.path.abspath(out_path))
    try:
        os.makedirs(out_dir, exist_ok=True)
    except OSError as e:
        sys.stderr.write(f"无法创建输出目录 {out_dir}: {e}\n")
        sys.exit(2)

    print(f"串口: {port} @ {args.baud} 8N1")
    print(f"输出: {os.path.abspath(out_path)}")
    print("开始录制，按 Ctrl+C 停止…\n")

    total_bytes = 0
    total_lines = 0
    t0 = time.time()

    try:
        ser = serial.Serial(port, args.baud, timeout=0.2)
    except Exception as e:
        sys.stderr.write(f"打开串口失败: {e}\n")
        sys.stderr.write("提示: 串口同一时间只能被一个程序占用，"
                         "请先关掉 VSCode 的 monitor 或串口助手。\n")
        sys.exit(1)

    # 有些板子打开串口会因 DTR/RTS 变化而复位，这里保持稳定电平
    try:
        ser.setDTR(False)
        ser.setRTS(False)
    except Exception:
        pass

    do_sync = args.sync_with or args.sync_once
    sync_interval = float("inf") if args.sync_once else args.sync_interval
    sync_count = 0
    marks = 0                          # --hotkey 模式下按 M 打了几次标记

    if do_sync:
        print(f"对时: 开启（{'仅一次' if args.sync_once else f'每 {sync_interval:.2f}s 一次'}，"
              f"发送 SETTIME=<PC系统时间>）")

    # 对时的第一步：先把一行数据读掉再发，保证 pyserial 接收缓冲里没有积压。
    # （Windows 下接收缓冲一满，驱动会连带丢弃“发送”方向的数据 —— 这就是之前
    #   SETTIME 发了却没反应的原因。）
    last_sync_mono = time.monotonic()

    try:
        with open(out_path, "w", encoding="utf-8", errors="replace", buffering=1) as f:
            last_flush = time.time()

            # ============ 默认：打开文件时先归零一次 ============
            # 加 --hotkey 时跳过（改为录制中手动按 M 打标记，起点由你决定）。
            if not args.no_reset and not args.hotkey:
                time.sleep(0.15)            # 让板子把已经打出的日志发完，避免命令被冲
                wrote = False
                for attempt in range(5):
                    try:
                        ser.reset_input_buffer()
                        ser.write(b"LOG_START\r\n")
                        ser.flush()
                        wrote = True
                        print("计时: 已发送 LOG_START，板子秒表从 0 开始")
                        break
                    except Exception as e:
                        print(f"  LOG_START 发送失败({attempt + 1}): {e}")
                        time.sleep(0.1)
                if not wrote:
                    print("  !! 没能发送 LOG_START，秒表不会归零")

            while True:
                try:
                    data = ser.readline()          # 按行读，天然对齐
                except serial.SerialException as e:
                    print(f"\n串口异常: {e}")
                    break

                # ---- 热键：录制中按 M 立刻打计时起点标记 ----
                if args.hotkey and msvcrt and msvcrt.kbhit():
                    ch = msvcrt.getwch()
                    if ch.lower() == "m":
                        # 读完这一行时接收缓冲是空的，此刻写命令最不容易被丢
                        try:
                            ser.write(b"MARK\r\n")
                            ser.flush()
                            marks += 1
                            print(f"\n[MARK #{marks}] 已发送 > 板子秒表归零、LED 闪一下")
                        except Exception as e:
                            print(f"\n[MARK] 发送失败: {e}")

                # ---- 对时：读完之后、写之前，趁接收缓冲是空的立刻发 ----
                # 50 Hz 日志是连续的，永远等不到“连续读不到数据”的空闲，
                # 所以这里不再等空闲，而是“每读完一行就看该不该对时”。
                if do_sync and time.monotonic() >= last_sync_mono + \
                        (float("inf") if args.sync_once else args.sync_interval):
                    now = datetime.datetime.now()
                    cmd = ("SETTIME=" + now.strftime("%Y-%m-%d %H:%M:%S.") +
                           f"{now.microsecond // 1000:03d}")
                    try:
                        ser.write((cmd + "\r\n").encode("ascii"))
                        ser.flush()
                        sync_count += 1
                        if sync_count <= 3:
                            print(f"[对时] -> {cmd}")
                    except Exception:
                        pass
                    last_sync_mono = time.monotonic()
                    if args.sync_once:
                        do_sync = False        # 只发一次

                if not data:
                    # 空闲时定期 flush，避免掉电丢缓冲
                    if time.time() - last_flush > 1.0:
                        f.flush()
                        last_flush = time.time()
                    continue

                text = data.decode("utf-8", errors="replace").rstrip("\r\n")
                total_bytes += len(data)
                total_lines += 1

                if args.stamp:
                    now = datetime.datetime.now().strftime("%H:%M:%S.%f")[:-3]
                    f.write(f"[{now}] {text}\n")
                else:
                    f.write(text + "\n")

                if not args.quiet:
                    print(text)

                if time.time() - last_flush > 1.0:
                    f.flush()
                    last_flush = time.time()
    except KeyboardInterrupt:
        print("\n\n已停止录制。")
    finally:
        try:
            ser.close()
        except Exception:
            pass

    dur = time.time() - t0
    size = os.path.getsize(out_path) if os.path.exists(out_path) else 0
    print(f"时长 {dur:.1f} s，{total_lines} 行，{total_bytes} 字节")
    if do_sync:
        print(f"共发送对时命令 {sync_count} 次")
    if args.hotkey:
        print(f"共打标记 {marks} 次")
    print(f"文件: {os.path.abspath(out_path)}  ({size} 字节)")
    print("\n下一步分析:")
    print(f"  python analyze_log.py \"{out_path}\"")


if __name__ == "__main__":
    main()
