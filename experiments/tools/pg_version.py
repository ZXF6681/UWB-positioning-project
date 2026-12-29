#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
pg_version.py —— 不打开配置软件，直接读 D-DWM-PG 基站的固件版本/机型

背景
    LinkPG 配置软件在连上设备后，会先读 115 个保持寄存器（01 03 00 00 00 73，
    应答 235 字节），然后拿其中的版本字节做严格比较：
        D-DWM-PG.cs:  readonly byte App_Version = 66;   // 本软件只认 V6.6
        D-DWM-PG.cs:  if (temp[225] != App_Version) -> "不支持此设备固件版本"
    版本号对不上时它只弹一句笼统的提示，不告诉你设备到底是哪个版本。
    本脚本把那 235 字节自己读一遍，把关键字段解出来。

用法
    python tools/pg_version.py -p COM5
    python tools/pg_version.py -p COM5 --id 1

输出
    设备固件版本 V{x}.{y}、机型、配置包类型(B/C)、芯片(DW1000/DW3000)、
    以及软件(V6.6)能否直接连上。

REQUIRE: pyserial + ESP-IDF 的 python 虚拟环境（和 record_serial.py 一样）。
"""
import argparse
import sys

try:
    import serial
except ImportError:
    sys.stderr.write(
        "缺少 pyserial。请用 ESP-IDF 的 Python 虚拟环境运行，例如：\n"
        "  D:\\Espressif\\python_env\\idf5.1_py3.11_env\\Scripts\\python.exe pg_version.py -p COM5\n")
    sys.exit(2)

if hasattr(sys.stdout, "reconfigure"):
    try:
        sys.stdout.reconfigure(errors="replace")
    except Exception:
        pass

APP_VERSION = 66            # 6.6 版软件内置的期望值
READ_REGS = 115             # RegNum_ReadConfig

MODULE_CATALOGUE = ["PG1.7", "PG2.5", "PG3.6", "PG_Plus", "PG_RB",
                    "PG2.3", "PG3.9", "PG4.6", "PG4.9"]
STRUCTURE = {0: "B配置固件", 1: "C配置固件"}
CHIP = {0: "DW1000", 1: "DW1000", 2: "DW1000", 3: "DW3000"}


def crc16(data):
    crc = 0xFFFF
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return crc


def main():
    ap = argparse.ArgumentParser(description="读取 D-DWM-PG 基站固件版本")
    ap.add_argument("-p", "--port", default="COM5", help="串口，如 COM5")
    ap.add_argument("-b", "--baud", type=int, default=115200)
    ap.add_argument("--id", type=int, default=1, help="Modbus 从站地址，默认 1")
    args = ap.parse_args()

    body = bytes([args.id, 0x03, 0x00, 0x00, (READ_REGS >> 8) & 0xFF, READ_REGS & 0xFF])
    c = crc16(body)

    try:
        ser = serial.Serial(args.port, args.baud, timeout=0.5)
    except Exception as e:
        sys.stderr.write(f"打开串口失败: {e}\n")
        return 1

    ser.reset_input_buffer()
    ser.write(body + bytes([c & 0xFF, c >> 8]))
    import time
    time.sleep(0.6)
    r = ser.read(600)
    ser.close()

    expect = 3 + READ_REGS * 2 + 2
    if len(r) != expect:
        print(f"应答长度 {len(r)}，期望 {expect} —— 设备没按配置协议回复。")
        if r:
            print("原始数据:", r[:64].hex(" ").upper())
        return 1

    crc = crc16(r[:-2])
    if r[-2] != (crc & 0xFF) or r[-1] != (crc >> 8):
        print("CRC 校验失败，收到的可能是别的设备的串流数据。")
        return 1

    ver, mach = r[225], r[226]
    machine_idx = mach & 0x0F
    structure = (mach >> 4) & 0x03

    print(f"串口            : {args.port} @ {args.baud} 8N1, Modbus ID={args.id}")
    print(f"应答            : {len(r)} 字节，CRC 正确")
    print(f"设备固件版本    : V{ver // 10}.{ver % 10}   (原始字节 0x{ver:02X} = {ver})")
    print(f"机型            : {MODULE_CATALOGUE[machine_idx] if machine_idx < len(MODULE_CATALOGUE) else f'未知({machine_idx})'}")
    print(f"配置包          : {STRUCTURE.get(structure, f'未知({structure})')}")
    print(f"芯片            : {CHIP.get(mach >> 6, '未知')}")
    print()
    if ver == APP_VERSION:
        print(f"结论            : 与 V{APP_VERSION // 10}.{APP_VERSION % 10} 配置软件匹配，可以连接。")
    else:
        print(f"结论            : 版本不匹配 —— V{APP_VERSION // 10}.{APP_VERSION % 10} 配置软件会拒绝连接，")
        print(f"                  需要 V{ver // 10}.{ver % 10} 版的配置软件，或把设备固件刷成 V{APP_VERSION // 10}.{APP_VERSION % 10}。")
    return 0


if __name__ == "__main__":
    sys.exit(main())
