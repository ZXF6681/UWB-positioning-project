#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
UWB 日志分析器 —— 把记录下来的串口日志解析成统计信息 + 规整的 CSV。

支持的输入：
  1) 新版结构化日志（固件 APP_LOG_CSV=1）：
       I (12345) UWB: RX,<ms>,<type>,<fix>,<x>,<y>,<z>,<cal>,<proto>,<loc>,<tagid>,<d0..d15>
       I (12345) UWB: TX,<ms>,<inside>,<alarm>,<x>,<y>,<pkt14hex>,<ok>
       W (12345) UWB: ER,<ms>,<reason>
  2) 旧版纯十六进制抓包（如 1.txt，串口助手直接存的原始帧流）

用法:
    python analyze_log.py 1.txt
    python analyze_log.py log_20261027_123456.txt

输出:
    <输入名>_rx.csv      每帧一行的规整 CSV
    <输入名>_tx.csv      每次发送一行
    <输入名>_report.txt  统计报告（同时打印到终端）

只依赖 Python 标准库。
"""
import csv
import os
import re
import sys
from collections import Counter
from statistics import mean, pstdev

# Windows 控制台默认 GBK(cp936)，报告里有 '⚠' 这类 GBK 编不出来的字符，
# 直接 print 会抛 UnicodeEncodeError 把分析打断。改成 errors="replace"。
if hasattr(sys.stdout, "reconfigure"):
    try:
        sys.stdout.reconfigure(errors="replace")
    except Exception:
        pass

# ---------------------------------------------------------------- 基础协议

ANCHOR_LIST_COUNT = 16

DIST_COLS = [f"d{i}" for i in range(ANCHOR_LIST_COUNT)]

RX_HEADER = (["t_ms", "type", "fix", "x", "y", "z", "cal_flag", "proto",
              "loc_flag", "tag_id"] + DIST_COLS)
TX_HEADER = ["t_ms", "inside", "alarm", "x", "y", "pkt", "sent_ok"]

# 电子围栏（与 app_config.h 保持一致，单位 cm，闭区间）
# 场地锚点 A(0,0) B(0,1080) C(600,1080) D(600,0)，围栏 (240,180)~(900,720)
FENCE_X1, FENCE_Y1, FENCE_X2, FENCE_Y2 = 240, 180, 900, 720
# 报警方向：1 = 离开围栏报警；0 = 进入围栏报警
ALARM_WHEN_OUTSIDE = 1


def fence_inside(x, y):
    """是否在电子围栏内（闭区间）。1=在内, 0=在外。"""
    return 1 if (FENCE_X1 <= x <= FENCE_X2 and FENCE_Y1 <= y <= FENCE_Y2) else 0


def fence_alarm(x, y):
    inside = fence_inside(x, y)
    return (0 if inside else 1) if ALARM_WHEN_OUTSIDE else (1 if inside else 0)


# 兼容旧名（旧日志里 pkt[4] 曾是"区域号 0~3"）
def zone_of(x, y):
    return fence_inside(x, y)


def crc16(data):
    crc = 0xFFFF
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return crc & 0xFFFF


def s16(u):
    return u - 65536 if u > 32767 else u


def be16(p, k):
    return (p[k] << 8) | p[k + 1]


# ---------------------------------------------------------------- 解析器

RX_RE = re.compile(r"\bRX,(\d+),([AT]),([01]),(-?\d+),(-?\d+),(-?\d+),"
                   r"(0x[0-9A-Fa-f]+),(0x[0-9A-Fa-f]+),(\d+),(\d+)"
                   r"((?:,\d+){16})")
ER_RE = re.compile(r"\bER,(\d+),(\w+)")

# TX 行有两种历史格式：
#   旧： TX,<开机毫秒>,<inside>,<alarm>,<x>,<y>,<pkt14hex>,<ok>
#   新： TX,<北京时间 HH:MM:SS.mmm>,<inside>,<alarm>,<x>,<y>,<pkt14hex>,<ok>,A=..,B=..
#        （时间来自主机下发的 SETTIME，未对时时是 --:--:--.---）
TX_RE_OLD = re.compile(r"\bTX,(\d+),(\d+),(\d+),(-?\d+),(-?\d+),([0-9A-Fa-f]{14}),([01])")
TX_RE_NEW = re.compile(r"\bTX,(\d{2}:\d{2}:\d{2}\.\d{3}|--:--:--\.---),(\d+),(\d+),"
                       r"(-?\d+),(-?\d+),([0-9A-Fa-f]{14}),([01])")
# 新格式末尾的 A=..,B=.. 测距字段
DIST_FIELD_RE = re.compile(r",([A-P])=(\d+)")


def hms_to_ms(s):
    """'HH:MM:SS.mmm' -> 当天毫秒数；'-' 开头的占位符返回 None。"""
    if not s or s.startswith("-"):
        return None
    try:
        hh, mm, rest = s.split(":")
        ss, ms = rest.split(".")
        return ((int(hh) * 60 + int(mm)) * 60 + int(ss)) * 1000 + int(ms)
    except ValueError:
        return None


def parse_structured(text):
    """解析新版结构化日志（同时兼容旧的纯毫秒 TX 行）。"""
    rx, tx, er = [], [], []

    for line in text.splitlines():
        m = RX_RE.search(line)
        if m:
            dists = [int(v) for v in m.group(11).split(",")[1:]]
            rec = {
                "t_ms": int(m.group(1)),
                "type": m.group(2),
                "fix": int(m.group(3)),
                "x": int(m.group(4)),
                "y": int(m.group(5)),
                "z": int(m.group(6)),
                "cal_flag": int(m.group(7), 16),
                "proto": int(m.group(8), 16),
                "loc_flag": int(m.group(9)),
                "tag_id": int(m.group(10)),
            }
            for i, v in enumerate(dists):
                rec[f"d{i}"] = v
            rx.append(rec)
            continue

        m = TX_RE_NEW.search(line)
        if m:
            stamp, ins, alm, x, y, pkt, ok = m.groups()
            rec = {
                "t_ms": hms_to_ms(stamp),
                "clock": stamp,
                "inside": int(ins),
                "alarm": int(alm),
                "x": int(x),
                "y": int(y),
                "pkt": pkt.upper(),
                "sent_ok": int(ok),
            }
            for name, val in DIST_FIELD_RE.findall(line):
                rec[f"D{name}"] = int(val)
            tx.append(rec)
            continue

        m = TX_RE_OLD.search(line)
        if m:
            tx.append({
                "t_ms": int(m.group(1)),
                "clock": "",
                "inside": int(m.group(2)),
                "alarm": int(m.group(3)),
                "x": int(m.group(4)),
                "y": int(m.group(5)),
                "pkt": m.group(6).upper(),
                "sent_ok": int(m.group(7)),
            })
            continue

        m = ER_RE.search(line)
        if m:
            er.append({"t_ms": int(m.group(1)), "reason": m.group(2)})

    return rx, tx, er


def parse_raw_hex(text):
    """解析纯十六进制帧流（旧版抓包，如 1.txt）。没有时间戳。"""
    data = bytes(int(t, 16) for t in re.findall(r"\b[0-9A-Fa-f]{2}\b", text))
    rx, errs = [], []
    i = 0
    seq = 0
    while i + 3 < len(data):
        if data[i] == 0x01 and data[i + 1] == 0x03:
            n = data[i + 2]
            total = n + 5
            if 0 < n <= 250 and i + total <= len(data):
                fr = data[i:i + total]
                c = crc16(fr[:-2])
                if fr[-2] == (c & 0xFF) and fr[-1] == (c >> 8):
                    reg = fr[3:]
                    reg_len = len(fr) - 5
                    rec = None
                    if reg[0] == 0xCA and reg[1] == 0xDA:
                        rec = _raw_anchor(reg, reg_len)
                        rec["type"] = "A"
                    elif reg[0] == 0xAC and reg[1] == 0xDA:
                        rec = _raw_tag(reg, reg_len)
                        rec["type"] = "T"
                    if rec:
                        rec["t_ms"] = seq * 0        # 无时间戳
                        rec["_seq"] = seq
                        seq += 1
                        rx.append(rec)
                    i += total
                    continue
                else:
                    errs.append(("CRC", i))
        i += 1
    return rx, [], errs


def _raw_anchor(reg, reg_len):
    rec = {"cal_flag": 0, "proto": 0, "loc_flag": 0, "tag_id": 0,
           "x": 0, "y": 0, "z": 0, "fix": 0}
    for i in range(ANCHOR_LIST_COUNT):
        rec[f"d{i}"] = 0
    if reg_len < 10:
        return None
    rec["proto"] = be16(reg, 2)
    rec["tag_id"] = be16(reg, 4)
    rec["cal_flag"] = (reg[6] << 24) | (reg[7] << 16) | (reg[8] << 8) | reg[9]
    idx = 10
    if rec["proto"] & 0x01:
        if idx + 6 > reg_len:
            return None
        if rec["cal_flag"] & (1 << 16):
            rec["fix"] = 1
            rec["x"] = s16(be16(reg, idx))
            rec["y"] = s16(be16(reg, idx + 2))
            rec["z"] = s16(be16(reg, idx + 4))
        idx += 6
    if rec["proto"] & 0x02:
        if idx + ANCHOR_LIST_COUNT * 2 > reg_len:
            return None
        for i in range(ANCHOR_LIST_COUNT):
            rec[f"d{i}"] = be16(reg, idx + i * 2)
    return rec


def _raw_tag(reg, reg_len):
    rec = {"cal_flag": 0, "proto": 0, "loc_flag": 0, "tag_id": 0,
           "x": 0, "y": 0, "z": 0, "fix": 0}
    for i in range(ANCHOR_LIST_COUNT):
        rec[f"d{i}"] = 0
    if reg_len < 6:
        return None
    rec["proto"] = be16(reg, 2)
    rec["cal_flag"] = be16(reg, 4)
    idx = 6
    if rec["proto"] & 0x01:
        if idx + ANCHOR_LIST_COUNT * 2 > reg_len:
            return None
        for i in range(ANCHOR_LIST_COUNT):
            rec[f"d{i}"] = be16(reg, idx + i * 2)
        idx += ANCHOR_LIST_COUNT * 2
    if idx + 2 > reg_len:
        return None
    rec["loc_flag"] = be16(reg, idx)
    idx += 2
    if rec["proto"] & 0x02:
        if idx + 6 > reg_len:
            return None
        if rec["loc_flag"] != 0:
            rec["fix"] = 1
            rec["x"] = s16(be16(reg, idx))
            rec["y"] = s16(be16(reg, idx + 2))
            rec["z"] = s16(be16(reg, idx + 4))
    return rec


# ---------------------------------------------------------------- 报告

def _report_tx(out, rx, tx, er):
    """发送（BLE 7 字节包）与异常事件统计。

    单独抽出来是因为：只插了板子、没挂 UWB 模块时，日志里只有 TX 没有 RX，
    RX 相关统计全无意义，但 TX/ER 仍然值得看 —— 不该被"无 RX"直接短路掉。
    """
    w = out.append
    if tx:
        w("")
        w("--- 发送（BLE 7 字节包）---")
        ok = sum(1 for t in tx if t["sent_ok"])
        w(f"  发送记录 {len(tx)} 条，成功 {ok} 条，未发出 {len(tx) - ok} 条")
        tz = Counter(t.get("inside", 0) for t in tx)
        w("  围栏内/外: " + ", ".join(
            ("围栏内" if k == 1 else "围栏外") + f":{v}" for k, v in sorted(tz.items())))
        ta = Counter(t.get("alarm", 0) for t in tx)
        w(f"  报警次数: {ta.get(1, 0)} / {len(tx)}")
        if len(tx) > 1:
            tts = [t["t_ms"] for t in tx]
            dur = (max(tts) - min(tts)) / 1000.0
            if dur > 0:
                w(f"  发送周期: {dur / (len(tts) - 1) * 1000:.0f} ms")
        if rx and len(tx) > 0:
            w(f"  每发一包平均收到 {len(rx) / len(tx):.1f} 帧")

    if er:
        w("")
        w("--- 异常事件 ---")
        for reason, c in Counter(e["reason"] for e in er).most_common():
            w(f"  {reason}: {c} 次")


def build_report(rx, tx, er, raw_errs, fmt):
    out = []
    w = out.append

    w("=" * 66)
    w("UWB 日志分析报告")
    w("=" * 66)
    w(f"输入格式            : {fmt}")
    w(f"RX 帧数             : {len(rx)}")
    w(f"TX 记录数           : {len(tx)}")
    w(f"ER 异常数           : {len(er)}")
    if raw_errs:
        w(f"原始流 CRC 失败     : {len(raw_errs)}")
    w("")

    if not rx:
        w("没有解析到任何 RX 帧。请检查：")
        w("  - 抓包文件是否包含 RX,/TX, 记录或完整的 Modbus 帧")
        w("  - 串口波特率是否为 115200")
        w("  - 或者 UWB 模块是否真的在发数据（只插板子不接模块时 TX 仍然会有）")
        _report_tx(out, rx, tx, er)
        return "\n".join(out)

    # 帧类型
    types = Counter(r["type"] for r in rx)
    w("帧类型分布          : " + ", ".join(f"{k}={v}" for k, v in types.items()))

    # 解算成功率
    fixed = sum(1 for r in rx if r["fix"])
    w(f"定位解算成功        : {fixed}/{len(rx)}  ({fixed * 100.0 / len(rx):.1f}%)")

    # 时间与帧率
    ts = [r["t_ms"] for r in rx if r.get("t_ms")]
    if len(ts) > 1 and max(ts) > 0:
        dur = (max(ts) - min(ts)) / 1000.0
        w(f"时间跨度            : {dur:.2f} s")
        if dur > 0:
            w(f"平均帧率            : {len(rx) / dur:.2f} 帧/秒 = {len(rx) / dur:.1f} Hz")
        gaps = [(ts[i + 1] - ts[i]) for i in range(len(ts) - 1)]
        gaps = [g for g in gaps if g >= 0]
        if gaps:
            w(f"帧间隔(ms)          : min={min(gaps)} 平均={mean(gaps):.1f} "
              f"max={max(gaps)} 抖动σ={pstdev(gaps):.1f}")
            big = [g for g in gaps if g > mean(gaps) * 3]
            if big:
                w(f"  疑似丢帧次数      : {len(big)}  (间隔 > 3×平均)")
    else:
        w("时间戳              : 无（旧版原始抓包，无法统计帧率/抖动）")

    # 坐标
    w("")
    w("--- 坐标（单位 cm，括号内为米）---")
    for axis in ("x", "y", "z"):
        vals = [r[axis] for r in rx if r["fix"]]
        if not vals:
            w(f"  {axis.upper()}: 无有效值")
            continue
        w(f"  {axis.upper()}: min={min(vals):6d} ({min(vals)/100:8.2f})  "
          f"max={max(vals):6d} ({max(vals)/100:8.2f})  "
          f"均值={mean(vals):7.1f} ({mean(vals)/100:7.2f})  σ={pstdev(vals):5.2f}")

    # 电子围栏分布
    fz = Counter(fence_inside(r["x"], r["y"]) for r in rx if r["fix"])
    w("")
    w(f"--- 电子围栏判定（x∈[{FENCE_X1},{FENCE_X2}] y∈[{FENCE_Y1},{FENCE_Y2}] cm，闭区间）---")
    tot_f = sum(fz.values()) or 1
    w(f"  围栏内: {fz.get(1,0):5d} 帧 ({fz.get(1,0)*100.0/tot_f:5.1f}%)")
    w(f"  围栏外: {fz.get(0,0):5d} 帧 ({fz.get(0,0)*100.0/tot_f:5.1f}%)")
    if fz.get(1,0) == 0:
        w("  ⚠ 全部在围栏外 —— 确认围栏坐标是否与本次实验布置一致")

    # Cal_Flag
    cals = Counter(r["cal_flag"] for r in rx)
    w("")
    w("--- Cal_Flag 分布（bit i = 第 i 个基站测距成功）---")
    for v, c in sorted(cals.items(), key=lambda kv: -kv[1])[:8]:
        bits = "".join("ABCDEFGHIJKLMNOP"[i] for i in range(16) if (v >> i) & 1)
        w(f"  0x{v:08X}  {c:5d} 帧  活跃基站: {bits or '(无)'}")

    # 各基站距离
    w("")
    w("--- 各基站测距统计（cm）---")
    w(f"  {'基站':<6}{'有效帧数':>8}{'均值':>9}{'最小':>8}{'最大':>8}")
    for i in range(ANCHOR_LIST_COUNT):
        vals = [r[f"d{i}"] for r in rx if r.get(f"d{i}", 0) > 0]
        if vals:
            name = "ABCDEFGHIJKLMNOP"[i]
            w(f"  {name:<6}{len(vals):>8}{mean(vals):>9.1f}{min(vals):>8}{max(vals):>8}")

    _report_tx(out, rx, tx, er)

    return "\n".join(out)


def write_csv(path, header, rows):
    with open(path, "w", encoding="utf-8-sig", newline="") as f:
        wr = csv.DictWriter(f, fieldnames=header, extrasaction="ignore")
        wr.writeheader()
        for r in rows:
            wr.writerow(r)


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)

    src = sys.argv[1]
    if not os.path.exists(src):
        sys.stderr.write(f"文件不存在: {src}\n")
        sys.exit(2)

    text = open(src, encoding="utf-8", errors="replace").read()

    rx, tx, er = parse_structured(text)
    if rx or tx or er:
        fmt = "结构化日志 (RX/TX/ER)"
        raw_errs = []
    else:
        rx, tx, raw_errs = parse_raw_hex(text)
        er = []
        fmt = "原始十六进制帧流"

    report = build_report(rx, tx, er, raw_errs, fmt)
    print(report)

    base = os.path.splitext(src)[0]
    if rx:
        write_csv(base + "_rx.csv", RX_HEADER, rx)
    if tx:
        write_csv(base + "_tx.csv", TX_HEADER, tx)
    rp = base + "_report.txt"
    with open(rp, "w", encoding="utf-8") as f:
        f.write(report + "\n")

    print()
    print("已生成:")
    if rx:
        print(f"  {base}_rx.csv      ({len(rx)} 行)")
    if tx:
        print(f"  {base}_tx.csv      ({len(tx)} 行)")
    print(f"  {rp}")


if __name__ == "__main__":
    main()
