# -*- coding: utf-8 -*-
"""
通信协议定义 —— 无人机定点投放 · 地面站
================================================

本文件是 PC 端与 719 板（C 代码）之间唯一的数据契约。
719 板 Hardware/HC12.c 里的打包逻辑必须与本文件逐字段一致。

帧格式（16 字节定长）
--------------------
偏移   内容        说明
 0     0xAA        帧头 1
 1     0x55        帧头 2
 2     0x0C        载荷长度 = 12
 3~14              载荷 12 字节
15     校验和       字节 2~14 累加取低 8 位

载荷布局（12 字节）
-------------------
偏移   字段          类型        单位/取值
 0~1   height_cm    int16 大端   厘米（有符号，地面为 0）
 2~3   volt_mv      uint16 大端  毫伏
 4     mode         uint8        0=手动 1=自动
 5     target       uint8        0=无 1=A 2=B 3=C 4=D
 6     phase        uint8        0~11
 7     events       uint8        位标志
 8     link         uint8        1=与飞控正常 0=断开
 9     seq          uint8        0~255 循环
10     reserve      uint8        填 0
11     reserve      uint8        填 0

注意：多字节字段一律大端（高字节在前），C 侧打包时要手动移位，
      不能直接把结构体指针丢进串口，否则 PC 端解析错位。
"""

import struct

# ==================== 帧级常量 ====================

FRAME_HEAD_1 = 0xAA
FRAME_HEAD_2 = 0x55
PAYLOAD_LEN = 12
FRAME_LEN = 16                  # 2 帧头 + 1 长度 + 12 载荷 + 1 校验
FRAME_HEAD_LEN = 2

# ==================== 任务阶段 ====================

PHASE_IDLE = 0
PHASE_TAKEOFF = 1
PHASE_TO_PICKUP = 2
PHASE_HOVER_PICKUP_1 = 3
PHASE_TO_DROP = 4
PHASE_DROPPING = 5
PHASE_BACK_PICKUP = 6
PHASE_HOVER_PICKUP_2 = 7
PHASE_TO_LAND = 8
PHASE_LANDING = 9
PHASE_DONE = 10
PHASE_ERROR = 11

PHASE_NAMES = {
    0: "待机（未起飞）",
    1: "起飞爬升至 1 m",
    2: "飞往任务领取区",
    3: "领取区悬停 · 等待投放点",
    4: "飞往投放点",
    5: "正在投放",
    6: "返回任务领取区",
    7: "领取区悬停 · 等待着陆点",
    8: "飞往着陆点",
    9: "下降着陆中",
    10: "任务完成",
    11: "异常 / 失控保护",
}

PHASE_SHORT = {
    0: "待机",
    1: "起飞",
    2: "领领取区",
    3: "悬停①",
    4: "飞投放点",
    5: "投放",
    6: "返回",
    7: "悬停②",
    8: "飞着陆点",
    9: "降落",
    10: "完成",
    11: "异常",
}

# ==================== 目标点 ====================

TARGET_NONE = 0
TARGET_A = 1
TARGET_B = 2
TARGET_C = 3
TARGET_D = 4

TARGET_NAMES = {0: "无", 1: "A", 2: "B", 3: "C", 4: "D"}

# 赛题第 1 页场地坐标（单位 cm，原点为场地左下角）
# 格式：(x, y, 靶心半径)
SITE_POINTS = {
    0: (100, 200, 0),    # H 点
    1: (300, 300, 10),   # A
    2: (425, 300, 10),   # B
    3: (425, 100, 10),   # C
    4: (300, 100, 10),   # D
}

PICKUP_CENTER = (200, 200)   # 任务领取区中心
PICKUP_SIZE = 50             # 领取区方框边长（cm）

# 相对 H 点的场地坐标，与 Keil 固件的 field_targets 一致。
# 格式：(场地 X cm, 场地 Y cm)，飞控坐标转换由 719 板完成。
SITE_OFFSET_FROM_H = {
    1: (200, 100),
    2: (325, 100),
    3: (325, -100),
    4: (200, -100),
}
PICKUP_OFFSET_FROM_H = (100, 0)

# ==================== 事件位 ====================

EVT_DROP_DONE = 0x01        # bit0 投放完成
EVT_LAND_DONE = 0x02        # bit1 着陆完成
EVT_TARGET_1 = 0x04         # bit2 收到第 1 个目标（投放点）
EVT_TARGET_2 = 0x08         # bit3 收到第 2 个目标（着陆点）

EVT_LABELS = {
    EVT_DROP_DONE: "投放完成",
    EVT_LAND_DONE: "着陆完成",
    EVT_TARGET_1: "收到投放点任务",
    EVT_TARGET_2: "收到着陆点任务",
}

# ==================== 打包 ====================

def calc_checksum(data):
    """字节 2~14（长度字段到载荷末尾）累加，取低 8 位"""
    total = 0
    for b in data:
        total += b
    return total & 0xFF


