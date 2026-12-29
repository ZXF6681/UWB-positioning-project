#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
extract_tx.py —— 从串口录制日志里只保留 TX 数据行

背景
    ESP32 用 idf.py monitor 录下来的日志里混着这些东西：
        启动信息（boot / esp_image / NimBLE / UWB 的 CFG、INFO 行）
        每 20ms 一条 TX,<数据>
        （可选）每帧一条 RX,<数据>
        W (..) UWB: ER,<异常>            ← 串口中的乱码/emoji 也会混进来
    论文/画图只需要 TX 那部分。本脚本把 TX 行原样抽出来，并可选转成
    纯数值 CSV / MATLAB .mat，方便 Excel、Python、MATLAB 直接画轨迹。

用法
    # 单个文件：输出 <文件名>.tx.txt（与输入同目录）
    python tools/extract_tx.py logs/ZXF_jingtai12.txt

    # 多个文件 / 整个目录（递归）
    python tools/extract_tx.py ../可用数据库

    # 指定输出目录 + 同时生成数值 CSV
    python tools/extract_tx.py ../可用数据库 -o ../可用数据库/仅TX --csv

    # 不做任何截断，完整保留原始 TX 行（含 ESP-IDF 前缀）
    python tools/extract_tx.py logs/x.txt --keep-prefix

输出
    *.tx.txt   逐行原样 TX 记录（去掉 ESP-IDF 前缀与行尾注释后的 CSV）
               TX,<ms>,<inside>,<alarm>,<x>,<y>,<pkt7hex>,<sent_ok>
    *.tx.csv   （--csv）表头数据，列：t_ms, t_s, inside, alarm, x, y, pkt, sent_ok

    pkt7hex 是真正发给手机的 7 字节：
        [0..1] X 大端有符号 16 位（cm）  [2..3] Y 大端有符号 16 位（cm）
        [4] 是否在电子围栏内  [5] 是否报警  [6] 保留 0x00
    其中 [0..3] 与 x/y 列重复，[4..5] 与 inside/alarm 列重复，保留原串便于核对。

注意
    ESP-IDF monitor 的串口接收顺序并不等于原始数据顺序，日志本身可能缺行；
    本脚本只做过滤，不补数、不排序，保证输出与录制内容一一对应。
