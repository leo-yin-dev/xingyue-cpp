#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""第二季第 0 讲三张极简图：22 讲地图 / 请求六步 / 三类岗位。

规范：纯色底、无网格、一图一个观点、1080 宽、图内最小字号 24px。
输出 PNG 到 插图/第二季/00-intro/。
"""
import pathlib

from PIL import Image, ImageDraw, ImageFont

FONT_PATH = "/System/Library/Fonts/Hiragino Sans GB.ttc"
MONO_PATH = "/System/Library/Fonts/Menlo.ttc"
OUT = pathlib.Path("/Users/qt/Desktop/公众号/插图/第二季/00-intro")
OUT.mkdir(parents=True, exist_ok=True)

BG = (11, 15, 23)
TEXT = (244, 247, 252)
MUTED = (143, 163, 188)
ACCENT = (34, 211, 238)
DIM = (22, 96, 114)


def font(size, bold=False):
    return ImageFont.truetype(FONT_PATH, size, index=2 if bold else 0)


def mono(size):
    return ImageFont.truetype(MONO_PATH, size, index=1)


def canvas(w, h):
    im = Image.new("RGB", (w, h), BG)
    return im, ImageDraw.Draw(im)


def header(d, title, sub):
    d.text((64, 52), title, font=font(46, bold=True), fill=TEXT)
    d.text((64, 120), sub, font=font(26), fill=MUTED)


def footer(d, w, h, right):
    d.text((64, h - 52), "行樾 · 第二季 · AI Infra 与无卡 CUDA", font=font(24), fill=MUTED)
    d.text((w - 64, h - 52), right, font=mono(24), fill=MUTED, anchor="ra")


def rows(d, items, y, row_h=104):
    """每行一个观点：左侧色条 + 标题 + 一行说明，右侧讲号。"""
    for tag, title, desc, color in items:
        d.rectangle([64, y + 8, 80, y + 78], fill=color)
        d.text((108, y), title, font=font(34, bold=True), fill=TEXT)
        d.text((108, y + 46), desc, font=font(26), fill=MUTED)
        d.text((1016, y + 4), tag, font=font(28), fill=TEXT, anchor="ra")
        y += row_h
    return y


def diagram_map():
    W, H = 1080, 680
    im, d = canvas(W, H)
    header(d, "22 讲地图", "四段，把推理链路从加载拆到服务")
    items = [
        ("第 1–7 讲", "推理地基", "加载、KV Cache、量化、PagedAttention", ACCENT),
        ("第 8–15 讲", "无卡 CUDA", "PTX、SIMT、bank conflict、GEMM、FFmpeg", DIM),
        ("第 16–18 讲", "性能与服务", "roofline、perf 火焰图、无 root 排障", ACCENT),
        ("第 19–22 讲", "服务收口", "连续批处理、前缀缓存、容量规划、服务骨架", DIM),
    ]
    rows(d, items, 208)
    footer(d, W, H, "01 / 03")
    im.save(OUT / "ai-infra-map.png")
    print("saved ai-infra-map.png")


def diagram_lifecycle():
    W, H = 1080, 720
    im, d = canvas(W, H)
    header(d, "一个请求的六步", "从按下回车到第一个 token，再到流式返回")
    steps = [
        ("接入", "HTTP / 长连接，鉴权、限流"),
        ("预处理", "tokenize，拼 chat 模板"),
        ("调度", "进队列，等服务框架凑批"),
        ("prefill", "整段 prompt 一次算完：134–145 t/s"),
        ("decode", "逐个 token 生成：38–43 t/s"),
        ("流式返回", "边生成边返回；TTFT / TPOT"),
    ]
    y = 208
    for i, (name, desc) in enumerate(steps):
        color = ACCENT if i % 2 == 0 else DIM
        d.ellipse([64, y + 4, 96, y + 36], outline=color, width=4)
        d.text((80, y + 20), str(i + 1), font=mono(24), fill=TEXT, anchor="mm")
        d.text((120, y), name, font=font(34, bold=True), fill=TEXT)
        d.text((320, y + 4), desc, font=font(26), fill=MUTED)
        y += 80
    footer(d, W, H, "02 / 03")
    im.save(OUT / "request-lifecycle.png")
    print("saved request-lifecycle.png")


def diagram_jobs():
    W, H = 1080, 650
    im, d = canvas(W, H)
    header(d, "三类岗位，考的不是同一件事", "先定位岗位，再挑本季的讲")
    items = [
        ("第 1–16 讲", "推理优化工程师", "单次推理做快、做省：KV、量化、带宽、CUDA、GEMM", ACCENT),
        ("第 19–22 讲", "推理平台工程师", "多请求稳定服务：调度、批处理、容量、排障", DIM),
        ("第 8–9 讲", "训练平台工程师", "训练任务跑稳：驱动 / 容器、显存、环境（本季命中）", ACCENT),
    ]
    rows(d, items, 208)
    d.text((64, H - 116), "共同底座：C++ / Linux / 多线程 / 一点点网络", font=font(26), fill=MUTED)
    footer(d, W, H, "03 / 03")
    im.save(OUT / "jobs-map.png")
    print("saved jobs-map.png")


if __name__ == "__main__":
    diagram_map()
    diagram_lifecycle()
    diagram_jobs()
