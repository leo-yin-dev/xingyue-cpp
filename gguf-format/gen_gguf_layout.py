#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""GGUF 布局图：真实 Qwen2.5-0.5B Q4_K_M 的 header/元数据/tensor info/对齐/数据区。"""
import pathlib

from PIL import Image, ImageDraw, ImageFont

FONT_PATH = "/System/Library/Fonts/Hiragino Sans GB.ttc"
MONO_PATH = "/System/Library/Fonts/Menlo.ttc"
OUT = pathlib.Path("/Users/qt/Desktop/公众号/插图/第二季/03-gguf")
OUT.mkdir(parents=True, exist_ok=True)

BG = (8, 11, 19)
PANEL = (14, 21, 36)
LINE = (40, 56, 80)
WHITE = (244, 247, 252)
GRAY = (150, 165, 188)
CYAN = (34, 211, 238)
VIOLET = (167, 139, 250)
GREEN = (52, 211, 153)
AMBER = (251, 191, 36)


def font(size, bold=False):
    return ImageFont.truetype(FONT_PATH, size, index=2 if bold else 0)


def mono(size):
    return ImageFont.truetype(MONO_PATH, size, index=1)


W, H = 1080, 780
im = Image.new("RGB", (W, H), BG)
d = ImageDraw.Draw(im)
for x in range(0, W, 48):
    d.line([(x, 0), (x, H)], fill=(12, 17, 29))
for y in range(0, H, 48):
    d.line([(0, y), (W, y)], fill=(12, 17, 29))

d.rectangle([0, 0, W, 4], fill=CYAN)
d.text((56, 40), "SEASON 2 · LECTURE 3", font=mono(20), fill=CYAN)
d.text((56, 72), "GGUF 的字节布局（真实文件）", font=font(42, bold=True), fill=WHITE)
d.text((56, 130), "Qwen2.5-0.5B Q4_K_M · 491,400,032 字节 · 291 个 tensor · 26 条元数据", font=font(19), fill=GRAY)

# 全文件条：按真实比例（数据区 98.8%）
bar_x0, bar_x1 = 56, W - 56
bar_y = 196
d.rounded_rectangle([bar_x0, bar_y, bar_x1, bar_y + 56], radius=10, fill=PANEL, outline=LINE)
info_w = 10
d.rounded_rectangle([bar_x0 + 4, bar_y + 4, bar_x0 + 4 + info_w, bar_y + 52], radius=6, fill=(40, 60, 90))
d.text((bar_x0 + 4 + info_w + 18, bar_y + 14), "header + metadata + tensor info ≈ 5.95 MB（1.2%）", font=font(18), fill=WHITE)
d.text((bar_x1 - 24, bar_y + 14), "tensor data 485.45 MB（98.8%）", font=font(18), fill=WHITE, anchor="ra")
d.text((bar_x0, bar_y + 70), "pixel 比例失真：信息区被放大了 100 倍，否则只有 1 个像素宽", font=font(15), fill=GRAY)

# 放大信息区
z_y = 330
d.text((56, z_y), "把前 5.95MB 放大：", font=font(22, bold=True), fill=WHITE)

seg_w = [("header", 96, CYAN), ("metadata", 280, VIOLET), ("tensor info", 380, AMBER), ("pad 3B", 84, GREEN)]
x = 56.0
bar2_y = z_y + 60
for name, w, color in seg_w:
    d.rounded_rectangle([x, bar2_y, x + w - 6, bar2_y + 46], radius=8, fill=(18, 28, 46), outline=color, width=2)
    d.text((x + 10, bar2_y + 11), name, font=font(17, bold=True), fill=WHITE)
    x += w
# data 方向箭头
d.line([(x + 6, bar2_y + 23), (W - 72, bar2_y + 23)], fill=(70, 96, 130), width=3)
d.polygon([(W - 56, bar2_y + 23), (W - 74, bar2_y + 14), (W - 74, bar2_y + 32)], fill=(70, 96, 130))
d.text((x + 8, bar2_y + 30), "data section →", font=mono(14), fill=GRAY)

notes = [
    ("header 24 字节（xxd 第一行，真实字节）", "4747 5546 0300 0000 2301 0000 0000 0000 1a00 0000 0000 0000", CYAN, "mono", 470),
    ("metadata：26 条 KV，值类型 U8…F64 / Str / Arr", "block_count=24 · head_count_kv=2 · context_length=32768", VIOLET, "cjk", 525),
    ("tensor info：dims 是 64 位整数数组", "output.weight [896,151936] Q8_0 offset=0，文件偏移 5,947,744", AMBER, "cjk", 580),
    ("data section：tensor 的 offset 相对这里计数", "首块 Q8_0：896×151936 ÷ 32 × 34 = 144,643,072 字节", GREEN, "cjk", 635),
]
for title, sub, color, mode, y in notes:
    d.rounded_rectangle([56, y, W - 56, y + 44], radius=10, fill=PANEL, outline=(30, 44, 66))
    d.rounded_rectangle([56, y, 62, y + 44], radius=2, fill=color)
    d.text((78, y + 4), title, font=font(16, bold=True), fill=WHITE)
    d.text((78, y + 23), sub, font=mono(13) if mode == "mono" else font(15), fill=GRAY)

d.text((56, H - 46), "行樾 · 第二季 · 第 3 讲 · 数字来自 gguf_dump 对真实 GGUF 的解析", font=font(16), fill=GRAY)
im.save(OUT / "gguf-layout.png")
print("saved", OUT / "gguf-layout.png")
