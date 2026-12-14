# -*- coding: utf-8 -*-
"""
链路测试工具
================================================

用途：HC-12 到货后、719 板发送代码还没写之前，先验证无线链路能不能通。

四个模式
--------
1) list                     列出本机所有串口
2) send   COM口 波特率       扮演"飞机端"，按完整任务流程发帧
3) recv   COM口 波特率       扮演"地面站"，把收到的字节按十六进制打印
4) loop   COM口 波特率       自发自收（需把 CH340G 的 TXD 与 RXD 短接）

典型用法
--------
# 第一步：看有哪些串口
python 测试工具.py list

# 第二步：电脑端 HC-12 插在 COM5，用它收数据看有没有字节进来
python 测试工具.py recv COM5 9600

# 第三步：另一台电脑（或拔掉后重插舱）用 send 发，验证整条链路
python 测试工具.py send COM7 9600

# 想要"一个模块自己验证收发"：把 TXD 和 RXD 用杜邦线短接，跑 loop
python 测试工具.py loop COM5 9600
"""

import sys
import time
import os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from protocol import (
    pack_frame, FrameParser, PHASE_NAMES, TARGET_NAMES,
    EVT_TARGET_1, EVT_TARGET_2, EVT_DROP_DONE, EVT_LAND_DONE,
)

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    print("缺少 pyserial，请先运行：pip install pyserial")
    sys.exit(1)


def cmd_list():
    ports = list(list_ports.comports())
    if not ports:
        print("未发现任何串口。检查 USB 是否插好、驱动是否安装。")
        return
    print("{:<12} {:<40} {}".format("端口", "描述", "硬件ID"))
    print("-" * 90)
    for p in ports:
        print("{:<12} {:<40} {}".format(p.device, p.description or "", p.hwid or ""))


def _open(port, baud):
    try:
        ser = serial.Serial(port, int(baud), timeout=0.2)
        print("已打开 {} @ {}".format(port, baud))
        return ser
    except Exception as e:
        print("打开失败：{}".format(e))
        sys.exit(1)


def cmd_recv(port, baud):
    """收数据，十六进制 + 解析结果一起打印"""
    ser = _open(port, baud)
    parser = FrameParser()
    total_bytes = 0
    total_frames = 0
    t0 = time.time()

    print("监听中… Ctrl+C 结束")
    print("-" * 90)
    try:
        while True:
            data = ser.read(256)
            if not data:
                continue
            total_bytes += len(data)
            hexs = data.hex(" ").upper()
            print("[{}] +{} 字节: {}".format(
                time.strftime("%H:%M:%S"), len(data), hexs))

            for f in parser.feed(data):
                total_frames += 1
                print("    └─ 有效帧 #{}: 高度 {:.2f} m | 电压 {:.2f} V | 目标 {} | "
                      "阶段 {} | 事件 0x{:02X} | seq {}".format(
                          total_frames,
                          f["height_cm"] / 100.0,
                          f["volt_mv"] / 1000.0,
                          TARGET_NAMES.get(f["target"], "?"),
                          PHASE_NAMES.get(f["phase"], "?"),
                          f["events"], f["seq"]))
    except KeyboardInterrupt:
        dt = time.time() - t0
        print("-" * 90)
        print("统计：{} 字节 / {} 帧 / {:.1f} 秒 → {:.1f} B/s".format(
            total_bytes, total_frames, dt, total_bytes / max(dt, 0.001)))
    finally:
        ser.close()


def cmd_send(port, baud):
    """扮演飞机端：按 20 秒一轮的完整任务流程发帧，10 Hz"""
    ser = _open(port, baud)
    print("开始发送（10 Hz，20 秒一轮），Ctrl+C 结束")
    print("-" * 90)

    seq = 0
    t0 = time.time()
    sent = 0
    try:
        while True:
            t = (time.time() - t0) % 20.0

            if t < 2:
                phase, h, tgt, ev = 1, int(t / 2 * 100), 0, 0
            elif t < 4:
                phase, h, tgt, ev = 2, 100, 0, 0
            elif t < 7:
                phase, h, tgt, ev = 3, 100, (2 if t >= 5.5 else 0), \
                                    (EVT_TARGET_1 if 5.5 <= t < 6.5 else 0)
            elif t < 9:
                phase, h, tgt, ev = 4, 100, 2, 0
            elif t < 10:
                phase, h, tgt, ev = 5, 100, 2, EVT_DROP_DONE
            elif t < 12:
                phase, h, tgt, ev = 6, 100, 2, 0
            elif t < 15:
                phase, h, tgt, ev = 7, 100, (4 if t >= 13.5 else 2), \
                                    (EVT_TARGET_2 if 13.5 <= t < 14.5 else 0)
            elif t < 17:
                phase, h, tgt, ev = 8, 100, 4, 0
            elif t < 19:
                phase, h, tgt, ev = 9, max(0, 100 - int((t - 17) / 2 * 100)), 4, 0
            else:
                phase, h, tgt, ev = 10, 0, 4, EVT_LAND_DONE

            v = int(16700 - t * 40)
            raw = pack_frame(height_cm=h, volt_mv=v, mode=1, target=tgt,
                             phase=phase, events=ev, link=1, seq=seq)
            ser.write(raw)
            seq = (seq + 1) & 0xFF
            sent += 1

            if sent % 10 == 0:
                print("已发 {} 帧 | 阶段 {} | 目标 {} | 高度 {}cm".format(
                    sent, phase, TARGET_NAMES.get(tgt, "?"), h))

            time.sleep(0.1)
    except KeyboardInterrupt:
        print("\n共发送 {} 帧".format(sent))
    finally:
        ser.close()


def cmd_loop(port, baud):
    """自发自收：需要把 TXD 与 RXD 短接"""
    ser = _open(port, baud)
    print("回环测试：把 CH340G/HC-12 的 TXD 和 RXD 短接后回车")
    input()

    ok = 0
    fail = 0
    for i in range(20):
        raw = pack_frame(height_cm=100 + i, volt_mv=16000, mode=1,
                         target=2, phase=4, events=0, link=1, seq=i)
        ser.reset_input_buffer()
        ser.write(raw)
        time.sleep(0.05)
        got = ser.read(len(raw))
        if got == raw:
            ok += 1
        else:
            fail += 1
            print("第 {} 次不一致：发 {} / 收 {}".format(
                i + 1, raw.hex(" "), got.hex(" ")))

    print("-" * 60)
    print("成功 {} / 失败 {}".format(ok, fail))
    if ok == 20:
        print("✔ 链路正常，可以接 HC-12 了")
    elif ok == 0:
        print("✘ 完全收不到：检查 TXD/RXD 是否短接、串口是否选对、波特率是否一致")
    else:
        print("⚠ 部分通过：检查线材接触、供电是否稳定（HC-12 发射瞬间要 100mA）")
    ser.close()


def main():
    args = sys.argv[1:]
    if not args or args[0] in ("-h", "--help"):
        print(__doc__)
        return

    mode = args[0].lower()
    if mode == "list":
        cmd_list()
        return

    if len(args) < 3:
        print("参数不足。用法：python 测试工具.py {} COM口 波特率".format(mode))
        return

    port, baud = args[1], args[2]
    if mode == "send":
        cmd_send(port, baud)
    elif mode == "recv":
        cmd_recv(port, baud)
    elif mode == "loop":
        cmd_loop(port, baud)
    else:
        print("未知模式：{}（可用：list / send / recv / loop）".format(mode))


if __name__ == "__main__":
    main()
