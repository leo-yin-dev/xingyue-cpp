#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""生成第二季第 0 讲的三张图：全景思维导图 / 请求生命周期 / 岗位技能地图。
深色科技风，与封面同族。输出 PNG 到 插图/第二季/00-intro/。
"""
import math
import pathlib

from PIL import Image, ImageDraw, ImageFont

FONT_PATH = "/System/Library/Fonts/Hiragino Sans GB.ttc"
FONT_BOLD_IDX = 2   # W6
FONT_REG_IDX = 0    # W3
MONO_PATH = "/System/Library/Fonts/Menlo.ttc"
MONO_BOLD_IDX = 1

BG_TOP = (7, 10, 18)
BG_BOT = (4, 6, 11)
WHITE = (244, 247, 252)
GRAY = (148, 163, 184)
DIM = (100, 116, 139)
CYAN = (34, 211, 238)
VIOLET = (167, 139, 250)
GREEN = (52, 211, 153)
AMBER = (251, 191, 36)
LINE = (38, 52, 74)
PANEL = (13, 20, 34)

OUT = pathlib.Path("/Users/qt/Desktop/公众号/插图/第二季/00-intro")
OUT.mkdir(parents=True, exist_ok=True)


def font(size, bold=False):
    return ImageFont.truetype(FONT_PATH, size, index=FONT_BOLD_IDX if bold else FONT_REG_IDX)


def mono(size):
    return ImageFont.truetype(MONO_PATH, size, index=MONO_BOLD_IDX)


def bg(w, h):
    im = Image.new("RGB", (w, h), BG_BOT)
    d = ImageDraw.Draw(im)
    for y in range(h):
        t = y / h
        r = int(BG_TOP[0] * (1 - t) + BG_BOT[0] * t)
        g = int(BG_TOP[1] * (1 - t) + BG_BOT[1] * t)
        b = int(BG_TOP[2] * (1 - t) + BG_BOT[2] * t)
        d.line([(0, y), (w, y)], fill=(r, g, b))
    # 网格
    for x in range(0, w, 48):
        d.line([(x, 0), (x, h)], fill=(10, 16, 28))
    for y in range(0, h, 48):
        d.line([(0, y), (w, y)], fill=(10, 16, 28))
    return im, d


def header(d, w, kicker, title):
    d.rectangle([0, 0, w, 4], fill=CYAN)
    d.text((56, 44), kicker, font=mono(20), fill=CYAN)
    d.text((56, 78), title, font=font(44, bold=True), fill=WHITE)


def wrap(d, text, fnt, max_w):
    lines, cur = [], ""
    for ch in text:
        if d.textlength(cur + ch, font=fnt) <= max_w:
            cur += ch
        else:
            lines.append(cur)
            cur = ch
    if cur:
        lines.append(cur)
    return lines


def box(d, xy, title, lines, accent=CYAN, title_size=24, body_size=17, pad=16, max_w=None):
    x0, y0, x1, y1 = xy
    d.rounded_rectangle(xy, radius=14, fill=PANEL, outline=LINE, width=1)
    d.rounded_rectangle([x0, y0, x0 + 5, y1], radius=2, fill=accent)
    d.text((x0 + pad + 6, y0 + pad - 2), title, font=font(title_size, bold=True), fill=WHITE)
    y = y0 + pad + title_size + 12
    fnt = font(body_size)
    inner = (x1 - x0) - 2 * pad - 6
    for raw in lines:
        for ln in wrap(d, raw, fnt, inner):
            d.text((x0 + pad + 6, y), ln, font=fnt, fill=GRAY)
            y += body_size + 8
    return y


def arrow(d, p0, p1, color=LINE, width=3):
    d.line([p0, p1], fill=color, width=width)
    ang = math.atan2(p1[1] - p0[1], p1[0] - p0[0])
    size = 12
    for da in (math.radians(155), math.radians(-155)):
        x = p1[0] + size * math.cos(ang + da)
        y = p1[1] + size * math.sin(ang + da)
        d.line([p1, (x, y)], fill=color, width=width)


# ---------------------------------------------------------------- 图 1：全景思维导图
def diagram_map():
    W, H = 1080, 1200
    im, d = bg(W, H)
    header(d, W, "SEASON 2 · LECTURE 0", "AI Infra 全景")
    d.text((56, 140), "不训练模型，专拆「模型怎么跑起来」的每一笔账", font=font(22), fill=GRAY)

    cx, cy = 540, 640
    branches = [
        ("模型文件", ["GGUF 布局 · 量化块", "Q4_K / Q8_0 / 6.16 BPW", "第 3–5 讲"], CYAN),
        ("推理运行时", ["llama.cpp · mmap 加载", "prefill 134–145 t/s", "decode 38–43 t/s", "第 1–2 讲"], VIOLET),
        ("内存账本", ["KV Cache 12KB/token", "PagedAttention 块表", "容量规划", "第 2 / 6 / 7 / 21 讲"], GREEN),
        ("算力", ["CUDA 三层 · PTX", "SIMT / bank conflict", "GEMM · roofline", "第 8–16 讲"], AMBER),
        ("服务层", ["调度 · 连续批处理", "前缀缓存 COW", "epoll 服务骨架", "第 19–22 讲"], CYAN),
        ("排障", ["perf 火焰图", "off-CPU / 符号", "12 个指标清单", "第 17–18 / 21 讲"], VIOLET),
    ]
    positions = [
        (72, 250, 372, 420),
        (708, 250, 1008, 460),
        (72, 520, 372, 730),
        (708, 540, 1008, 750),
        (72, 820, 372, 970),
        (708, 830, 1008, 980),
    ]
    d.ellipse([cx - 96, cy - 96, cx + 96, cy + 96], outline=LINE, width=2)
    d.ellipse([cx - 84, cy - 84, cx + 84, cy + 84], fill=(16, 26, 44), outline=CYAN, width=3)
    d.text((cx, cy - 26), "AI Infra", font=font(34, bold=True), fill=WHITE, anchor="mm")
    d.text((cx, cy + 18), "推理基础设施", font=font(18), fill=CYAN, anchor="mm")

    for (title, lines, accent), xy in zip(branches, positions):
        x0, y0, x1, y1 = xy
        box(d, xy, title, lines, accent=accent)
        # 连线到中心（从盒子边缘连到圆边）
        px = min(max(cx, x0), x1)
        py = min(max(cy, y0), y1)
        dx, dy = cx - px, cy - py
        dist = math.hypot(dx, dy) or 1
        p0 = (px + dx / dist * 2, py + dy / dist * 2)
        p1 = (cx - dx / dist * 96, cy - dy / dist * 96)
        d.line([p0, p1], fill=(45, 64, 92), width=2)

    d.text((56, H - 64), "行樾 · 第二季 · AI Infra 与无卡 CUDA", font=font(18), fill=DIM)
    d.text((W - 56, H - 64), "01 / 03", font=mono(18), fill=DIM, anchor="ra")
    im.save(OUT / "ai-infra-map.png")
    print("saved ai-infra-map.png")


# ---------------------------------------------------------------- 图 2：请求生命周期
def diagram_lifecycle():
    W, H = 1080, 760
    im, d = bg(W, H)
    header(d, W, "SEASON 2 · LECTURE 0", "一个请求的完整生命周期")
    d.text((56, 140), "数字来自第 1、2 讲在同一台 4 核无 GPU 机器上的实测", font=font(20), fill=GRAY)

    steps = [
        ("① 接入", ["HTTP / 长连接", "鉴权 · 限流"], CYAN),
        ("② 预处理", ["tokenize", "拼 chat 模板"], VIOLET),
        ("③ 调度", ["排队 / 凑批", "连续批处理"], AMBER),
        ("④ prefill", ["整段一次算完", "134–145 t/s"], GREEN),
        ("⑤ decode", ["逐个 token 生成", "38–43 t/s"], CYAN),
        ("⑥ 流式返回", ["边生成边返回", "TTFT / TPOT"], VIOLET),
    ]
    bw, bh, gap = 152, 138, 20
    x = 56
    y = 205
    for title, lines, accent in steps:
        box(d, (x, y, x + bw, y + bh), title, lines, accent=accent, title_size=22, body_size=15, pad=12)
        if x + bw + gap < W - 40 and title != steps[-1][0]:
            arrow(d, (x + bw + 4, y + bh // 2), (x + bw + gap - 4, y + bh // 2), color=(70, 96, 130))
        x += bw + gap

    # 内存条
    m_y = 460
    d.text((56, m_y - 40), "同一时刻，进程里还躺着三块内存：", font=font(20, bold=True), fill=WHITE)
    bars = [
        ("模型权重 463 MiB（mmap 按需加载）", 0.52, CYAN),
        ("KV Cache 12KB × 上下文（32K = 384 MiB）", 0.34, GREEN),
        ("计算缓冲 69 MiB + 运行时", 0.14, AMBER),
    ]
    total_w = W - 112
    bx = 56
    for label, frac, color in bars:
        w = int(total_w * frac)
        d.rounded_rectangle([bx, m_y, bx + w - 6, m_y + 46], radius=8, fill=(18, 28, 46), outline=color, width=2)
        tx = bx + 14
        fnt = font(16)
        while d.textlength(label, font=fnt) > w - 24:
            fnt = font(fnt.size - 1)
        d.text((tx, m_y + 13), label, font=fnt, fill=WHITE)
        bx += w

    d.text((56, m_y + 84), "decode 每生成 1 个 token：读一遍权重（约 19GB/s）＋ 读整段历史 KV ＋ 每步一次线程同步。",
           font=font(19), fill=GRAY)
    d.text((56, m_y + 120), "上下文越长，KV 越贵；并发越多，KV 成倍叠加——第 2 讲讲单价，第 6、7 讲讲怎么省。",
           font=font(19), fill=GRAY)

    d.text((56, H - 56), "行樾 · 第二季 · AI Infra 与无卡 CUDA", font=font(18), fill=DIM)
    d.text((W - 56, H - 56), "02 / 03", font=mono(18), fill=DIM, anchor="ra")
    im.save(OUT / "request-lifecycle.png")
    print("saved request-lifecycle.png")


# ---------------------------------------------------------------- 图 3：岗位技能地图
def diagram_jobs():
    W, H = 1080, 980
    im, d = bg(W, H)
    header(d, W, "SEASON 2 · LECTURE 0", "AI Infra 岗位技能地图")
    d.text((56, 140), "三类岗位考的东西不一样，别把「会调 API」当成「懂 Infra」", font=font(20), fill=GRAY)

    cols = [
        ("推理优化工程师", "把单次推理做快、做省", [
            "KV Cache / PagedAttention",
            "量化与反量化（GGUF）",
            "内存带宽与 roofline",
            "CUDA / SIMT / bank conflict",
            "GEMM 与算子优化",
        ], "对应：第 1–7 / 8–16 讲", CYAN),
        ("推理平台工程师", "把模型稳定地服务出去", [
            "请求生命周期与调度",
            "连续批处理 / 前缀缓存",
            "容量规划与并发模型",
            "perf 火焰图与排障",
            "服务骨架（epoll / 背压）",
        ], "对应第 19–22 讲", VIOLET),
        ("训练平台工程师", "把训练任务跑稳跑满", [
            "分布式通信（本季不展开）",
            "GPU 利用率与显存账",
            "内核 / 驱动 / 容器环境",
            "任务编排与存储",
            "CUDA 编译链基础",
        ], "本季命中：第 8–9 / 16 讲", GREEN),
    ]
    x = 56
    col_w = 310
    gap = 21
    for title, sub, items, tag, accent in cols:
        d.rounded_rectangle([x, 200, x + col_w, 820], radius=16, fill=PANEL, outline=LINE, width=1)
        d.rounded_rectangle([x, 200, x + col_w, 208], radius=4, fill=accent)
        d.text((x + 22, 232), title, font=font(26, bold=True), fill=WHITE)
        d.text((x + 22, 272), sub, font=font(17), fill=GRAY)
        yy = 320
        for it in items:
            d.ellipse([x + 22, yy + 7, x + 30, yy + 15], fill=accent)
            for ln in wrap(d, it, font(17), col_w - 62):
                d.text((x + 40, yy), ln, font=font(17), fill=WHITE)
                yy += 24
            yy += 12
        d.text((x + 22, 756), tag, font=font(16, bold=True), fill=accent)
        x += col_w + gap

    d.text((56, H - 62), "共同底座：C++ / Linux / 多线程 / 一点点网络（第一季打下的那部分）", font=font(19), fill=GRAY)
    d.text((W - 56, H - 62), "03 / 03", font=mono(18), fill=DIM, anchor="ra")
    im.save(OUT / "jobs-map.png")
    print("saved jobs-map.png")


if __name__ == "__main__":
    diagram_map()
    diagram_lifecycle()
    diagram_jobs()
