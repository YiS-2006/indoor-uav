# -*- coding: utf-8 -*-
"""
无人机定点投放 · 自制地面站
================================================

运行环境：Python 3.8+ / tkinter（标准库）/ pyserial
启动方式：双击 启动地面站.bat，或
          python ground_station.py

界面快捷键：F11 全屏 / F5 连接或断开 / F2 切换模拟数据
"""

import os
import sys
import csv
import time
import queue
import threading
import tkinter as tk
from datetime import datetime
from tkinter import messagebox, ttk

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from protocol import (
    FrameParser, pack_frame,
    PHASE_NAMES, PHASE_SHORT,
    TARGET_NAMES,
    EVT_DROP_DONE, EVT_LAND_DONE, EVT_TARGET_1, EVT_TARGET_2,
)

try:
    import serial
    from serial.tools import list_ports
    HAS_SERIAL = True
except ImportError:
    HAS_SERIAL = False


# ==================== 配色与字体 ====================

BG = "#0f1115"
PANEL = "#1a1e27"
PANEL2 = "#151922"
BORDER = "#2a303d"
TEXT = "#e6e9ef"
SUB = "#7d8798"
CYAN = "#22d3ee"
GREEN = "#22c55e"
AMBER = "#f59e0b"
RED = "#ef4444"
BLUE = "#60a5fa"

F_LABEL = ("Microsoft YaHei UI", 10)
F_LABEL_S = ("Microsoft YaHei UI", 9)
F_VALUE = ("Consolas", 40, "bold")
F_VALUE_M = ("Microsoft YaHei UI", 24, "bold")
F_TITLE = ("Microsoft YaHei UI", 15, "bold")
F_LOG = ("Consolas", 9)
F_SMALL = ("Consolas", 10)

BAUD_LIST = ["9600", "19200", "38400", "57600", "115200"]