"""
from __future__ import annotations

import argparse
import os
import re
import sys
from collections import Counter

# ------------------------------------------------------------------ 解析规则
#
# 行首只会是 `I (12345) UWB: ` 或 `W (123) UWB: `（也可能被转存工具加了别的）。
# 先去掉行首日志前缀，再在行内找 TX,<ms>,... 形式的记录。
_ANSI_RE = re.compile(r"\x1b\[[0-9;]*[A-Za-z]")
_PREFIX_RE = re.compile(r"^[IWEDV]\s*\([^)]*\)\s*[^:]*:\s?")
# 新格式（时间戳来自主机下发的 SETTIME，未对时时是 --:--:--.---）
_TX_RE_NEW = re.compile(
    r"\bTX,(?P<clock>\d{2}:\d{2}:\d{2}\.\d{3}|--:--:--\.---),(?P<inside>\d+),"
    r"(?P<alarm>\d+),(?P<x>-?\d+),(?P<y>-?\d+),(?P<pkt>[0-9A-Fa-f]{14}),"
    r"(?P<ok>\d+)(?P<dist>(?:,[A-P]=\d+)*)"
)
# 旧格式（开机毫秒）
_TX_RE_OLD = re.compile(
    r"\bTX,(?P<ms>\d+),(?P<inside>\d+),(?P<alarm>\d+),"
    r"(?P<x>-?\d+),(?P<y>-?\d+),(?P<pkt>[0-9A-Fa-f]{14}),(?P<ok>\d+)"
)

# 这些"看起来是 TX 行"但其实不是：旧版中文日志格式（TX 不在行首）
# 例如 `X=75 Y=196 围栏内=0 ...`，上面正则要求 14 位 hex 包，天然不会匹配。

TX_HEADER = ["t_ms", "t_s", "inside", "alarm", "x", "y", "pkt", "sent_ok"]


def _decode_line(raw: bytes) -> str:
    """日志来自串口，可能是 UTF-8，也可能夹杂 GBK/坏字节，尽量别崩。"""
    try:
        return raw.decode("utf-8")
    except UnicodeDecodeError:
        pass
    try:
        return raw.decode("gbk")
    except UnicodeDecodeError:
        return raw.decode("utf-8", errors="replace")


def iter_lines(path: str):
    """逐行读出文本，统一去掉 \\r \\n。"""
    with open(path, "rb") as f:
        for raw in f:
            yield _decode_line(raw).rstrip("\r\n")


def strip_prefix(line: str) -> str:
    """去掉 ESP-IDF / 转存工具加的日志前缀，只留 CSV 本体。"""
    s = _ANSI_RE.sub("", line)
    # 前缀里可能嵌着把 `UWB: TX,` 拆开的乱码，只取最后一段 UWB:
    m = _PREFIX_RE.match(s)
    if m:
        s = s[m.end():]
    # 少数情况下行中还会残留 `xxx: TX,` 之类前缀，从第一个 TX, 处截断
    idx = s.find("TX,")
    if idx > 0 and not s[:idx].strip().startswith(("TX",)):
        s = s[idx:]
    return s.strip()


def parse_tx(line: str):
    """解析一条 TX 记录；不是 TX 行则返回 None。

    优先匹配新格式（带 HH:MM:SS.mmm 时间戳与 A~F 测距），
    不匹配再退回旧格式（开机毫秒），保证老日志仍可处理。
    """
    m = _TX_RE_NEW.search(line)
    if m:
        d = m.groupdict()
        d["fmt"] = "new"
        return d
    m = _TX_RE_OLD.search(line)
    if m:
        d = m.groupdict()
        d["clock"] = ""
        d["dist"] = ""
        d["fmt"] = "old"
        return d
    return None


def extract_file(src: str, out_dir: str | None, keep_prefix: bool,
                 want_csv: bool) -> dict:
    base = os.path.basename(src)
    stem = os.path.splitext(base)[0]
    out_dir = out_dir or os.path.dirname(os.path.abspath(src))
    os.makedirs(out_dir, exist_ok=True)

    txt_path = os.path.join(out_dir, stem + ".tx.txt")
    csv_path = os.path.join(out_dir, stem + ".tx.csv")

    stats = Counter()
    rows = []
    with open(txt_path, "w", encoding="utf-8", newline="\n") as fout:
        for line in iter_lines(src):
            if not line.strip():
                continue
            stats["总行数"] += 1
            rec = parse_tx(line)
            if rec is None:
                # 统计一下都丢掉了什么，方便用户确认没有误伤
                label = strip_prefix(line)[:8]
                stats["已忽略:" + (label or "<空>")] += 1
                continue
            stats["TX行"] += 1
            if keep_prefix:
                fout.write(line.rstrip() + "\n")
            elif rec["fmt"] == "new":
                fout.write(
                    "TX,{clock},{inside},{alarm},{x},{y},{pkt},{ok}{dist}\n".format(
                        clock=rec["clock"], inside=rec["inside"], alarm=rec["alarm"],
                        x=rec["x"], y=rec["y"], pkt=rec["pkt"].upper(),
                        ok=rec["ok"], dist=rec["dist"]))
            else:
                fout.write(
                    "TX,{ms},{inside},{alarm},{x},{y},{pkt},{ok}\n".format(
                        ms=rec["ms"], inside=rec["inside"], alarm=rec["alarm"],
                        x=rec["x"], y=rec["y"], pkt=rec["pkt"].upper(),
                        ok=rec["ok"]))
            if want_csv:
                if rec["fmt"] == "new":
                    clock = rec["clock"]
                    # 时间列直接用 HH:MM:SS.mmm；t_s 留空（跨天情况交给分析脚本）
                    t_ms = clock if not clock.startswith("-") else ""
                    rows.append([clock, t_ms, int(rec["inside"]),
                                 int(rec["alarm"]), int(rec["x"]), int(rec["y"]),
                                 rec["pkt"].upper(), int(rec["ok"])])
                else:
                    ms = int(rec["ms"])
                    rows.append([f"{ms}ms", f"{ms / 1000:.3f}", int(rec["inside"]),
                                 int(rec["alarm"]), int(rec["x"]), int(rec["y"]),
                                 rec["pkt"].upper(), int(rec["ok"])])

    if want_csv:
        with open(csv_path, "w", encoding="utf-8-sig", newline="") as fcsv:
            fcsv.write(",".join(TX_HEADER) + "\n")
            for r in rows:
                fcsv.write(",".join(str(c) for c in r) + "\n")

    return {"src": src, "txt": txt_path, "csv": csv_path if want_csv else None,
            "stats": stats, "n": len(rows) if want_csv else stats["TX行"]}


def collect_inputs(paths) -> list[str]:
    files = []
    for p in paths:
        if os.path.isdir(p):
            for root, _dirs, names in os.walk(p):
                for name in sorted(names):
                    if name.lower().endswith(".txt"):
                        files.append(os.path.join(root, name))
        else:
            files.append(p)
    # 避免把上次生成的 *.tx.txt 又喂回来
    return [f for f in files if not f.lower().endswith((".tx.txt", ".tx.csv"))]


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(
        description="从串口日志中只保留 TX 数据行",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="示例：python tools/extract_tx.py ../可用数据库 --csv")
    ap.add_argument("inputs", nargs="+", help="日志文件或目录（目录会递归找 *.txt）")
    ap.add_argument("-o", "--out-dir", help="输出目录，默认与源文件同目录")
    ap.add_argument("--csv", action="store_true", help="同时输出纯数值 CSV")
    ap.add_argument("--keep-prefix", action="store_true",
                    help="保留 ESP-IDF 日志前缀（默认去掉）")
    args = ap.parse_args(argv)

    files = collect_inputs(args.inputs)
    if not files:
        print("没有找到输入日志", file=sys.stderr)
        return 1

    total = 0
    for src in files:
        r = extract_file(src, args.out_dir, args.keep_prefix, args.csv)
        total += r["stats"]["TX行"]
        print(f"{os.path.basename(src):<28} 总行 {r['stats']['总行数']:>6}  "
              f"TX {r['stats']['TX行']:>6}  -> {os.path.basename(r['txt'])}"
              + (f" + {os.path.basename(r['csv'])}" if r["csv"] else ""))
        ignored = [(k, v) for k, v in r["stats"].items() if k.startswith("已忽略:")]
        if ignored:
            ignored.sort(key=lambda kv: -kv[1])
            top = ", ".join(f"{k[4:] or '<空>'}({v})" for k, v in ignored[:4])
            print(f"{'':<28} 忽略行首: {top}")

    print(f"\n共 {len(files)} 个文件，保留 TX {total} 行。")
    return 0


if __name__ == "__main__":
    sys.exit(main())
