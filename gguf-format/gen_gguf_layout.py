#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""GGUF 布局图（极简版）：一图一个观点——文件由哪几段组成，offset 相对谁。"""
import pathlib

from PIL import Image, ImageDraw, ImageFont

FONT_PATH = "/System/Library/Fonts/Hiragino Sans GB.ttc"
MONO_PATH = "/System/Library/Fonts/Menlo.ttc"
OUT = pathlib.Path("/Users/qt/Desktop/公众号/插图/第二季/03-gguf")
OUT.mkdir(parents=True, exist_ok=True)

BG = (11, 15, 23)
TEXT = (244, 247, 252)
MUTED = (143, 163, 188)
ACCENT = (34, 211, 238)
DIM = (22, 96, 114)

W, H = 1080, 790
im = Image.new("RGB", (W, H), BG)
d = ImageDraw.Draw(im)


def font(size, bold=False):
    return ImageFont.truetype(FONT_PATH, size, index=2 if bold else 0)


def mono(size):
    return ImageFont.truetype(MONO_PATH, size, index=1)


d.text((64, 52), "GGUF 的字节布局", font=font(46, bold=True), fill=TEXT)
d.text((64, 120), "Qwen2.5-0.5B Q4_K_M · 491,400,032 字节（469MiB）", font=font(26), fill=MUTED)

rows = [
    ("header", "24 B", "magic / version / tensor 数 / 元数据条数", ACCENT),
    ("metadata", "26 条 KV", "架构、超参、词表、chat_template", DIM),
    ("tensor info", "291 条", "名字 / dims / 类型 / offset", ACCENT),
    ("pad", "3 B", "32 字节对齐，无含义", DIM),
    ("data section", "485,452,288 B", "权重数据；tensor offset 相对这里计数", ACCENT),
]
y = 208
for name, size, desc, color in rows:
    d.rectangle([64, y + 8, 78, y + 80], fill=color)
    d.text((104, y), name, font=font(34, bold=True), fill=TEXT)
    d.text((1016, y + 4), size, font=font(28), fill=TEXT, anchor="ra")
    d.text((104, y + 48), desc, font=font(26), fill=MUTED)
    y += 104

d.text((64, 744), "file_off = data_start + offset，data_start = 5,947,744", font=font(26), fill=MUTED)
im.save(OUT / "gguf-layout.png")
print("saved", OUT / "gguf-layout.png")
