#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
settime.py —— 把 PC（Windows）的系统时间发给 ESP32，作为日志时间戳的来源

背景
    ESP32 现场连手机热点很不稳定，会让板子占着射频还经常掉线。
    而 PC 一旦联网，Windows 会自动用 NTP 校时，系统时间本身就很准。
    所以改为：PC 通过串口把当前北京时间发给板子
        SETTIME=2026-11-28 11:45:23.456
    板子收到后建立时间锚点，之后用硬件计时器外推，50 Hz 下毫秒稳定、单调递增。

用法
    # 只发一次（录制开始前对齐一次，之后板子自己走，晶振漂移约 0.02 ms/s）
    python tools\\settime.py -p COM8

    # 跟着录制一起跑：整个录制期间持续对时（每 0.2 s 一次），误差可压到 1 ms 级
    python tools\\settime.py -p COM8 --watch

    # 指定每隔多久发一次
    python tools\\settime.py -p COM8 --watch --interval 1.0

注意
    * 串口同一时间只能被一个程序占用！这个脚本会占着串口。
      需要“边录日志边持续对时”时，请用 record_serial.py --sync-with 让它在
      同一个进程里自动发 SETTIME（见 record_serial.py 说明），不要同时开两个程序。
    * 波特率必须和固件控制台的 CONFIG_ESP_CONSOLE_UART_BAUDRATE 一致（本项目 460800）。
    * 板子在 50 Hz 刷日志时串口很忙，命令可能被吞；本脚本会追加回车，
      并尽量读取 ``>> 对时成功`` 的确认行（读不到不代表失败）。
"""
import argparse
import datetime
import sys
import time

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    sys.stderr.write(
        "缺少 pyserial。请用 ESP-IDF 的 Python 运行：\n"
        "  D:\\Espressif\\python_env\\idf5.1_py3.11_env\\Scripts\\python.exe settime.py -p COM8\n")
    sys.exit(2)

if hasattr(sys.stdout, "reconfigure"):
    try:
        sys.stdout.reconfigure(errors="replace")
    except Exception:
        pass


def build_cmd(now=None):
    """生成 SETTIME=YYYY-MM-DD HH:MM:SS.mmm，时间取本机（Windows 已 NTP 校时）。"""
    now = now or datetime.datetime.now()
    return "SETTIME=" + now.strftime("%Y-%m-%d %H:%M:%S.") + f"{now.microsecond // 1000:03d}"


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


def send_once(ser, verbose=True):
    """发一条 SETTIME。

    关键：先把 PC 端接收缓冲里积压的日志清掉。
    板子 50 Hz 刷日志时，PC 的 pyserial 接收缓冲（默认 4096 字节）如果一直没人读，
    Windows 驱动会直接丢弃**发送**方向的数据 —— 这正是之前 SETTIME 发了却
    "板子回复：没看到确认"、时间戳一直不变的原因。
    """
    try:
        ser.reset_input_buffer()
    except Exception:
        pass
    cmd = build_cmd()
    ser.write((cmd + "\r\n").encode("ascii", "ignore"))
    ser.flush()
    if verbose:
        print(f"  -> {cmd}")
    return cmd


def drain_acks(ser, timeout=1.2):
    """发送后持续读串口，找 '>> 对时成功' 确认行。

    必须一边读一边清：这里读得越多，下一次写命令越不会被丢。
    """
    deadline = time.time() + timeout
    buf = b""
    while time.time() < deadline:
        chunk = ser.read(8192)
        if chunk:
            buf += chunk
            if "对时成功".encode("utf-8") in buf or "对时成功" in buf.decode("utf-8", "replace"):
                return True
        else:
            time.sleep(0.01)
    return False


def verify_status(ser, timeout=1.5):
    """读一会儿日志，找状态行里的 '时间对时N秒前'，确认真的是对上了。"""
    deadline = time.time() + timeout
    buf = b""
    while time.time() < deadline:
        chunk = ser.read(8192)
        if chunk:
            buf += chunk
    text = buf.decode("utf-8", "replace")
    for ln in text.splitlines():
        if "时间对时" in ln:
            return ln.strip()
    return None


def main():
    ap = argparse.ArgumentParser(description="把 PC 系统时间发给 ESP32（日志时间戳来源）")
    ap.add_argument("-p", "--port", help="串口，如 COM8")
    ap.add_argument("-b", "--baud", type=int, default=460800,
                    help="波特率，默认 460800（与 sdkconfig 的 CONFIG_ESP_CONSOLE_UART_BAUDRATE 一致）")
    ap.add_argument("--watch", action="store_true",
                    help="持续对时（默认每 0.2 s 一次），Ctrl+C 停止")
    ap.add_argument("--interval", type=float, default=0.2,
                    help="--watch 模式下的发送间隔（秒），默认 0.2")
    args = ap.parse_args()

    port = args.port or pick_port()

    try:
        ser = serial.Serial(port, args.baud, timeout=0.1)
    except Exception as e:
        sys.stderr.write(f"打开串口失败: {e}\n")
        sys.stderr.write("提示: 串口同一时间只能被一个程序占用，"
                         "请先关掉 VSCode 的 monitor / 串口助手 / 录制脚本。\n")
        return 1

    try:
        ser.setDTR(False)
        ser.setRTS(False)
    except Exception:
        pass

    print(f"串口: {port} @ {args.baud} 8N1")
    print(f"板子当前时间（对时前）: {build_cmd()}")

    if not args.watch:
        send_once(ser)
        ok = drain_acks(ser)
        if ok:
            print("板子回复: 对时成功")
            st = verify_status(ser)
            if st:
                print("状态行确认:", st[-80:])
        else:
            # 没读到确认就重发几次（日志很密时第一发可能被吞）
            for retry in range(1, 6):
                print(f"  没看到确认，重发第 {retry} 次…")
                send_once(ser, verbose=False)
                if drain_acks(ser):
                    ok = True
                    break
            print("板子回复:", "对时成功" if ok else "多次重发仍未确认，请检查串口/固件")
        ser.close()
        print("\n已发送。之后板子自己计时，晶振漂移约 0.02 ms/s（1 分钟约 1.2 ms）。")
        return 0

    print(f"持续对时模式，每 {args.interval:.2f}s 一次，Ctrl+C 停止…\n")
    sent = 0
    t0 = time.time()
    confirmed = 0
    try:
        while True:
            send_once(ser, verbose=(sent < 3))
            sent += 1
            # 每发一次都读一下，既确认成功、也把接收缓冲清空，防止下一发被丢
            if drain_acks(ser, timeout=0.25):
                confirmed += 1
            time.sleep(max(0.02, args.interval - 0.25))
            if sent % 30 == 0:
                print(f"  [已发 {sent} 次，确认 {confirmed} 次]")
    except KeyboardInterrupt:
        print("\n已停止。")
    finally:
        try:
            ser.close()
        except Exception:
            pass

    print(f"共发送 {sent} 次，确认 {confirmed} 次，用时 {time.time() - t0:.1f}s")
    return 0


if __name__ == "__main__":
    sys.exit(main())