def pack_frame(height_cm=0, volt_mv=0, mode=1, target=0,
               phase=0, events=0, link=1, seq=0):
    """
    生成 16 字节发送帧。PC 端测试用；
    719 板 C 代码要实现完全相同的逻辑。
    """
    payload = struct.pack(
        ">hHBBBBBBBB",
        int(height_cm),   # 0~1  int16 大端
        int(volt_mv),     # 2~3  uint16 大端
        int(mode) & 0xFF,      # 4
        int(target) & 0xFF,    # 5
        int(phase) & 0xFF,     # 6
        int(events) & 0xFF,    # 7
        int(link) & 0xFF,      # 8
        int(seq) & 0xFF,       # 9
        0,                     # 10 预留
        0,                     # 11 预留
    )
    body = bytes([PAYLOAD_LEN]) + payload
    chk = calc_checksum(body)
    return bytes([FRAME_HEAD_1, FRAME_HEAD_2]) + body + bytes([chk])


# ==================== 解包 ====================

class FrameParser:
    """
    字节流解析器。串口来的数据是"流"，一次读到的可能是半帧、一帧或多帧，
    所以要先攒进缓冲区，再按帧头定位、按长度截取、按校验确认。

    feed() 返回本次新解析出的所有帧（dict 列表）。
    """

    def __init__(self):
        self.buf = bytearray()
        self.stat_ok = 0          # 有效帧
        self.stat_bad_head = 0    # 帧头对的但校验错
        self.stat_garbage = 0     # 丢弃的无效字节

    def reset(self):
        self.buf = bytearray()
        self.stat_ok = 0
        self.stat_bad_head = 0
        self.stat_garbage = 0

    def feed(self, data):
        self.buf.extend(data)
        frames = []

        while True:
            # 缓冲区太短，等下一批
            if len(self.buf) < FRAME_LEN:
                break

            # 找帧头 0xAA 0x55
            head_idx = -1
            for i in range(len(self.buf) - 1):
                if self.buf[i] == FRAME_HEAD_1 and self.buf[i + 1] == FRAME_HEAD_2:
                    head_idx = i
                    break

            if head_idx < 0:
                # 没有帧头，丢掉除最后 1 字节外的全部（防止跨包帧头）
                drop = len(self.buf) - 1
                if drop > 0:
                    self.stat_garbage += drop
                    del self.buf[:drop]
                break

            # 帧头前的垃圾丢掉
            if head_idx > 0:
                self.stat_garbage += head_idx
                del self.buf[:head_idx]

            # 帧头对齐后，长度不够就等
            if len(self.buf) < FRAME_LEN:
                break

            # 长度字段必须对
            if self.buf[2] != PAYLOAD_LEN:
                self.stat_garbage += 1
                del self.buf[0]
                continue

            # 校验
            body = self.buf[2:FRAME_LEN - 1]
            if calc_checksum(body) != self.buf[FRAME_LEN - 1]:
                self.stat_bad_head += 1
                del self.buf[0]
                continue

            # 解析
            frame = self._unpack(self.buf[3:15])
            if frame is not None:
                frames.append(frame)
                self.stat_ok += 1
            del self.buf[:FRAME_LEN]

        # 缓冲区别无限增长
        if len(self.buf) > 4096:
            self.stat_garbage += len(self.buf) - 64
            del self.buf[:len(self.buf) - 64]

        return frames

    @staticmethod
    def _unpack(p):
        if len(p) != PAYLOAD_LEN:
            return None
        height_cm, volt_mv, mode, target, phase, events, link, seq, r1, r2 = \
            struct.unpack(">hHBBBBBBBB", bytes(p))
        return {
            "height_cm": height_cm,
            "volt_mv": volt_mv,
            "mode": mode,
            "target": target,
            "phase": phase,
            "events": events,
            "link": link,
            "seq": seq,
        }


# ==================== 自测 ====================

if __name__ == "__main__":
    print("协议自测")
    print("-" * 50)

    # 1) 打包 → 拆包
    raw = pack_frame(height_cm=102, volt_mv=15600, mode=1,
                     target=2, phase=4, events=0x05, link=1, seq=7)
    print("帧长:", len(raw), "字节")
    print("十六进制:", raw.hex(" ").upper())

    parser = FrameParser()
    got = parser.feed(raw)
    print("解析结果:", got)
    assert len(got) == 1
    assert got[0]["height_cm"] == 102
    assert got[0]["volt_mv"] == 15600
    assert got[0]["target"] == 2
    print("✔ 单帧解析通过")

    # 2) 半帧拼接 + 中间夹垃圾字节
    stream = b"\x00\x11\x22" + raw[:7]
    parser2 = FrameParser()
    got2 = parser2.feed(stream)
    assert got2 == []
    got2 = parser2.feed(raw[7:] + raw)
    print("半帧+垃圾后解析:", len(got2), "帧")
    assert len(got2) >= 1
    print("✔ 断帧重组通过")

    # 3) 校验错应被丢弃
    bad = bytearray(raw)
    bad[-1] = (bad[-1] + 1) & 0xFF
    parser3 = FrameParser()
    got3 = parser3.feed(bytes(bad))
    print("坏校验帧:", got3, "（应为空）")
    assert got3 == []
    print("✔ 坏帧过滤通过")

    # 4) 目标点坐标核对
    print("-" * 50)
    print("目标点相对 H 点偏移（场地 X, 场地 Y）单位 cm：")
    for k, v in SITE_OFFSET_FROM_H.items():
        print("  {} 点: {}".format(TARGET_NAMES[k], v))
    print("  领取区: {}".format(PICKUP_OFFSET_FROM_H))
    print("-" * 50)
    print("全部通过")
