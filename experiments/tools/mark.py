#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
mark.py —— 给板子打一个“计时起点”标记（秒表归零 + LED 闪一下）

用法
    python tools\\mark.py -p COM5

    # 连按回车不停打标记（标定用，或者一分钟内要多次起点）
    python tools\\mark.py -p COM5 --repeat

注意
    * 串口同一时间只能被一个程序占用。录制时**不要**开另一个窗口跑这个脚本，
      直接用 record_serial.py 的交互按键（录日志时按 M 就行）。
    * 波特率必须与固件控制台一致（本项目 460800）。

工作方式
    发送一行 "MARK\\r\\n" 给板子，板子会：
      1) 把秒表归零（t=0:00:00.000）
      2) 点亮 LED 约 200 ms
      3) 日志打一行  W (...) MARK: >> MARK,SERIAL,t=0:00:00.000,tick=...
    你在视频里找到灯亮那一帧，就是计时起点。
"""
import argparse
import sys
import time

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    sys.stderr.write(
        "缺少 pyserial。请用 ESP-IDF 的 Python 运行：\n"
        "  D:\\Espressif\\python_env\\idf5.1_py3.11_env\\Scripts\\python.exe mark.py -p COM5\n")
    sys.exit(2)

if hasattr(sys.stdout, "reconfigure"):
    try:
        sys.stdout.reconfigure(errors="replace")
    except Exception:
        pass


def pick_port():
    ports = list(list_ports.comports())
    if not ports:
        sys.stderr.write("未发现任何串口。请确认板子已插上。\n")
        sys.exit(2)
    if len(ports) == 1:
        p = ports[0]
        print(f"自动选择唯一串口: {p.device}  ({p.description})")
        return p.device
    print("发现多个串口，请用 -p 指定：")
    for p in ports:
        print(f"  {p.device:<8} {p.description}")
    sys.exit(2)


def send_mark(ser):
    ser.write(b"MARK\r\n")
    ser.flush()


def drain(ser, timeout=0.5):
    """读一下日志，找 MARK 确认行。同时把接收缓冲清空，避免下次写被丢。"""
    deadline = time.time() + timeout
    buf = b""
    while time.time() < deadline:
        chunk = ser.read(8192)
        if chunk:
            buf += chunk
    text = buf.decode("utf-8", "replace")
    for ln in text.splitlines():
        if "MARK:" in ln and ">>MARK" in ln.replace(" ", ""):
            return ln.strip()
    return None


def main():
    ap = argparse.ArgumentParser(description="给 ESP32 打计时起点标记")
    ap.add_argument("-p", "--port", help="串口，如 COM5")
    ap.add_argument("-b", "--baud", type=int, default=460800)
    ap.add_argument("-r", "--repeat", action="store_true",
                    help="每按一次回车打一次标记；输入 q 退出")
    args = ap.parse_args()

    port = args.port or pick_port()

    try:
        ser = serial.Serial(port, args.baud, timeout=0.1)
    except Exception as e:
        sys.stderr.write(f"打开串口失败: {e}\n")
        sys.stderr.write("提示: 串口只能被一个程序占用，请先关掉 monitor / 录制脚本。\n")
        return 1

    try:
        ser.setDTR(False)
        ser.setRTS(False)
    except Exception:
        pass

    print(f"串口: {port} @ {args.baud} 8N1")

    try:
        if not args.repeat:
            send_mark(ser)
            ack = drain(ser, timeout=1.0)
            if ack:
                print("板子确认:", ack)
            else:
                # 重发几次（日志很密时第一发可能被冲掉）
                for i in range(1, 6):
                    print(f"  没看到确认，重发第 {i} 次…")
                    send_mark(ser)
                    ack = drain(ser, timeout=0.8)
                    if ack:
                        print("板子确认:", ack)
                        break
                else:
                    print("!! 多次重发仍未确认，检查串口/固件是否支持 MARK")
            print("LED 应该已经闪了一下。")
            return 0

        print("回车 = 打一个标记，q = 退出")
        while True:
            cmd = input("> ").strip().lower()
            if cmd == "q":
                break
            send_mark(ser)
            ack = drain(ser, timeout=0.6)
            print("  已打标记" + (f"：{ack}" if ack else "（未收到确认）"))
        return 0
    except KeyboardInterrupt:
        print("\n已停止。")
        return 0
    finally:
        ser.close()


if __name__ == "__main__":
    sys.exit(main())