class GroundStation:

    def __init__(self, root):
        self.root = root
        self.root.title("无人机定点投放 · 地面站")
        self.root.geometry("1260x880")
        self.root.minsize(1120, 780)
        self.root.configure(bg=BG)

        # 串口
        self.ser = None
        self.ser_thread = None
        self.rx_queue = queue.Queue()
        self.connected = False
        self.port_map = {}          # 显示名 -> 设备名

        # 解析器与统计
        self.parser = FrameParser()
        self.last_seq = None
        self.stat_recv = 0
        self.stat_lost = 0
        self.stat_bad = 0
        self.prev_events = 0
        self.last_rx_time = 0.0
        self.hz_count = 0
        self.hz_time = time.time()
        self.csv_writer = None
        self.csv_file = None

        # 任务上下文
        self.task_drop = 0          # 投放点
        self.task_land = 0          # 着陆点

        # 模拟
        self.sim_on = False
        self.sim_start = 0.0
        self.sim_seq = 0
        self.sim_prev_phase = -1

        # 界面变量
        self.var_port = tk.StringVar()
        self.var_baud = tk.StringVar(value="9600")
        self.var_sim = tk.BooleanVar(value=False)
        self.var_status = tk.StringVar(value="未连接")

        self._build_ui()
        self._refresh_ports()

        self.root.bind("<F11>", lambda e: self._toggle_fullscreen())
        self.root.bind("<F5>", lambda e: self._toggle_connect())
        self.root.bind("<F2>", lambda e: self._toggle_sim())
        self.root.protocol("WM_DELETE_WINDOW", self._on_close)

        self.log("地面站已启动，等待数据…", SUB)
        if not HAS_SERIAL:
            self.log("警告：未安装 pyserial，只能使用模拟模式（pip install pyserial）", AMBER)

        self._poll()

    # ==================== 界面构建 ====================

    def _build_ui(self):
        # ---------- 顶栏 ----------
        top = tk.Frame(self.root, bg=PANEL, height=62)
        top.pack(side="top", fill="x")
        top.pack_propagate(False)

        tk.Label(top, text="无人机定点投放 · 地面站", font=F_TITLE,
                 fg=TEXT, bg=PANEL).pack(side="left", padx=18)

        self.btn_conn = tk.Button(top, text="连接", command=self._toggle_connect,
                                  font=F_LABEL, bg="#2563eb", fg="white",
                                  activebackground="#1d4ed8", activeforeground="white",
                                  relief="flat", bd=0, padx=18, pady=5, cursor="hand2")
        self.btn_conn.pack(side="right", padx=(8, 16), pady=12)

        tk.Label(top, text="波特率", font=F_LABEL_S, fg=SUB, bg=PANEL).pack(side="right")
        baud = tk.OptionMenu(top, self.var_baud, *BAUD_LIST)
        baud.config(font=F_SMALL, bg=PANEL2, fg=TEXT, activebackground=BORDER,
                    activeforeground=TEXT, relief="flat", bd=0,
                    highlightthickness=1, highlightbackground=BORDER, width=7)
        baud["menu"].config(bg=PANEL2, fg=TEXT, font=F_SMALL)
        baud.pack(side="right", padx=(4, 14), pady=14)

        self.menu_port = tk.OptionMenu(top, self.var_port, "")
        self.menu_port.config(font=F_SMALL, bg=PANEL2, fg=TEXT, activebackground=BORDER,
                              activeforeground=TEXT, relief="flat", bd=0,
                              highlightthickness=1, highlightbackground=BORDER, width=24)
        self.menu_port["menu"].config(bg=PANEL2, fg=TEXT, font=F_SMALL)
        self.menu_port.pack(side="right", padx=4, pady=14)

        tk.Label(top, text="串口", font=F_LABEL_S, fg=SUB, bg=PANEL).pack(side="right")

        btn_r = tk.Button(top, text="刷新", command=self._refresh_ports,
                          font=F_LABEL_S, bg=PANEL2, fg=SUB, activebackground=BORDER,
                          activeforeground=TEXT, relief="flat", bd=0, padx=10, pady=5,
                          cursor="hand2", highlightthickness=1, highlightbackground=BORDER)
        btn_r.pack(side="right", padx=(10, 4), pady=14)

        # ---------- 底部（必须先于 body 打包，否则会被 expand 的 body 挤出窗口）----------
        foot = tk.Frame(self.root, bg=PANEL, height=44)
        foot.pack(side="bottom", fill="x")
        foot.pack_propagate(False)

        cb_sim = tk.Checkbutton(foot, text="模拟数据", variable=self.var_sim,
                                command=self._toggle_sim, font=F_LABEL,
                                fg=SUB, bg=PANEL, selectcolor=PANEL2,
                                activebackground=PANEL, activeforeground=TEXT,
                                bd=0, highlightthickness=0, cursor="hand2")
        cb_sim.pack(side="left", padx=(18, 10), pady=10)

        for txt, cmd in [("清空日志", self._clear_log),
                         ("保存 CSV", self._toggle_csv),
                         ("复位统计", self._reset_stat)]:
            b = tk.Button(foot, text=txt, command=cmd, font=F_LABEL_S,
                          bg=PANEL2, fg=SUB, activebackground=BORDER,
                          activeforeground=TEXT, relief="flat", bd=0,
                          padx=12, pady=4, cursor="hand2",
                          highlightthickness=1, highlightbackground=BORDER)
            b.pack(side="left", padx=4, pady=8)

        self.lbl_status = tk.Label(foot, textvariable=self.var_status, font=F_LABEL_S,
                                   fg=SUB, bg=PANEL)
        self.lbl_status.pack(side="right", padx=18)

        # ---------- 主数据区 ----------
        body = tk.Frame(self.root, bg=BG)
        body.pack(side="top", fill="both", expand=True, padx=14, pady=(10, 4))

        row1 = tk.Frame(body, bg=BG)
        row1.pack(fill="x")
        self.card_height = self._card(row1, "高度", "--", "m", F_VALUE, CYAN, 1)
        self.card_volt = self._card(row1, "电池电压", "--", "V", F_VALUE, TEXT, 1)
        self.card_mode = self._card(row1, "执行方式", "--", "", F_VALUE_M, GREEN, 1)
        self.card_link = self._card(row1, "通信状态", "--", "", F_VALUE_M, GREEN, 1)

        row2 = tk.Frame(body, bg=BG)
        row2.pack(fill="x", pady=(10, 0))
        self.card_target = self._card(row2, "当前目标", "--", "", F_VALUE_M, BLUE, 2)
        self.card_phase = self._card(row2, "任务阶段", "--", "", F_VALUE_M, TEXT, 3)

        # ---------- 阶段进度条 ----------
        prog_wrap = tk.Frame(body, bg=PANEL, highlightbackground=BORDER,
                             highlightthickness=1)
        prog_wrap.pack(fill="x", pady=(10, 0))
        tk.Label(prog_wrap, text="任务流程", font=F_LABEL_S, fg=SUB,
                 bg=PANEL).pack(anchor="w", padx=14, pady=(8, 4))

        self.prog_holder = tk.Frame(prog_wrap, bg=PANEL)
        self.prog_holder.pack(fill="x", padx=12, pady=(0, 10))
        self.prog_cells = []
        seq = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10]
        for p in seq:
            cell = tk.Frame(self.prog_holder, bg=PANEL2, highlightbackground=BORDER,
                            highlightthickness=1)
            cell.pack(side="left", fill="x", expand=True, padx=2)
            lbl = tk.Label(cell, text=PHASE_SHORT[p], font=F_LABEL_S, fg=SUB, bg=PANEL2)
            lbl.pack(pady=6)
            self.prog_cells.append((p, cell, lbl))

        # ---------- 日志 + 统计 ----------
        bottom = tk.Frame(body, bg=BG)
        bottom.pack(fill="both", expand=True, pady=(10, 0))

        left = tk.Frame(bottom, bg=PANEL, highlightbackground=BORDER, highlightthickness=1)
        left.pack(side="left", fill="both", expand=True)
        tk.Label(left, text="事件日志", font=F_LABEL_S, fg=SUB,
                 bg=PANEL).pack(anchor="w", padx=12, pady=(8, 0))

        log_box = tk.Frame(left, bg=PANEL)
        log_box.pack(fill="both", expand=True, padx=10, pady=(4, 10))
        self.log_text = tk.Text(log_box, bg=PANEL2, fg=TEXT, font=F_LOG,
                                relief="flat", bd=0, wrap="word",
                                insertbackground=TEXT, padx=8, pady=6,
                                highlightthickness=0)
        st = ttk.Style()
        try:
            st.theme_use("clam")
        except Exception:
            pass
        st.configure("GS.Vertical.TScrollbar", background=BORDER, troughcolor=PANEL2,
                     bordercolor=PANEL2, arrowcolor=SUB, darkcolor=BORDER,
                     lightcolor=BORDER, gripcount=0, width=9)
        st.map("GS.Vertical.TScrollbar", background=[("active", "#3b4454")])
        sb = ttk.Scrollbar(log_box, orient="vertical", style="GS.Vertical.TScrollbar",
                           command=self.log_text.yview)
        self.log_text.config(yscrollcommand=sb.set)
        sb.pack(side="right", fill="y")
        self.log_text.pack(side="left", fill="both", expand=True)
        self.log_text.tag_config("t_sub", foreground=SUB)
        self.log_text.tag_config("t_ok", foreground=GREEN)
        self.log_text.tag_config("t_warn", foreground=AMBER)
        self.log_text.tag_config("t_err", foreground=RED)
        self.log_text.tag_config("t_info", foreground=BLUE)
        self.log_text.tag_config("t_cyan", foreground=CYAN)
        self.log_text.config(state="disabled")

        right = tk.Frame(bottom, bg=PANEL, width=250,
                         highlightbackground=BORDER, highlightthickness=1)
        right.pack(side="right", fill="y", padx=(10, 0))
        right.pack_propagate(False)

        tk.Label(right, text="通信统计", font=F_LABEL_S, fg=SUB,
                 bg=PANEL).pack(anchor="w", padx=14, pady=(8, 6))

        self.stat_labels = {}
        for key, name in [("recv", "有效帧"), ("lost", "丢包"), ("bad", "坏帧"),
                          ("rate", "丢包率"), ("hz", "刷新率")]:
            row = tk.Frame(right, bg=PANEL)
            row.pack(fill="x", padx=14, pady=3)
            tk.Label(row, text=name, font=F_LABEL_S, fg=SUB, bg=PANEL).pack(side="left")
            v = tk.Label(row, text="0", font=("Consolas", 12, "bold"), fg=TEXT, bg=PANEL)
            v.pack(side="right")
            self.stat_labels[key] = v

        tk.Frame(right, bg=BORDER, height=1).pack(fill="x", padx=14, pady=(10, 8))
        tk.Label(right, text="协议", font=F_LABEL_S, fg=SUB,
                 bg=PANEL).pack(anchor="w", padx=14)
        for k, v in [("帧长", "16 字节"), ("波特率", "9600"), ("频率", "10 Hz")]:
            row = tk.Frame(right, bg=PANEL)
            row.pack(fill="x", padx=14, pady=2)
            tk.Label(row, text=k, font=F_LABEL_S, fg=SUB, bg=PANEL).pack(side="left")
            tk.Label(row, text=v, font=("Consolas", 10), fg=SUB,
                     bg=PANEL).pack(side="right")

    def _card(self, parent, title, value, unit, font, color, stretch):
        f = tk.Frame(parent, bg=PANEL, highlightbackground=BORDER, highlightthickness=1)
        f.pack(side="left", fill="x", expand=True, padx=(0 if stretch == 1 else 6, 6))
        tk.Label(f, text=title, font=F_LABEL_S, fg=SUB, bg=PANEL).pack(anchor="w", padx=14, pady=(9, 0))
        line = tk.Frame(f, bg=PANEL)
        line.pack(anchor="w", padx=14, pady=(0, 10))
        lbl = tk.Label(line, text=value, font=font, fg=color, bg=PANEL)
        lbl.pack(side="left")
        u = tk.Label(line, text=unit, font=F_LABEL_S, fg=SUB, bg=PANEL)
        u.pack(side="left", padx=(6, 0), pady=(0, 3))
        return lbl

    # ==================== 串口 ====================

    def _refresh_ports(self):
        if not HAS_SERIAL:
            self.port_map = {"（无 pyserial）": ""}
            self.var_port.set("（无 pyserial）")
            return
        ports = []
        try:
            ports = list(list_ports.comports())
        except Exception:
            ports = []

        self.port_map = {}
        for p in ports:
            desc = p.description or ""
            if desc and desc != "n/a":
                self.port_map["{}  {}".format(p.device, desc)] = p.device
            else:
                self.port_map[p.device] = p.device

        if not self.port_map:
            self.port_map = {"（未发现串口）": ""}

        menu = self.menu_port["menu"]
        menu.delete(0, "end")
        for name in self.port_map:
            menu.add_command(label=name,
                             command=lambda n=name: self.var_port.set(n))

        first = list(self.port_map.keys())[0]
        self.var_port.set(first)

        name_hint = [n for n in self.port_map if "CH340" in n.upper()]
        if name_hint:
            self.var_port.set(name_hint[0])
            self.log("已自动选中 CH340 串口：{}".format(name_hint[0]), SUB)

    def _toggle_connect(self):
        if self.connected:
            self._disconnect()
        else:
            self._connect()

    def _connect(self):
        if not HAS_SERIAL:
            messagebox.showerror("缺少依赖", "未安装 pyserial。\n请运行：pip install pyserial")
            return
        key = self.var_port.get()
        dev = self.port_map.get(key, "")
        if not dev:
            messagebox.showwarning("未选择串口", "请先选择一个有效串口，或勾选「模拟数据」。")
            return
        try:
            self.ser = serial.Serial(dev, int(self.var_baud.get()),
                                     timeout=0.1, write_timeout=0.5)
        except Exception as e:
            messagebox.showerror("打开串口失败", "{}：{}".format(dev, e))
            self.log("打开串口失败：{}".format(e), RED)
            return

        self.connected = True
        self.parser.reset()
        self.last_seq = None
        self.last_rx_time = time.time()
        self.btn_conn.config(text="断开", bg="#475569", activebackground="#334155")
        self.var_status.set("已连接 {}".format(dev))
        self.lbl_status.config(fg=GREEN)
        self.log("串口已打开：{} @ {}".format(dev, self.var_baud.get()), GREEN)

        self.ser_thread = threading.Thread(target=self._serial_worker, daemon=True)
        self.ser_thread.start()

    def _disconnect(self):
        self.connected = False
        if self.ser:
            try:
                self.ser.close()
            except Exception:
                pass
            self.ser = None
        self.btn_conn.config(text="连接", bg="#2563eb", activebackground="#1d4ed8")
        self.var_status.set("未连接")
        self.lbl_status.config(fg=SUB)
        self.log("串口已关闭", SUB)

    def _serial_worker(self):
        while self.connected and self.ser:
            try:
                n = self.ser.in_waiting
                data = self.ser.read(n if n > 0 else 1)
                if data:
                    self.rx_queue.put(data)
            except Exception as e:
                self.rx_queue.put(("__ERR__", str(e)))
                break
            time.sleep(0.008)

    # ==================== 数据轮询 ====================

    def _poll(self):
        try:
            while True:
                item = self.rx_queue.get_nowait()
                if isinstance(item, tuple) and item[0] == "__ERR__":
                    self.log("串口读取出错：{}".format(item[1]), RED)
                    self._disconnect()
                    break
                for f in self.parser.feed(item):
                    self._on_frame(f, simulated=False)
        except queue.Empty:
            pass

        # 通信超时检测
        if self.connected and time.time() - self.last_rx_time > 1.5:
            if self.card_link.cget("text") != "断开":
                self.card_link.config(text="断开", fg=RED)
                self.log("通信超时：1.5 秒未收到数据", RED)

        # 刷新率每秒结算一次
        now2 = time.time()
        if now2 - self.hz_time >= 1.0:
            hz = self.hz_count / (now2 - self.hz_time)
            self.hz_time = now2
            self.hz_count = 0
            self.stat_labels["hz"].config(
                text="{:.1f}".format(hz),
                fg=RED if hz < 3 else (GREEN if hz >= 8 else AMBER))

        if self.sim_on:
            self._sim_tick()

        self.root.after(40, self._poll)

    def _on_frame(self, f, simulated):
        now = time.time()
        self.last_rx_time = now
        self.stat_recv += 1
        self.hz_count += 1

        # 丢包统计（seq 连续性）
        if self.last_seq is not None:
            gap = (f["seq"] - self.last_seq - 1) & 0xFF
            if 0 < gap < 100:
                self.stat_lost += gap
        self.last_seq = f["seq"]

        self.stat_bad = self.parser.stat_bad_head + self.parser.stat_garbage

        # ---- 高度 ----
        h = f["height_cm"]
        if h < 0:
            self.card_height.config(text="--", fg=SUB)
        else:
            self.card_height.config(text="{:.2f}".format(h / 100.0), fg=CYAN)

        # ---- 电压 ----
        v = f["volt_mv"]
        if v <= 0:
            self.card_volt.config(text="--", fg=SUB)
        else:
            vs = v / 1000.0
            color = GREEN
            if vs < 13.6:
                color = RED
            elif vs < 14.4:
                color = AMBER
            self.card_volt.config(text="{:.2f}".format(vs), fg=color)

        # ---- 执行方式 ----
        if f["mode"] == 1:
            self.card_mode.config(text="自动", fg=GREEN)
        else:
            self.card_mode.config(text="手动", fg=AMBER)

        # ---- 通信状态 ----
        if f["link"] == 1:
            self.card_link.config(text="正常", fg=GREEN)
        else:
            self.card_link.config(text="断开", fg=RED)

        # ---- 事件（上升沿） ----
        ev = f["events"]
        rising = ev & (~self.prev_events & 0xFF)
        if rising & EVT_TARGET_1:
            self.task_drop = f["target"]
            nm = TARGET_NAMES.get(f["target"], "?")
            if f["target"] == 0:
                self.log("收到第 1 个任务 → 投放点（字母待解析）", BLUE)
            else:
                self.log("收到第 1 个任务：{} 点 → 投放点".format(nm), BLUE)
        if rising & EVT_TARGET_2:
            self.task_land = f["target"]
            nm = TARGET_NAMES.get(f["target"], "?")
            if f["target"] == 0:
                self.log("收到第 2 个任务 → 着陆点（字母待解析）", BLUE)
            else:
                self.log("收到第 2 个任务：{} 点 → 着陆点".format(nm), BLUE)
        if rising & EVT_DROP_DONE:
            self.log("★ 投放完成", GREEN)
        if rising & EVT_LAND_DONE:
            self.log("★ 着陆完成，任务结束", GREEN)
        self.prev_events = ev

        # ---- 当前目标 ----
        tgt = f["target"]
        if tgt == 0:
            self.card_target.config(text="无", fg=SUB)
        else:
            nm = TARGET_NAMES.get(tgt, "?")
            if self.task_land != 0 and tgt == self.task_land:
                tag, c = "着陆点", BLUE
            else:
                tag, c = "投放点", AMBER
            self.card_target.config(text="{} 点 · {}".format(nm, tag), fg=c)

        # ---- 任务阶段 ----
        ph = f["phase"]
        self.card_phase.config(text=PHASE_NAMES.get(ph, "未知({})".format(ph)),
                               fg=RED if ph == 11 else TEXT)
        self._update_progress(ph)

        # ---- 统计面板 ----
        total = self.stat_recv + self.stat_lost
        rate = (self.stat_lost / total * 100.0) if total > 0 else 0.0
        self.stat_labels["recv"].config(text=str(self.stat_recv))
        self.stat_labels["lost"].config(text=str(self.stat_lost),
                                        fg=AMBER if self.stat_lost else TEXT)
        self.stat_labels["bad"].config(text=str(self.stat_bad))
        self.stat_labels["rate"].config(
            text="{:.2f}%".format(rate),
            fg=RED if rate > 5 else (AMBER if rate > 1 else GREEN))

        self.var_status.set("{}  |  帧 {} 字节  |  seq {}".format(
            "模拟" if simulated else "串口", 16, f["seq"]))
        self.lbl_status.config(fg=SUB)

        # ---- CSV ----
        if self.csv_writer:
            try:
                self.csv_writer.writerow([
                    datetime.now().strftime("%H:%M:%S.%f")[:-3],
                    f["height_cm"], f["volt_mv"], f["mode"], f["target"],
                    f["phase"], f["events"], f["link"], f["seq"],
                ])
                self.csv_file.flush()
            except Exception:
                pass

    def _update_progress(self, ph):
        for p, cell, lbl in self.prog_cells:
            if p == ph:
                cell.config(bg="#0e7490", highlightbackground=CYAN)
                lbl.config(bg="#0e7490", fg="#ffffff")
            elif p < ph and ph != 11:
                cell.config(bg="#134e4a", highlightbackground="#134e4a")
                lbl.config(bg="#134e4a", fg="#5eead4")
            else:
                cell.config(bg=PANEL2, highlightbackground=BORDER)
                lbl.config(bg=PANEL2, fg=SUB)

    # ==================== 模拟数据 ====================

    def _toggle_sim(self):
        self.sim_on = not self.sim_on
        self.var_sim.set(self.sim_on)
        if self.sim_on:
            self.sim_start = time.time()
            self.sim_seq = 0
            self.sim_prev_phase = -1
            self.task_drop = 0
            self.task_land = 0
            self.prev_events = 0
            self.log("已进入模拟数据模式（演示用）", CYAN)
        else:
            self.log("已退出模拟数据模式", SUB)

    def _sim_tick(self):
        __, st, ev, tgt, mode = self._sim_state(time.time() - self.sim_start)
        self.sim_seq = (self.sim_seq + 1) & 0xFF
        raw = pack_frame(height_cm=st["h"], volt_mv=st["v"], mode=mode,
                         target=tgt, phase=st["p"], events=ev, link=1,
                         seq=self.sim_seq)
        for f in self.parser.feed(raw):
            self._on_frame(f, simulated=True)

    @staticmethod
    def _sim_state(t):
        """按时间生成一次完整任务的假数据"""
        if t < 3:
            return None, {"p": 1, "h": int(t / 3 * 100), "v": 16700}, 0, 0, 1
        if t < 24:
            h = 100
        elif t < 27:
            h = 100 - int((t - 24) / 3 * 100)
        else:
            h = 0

        v = 16700 - int(t * 45)

        if t < 3:
            return None, {"p": 1, "h": h, "v": v}, 0, 0, 1
        if t < 6:
            return None, {"p": 2, "h": h, "v": v}, 0, 0, 1
        if t < 9:
            ev = EVT_TARGET_1 if 7.5 <= t < 8.5 else 0
            return None, {"p": 3, "h": h, "v": v}, ev, (2 if t >= 7.5 else 0), 1
        if t < 12:
            return None, {"p": 4, "h": h, "v": v}, 0, 2, 1
        if t < 14:
            ev = EVT_DROP_DONE if 12.8 <= t < 13.8 else 0
            return None, {"p": 5, "h": h, "v": v}, ev, 2, 1
        if t < 17:
            return None, {"p": 6, "h": h, "v": v}, 0, 2, 1
        if t < 20:
            ev = EVT_TARGET_2 if 18.0 <= t < 19.0 else 0
            return None, {"p": 7, "h": h, "v": v}, ev, (4 if t >= 18.0 else 2), 1
        if t < 24:
            return None, {"p": 8, "h": h, "v": v}, 0, 4, 1
        if t < 27:
            return None, {"p": 9, "h": h, "v": v}, 0, 4, 1
        ev = EVT_LAND_DONE if 26.5 <= t < 27.5 else 0
        return None, {"p": 10, "h": 0, "v": v}, ev, 4, 1

    # ==================== 日志与工具 ====================

    def log(self, msg, color=SUB):
        ts = datetime.now().strftime("%H:%M:%S")
        tag = "t_sub"
        if color == GREEN:
            tag = "t_ok"
        elif color == AMBER:
            tag = "t_warn"
        elif color == RED:
            tag = "t_err"
        elif color == BLUE:
            tag = "t_info"
        elif color == CYAN:
            tag = "t_cyan"

        self.log_text.config(state="normal")
        self.log_text.insert("end", "[{}] ".format(ts), "t_sub")
        self.log_text.insert("end", msg + "\n", tag)

        lines = int(self.log_text.index("end-1c").split(".")[0])
        if lines > 400:
            self.log_text.delete("1.0", "120.0")

        self.log_text.see("end")
        self.log_text.config(state="disabled")

    def _clear_log(self):
        self.log_text.config(state="normal")
        self.log_text.delete("1.0", "end")
        self.log_text.config(state="disabled")
        self.log("日志已清空", SUB)

    def _reset_stat(self):
        self.stat_recv = 0
        self.stat_lost = 0
        self.stat_bad = 0
        self.last_seq = None
        self.parser.reset()
        for k in self.stat_labels:
            self.stat_labels[k].config(text="0", fg=TEXT)
        self.log("统计已复位", SUB)

    def _toggle_csv(self):
        if self.csv_writer:
            try:
                self.csv_file.close()
            except Exception:
                pass
            self.csv_writer = None
            self.csv_file = None
            self.log("CSV 记录已停止", SUB)
            return
        fname = "log_{}.csv".format(datetime.now().strftime("%Y%m%d_%H%M%S"))
        try:
            self.csv_file = open(fname, "w", newline="", encoding="utf-8-sig")
            self.csv_writer = csv.writer(self.csv_file)
            self.csv_writer.writerow(["时间", "高度cm", "电压mV", "模式",
                                      "目标", "阶段", "事件", "链路", "序号"])
            self.log("开始记录 CSV：{}".format(fname), GREEN)
        except Exception as e:
            self.log("CSV 创建失败：{}".format(e), RED)
            self.csv_writer = None

    def _toggle_fullscreen(self):
        self.root.attributes("-fullscreen", not self.root.attributes("-fullscreen"))

    def _on_close(self):
        self.connected = False
        if self.ser:
            try:
                self.ser.close()
            except Exception:
                pass
        if self.csv_file:
            try:
                self.csv_file.close()
            except Exception:
                pass
        self.root.destroy()


def main():
    root = tk.Tk()
    try:
        root.tk.call("tk", "scaling", 1.2)
    except Exception:
        pass

    gs = GroundStation(root)

    # 演示/自检用：GS_AUTOSIM=1 启动即开模拟，GS_AUTOCLOSE=毫秒 定时退出
    if os.environ.get("GS_AUTOSIM") == "1":
        root.after(300, gs._toggle_sim)
    if os.environ.get("GS_AUTOCLOSE"):
        try:
            root.after(int(os.environ["GS_AUTOCLOSE"]), root.destroy)
        except Exception:
            pass

    root.mainloop()


if __name__ == "__main__":
    main()
