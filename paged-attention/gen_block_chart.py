#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""块大小扫描：尾浪费（柱）与块表峰值内存（线），数据来自 block_manager 五档扫描。"""
import pathlib

from PIL import Image, ImageDraw, ImageFont

FONT_PATH = "/System/Library/Fonts/Hiragino Sans GB.ttc"
MONO_PATH = "/System/Library/Fonts/Menlo.ttc"
OUT = pathlib.Path(__file__).resolve().parent

BG = (8, 11, 19)
PANEL = (14, 21, 36)
GRID = (28, 38, 58)
WHITE = (244, 247, 252)
GRAY = (150, 165, 188)
CYAN = (34, 211, 238)
AMBER = (251, 191, 36)


def font(size, bold=False):
    return ImageFont.truetype(FONT_PATH, size, index=2 if bold else 0)


def mono(size):
    return ImageFont.truetype(MONO_PATH, size, index=1)


BLOCKS = [4, 8, 16, 32, 64]
WASTE = [0.6, 1.4, 1.7, 4.5, 7.1]          # %
TABLE_B = [17220, 8680, 4352, 2240, 1152]  # bytes at peak
WALL = [14033.6, 13830.5, 13653.1, 13594.0, 13571.9]  # ms

W, H = 1080, 720
im = Image.new("RGB", (W, H), BG)
d = ImageDraw.Draw(im)
for x in range(0, W, 48):
    d.line([(x, 0), (x, H)], fill=(12, 17, 29))
for y in range(0, H, 48):
    d.line([(0, y), (W, y)], fill=(12, 17, 29))
d.rectangle([0, 0, W, 4], fill=CYAN)

d.text((56, 34), "SEASON 2 · LECTURE 7", font=mono(20), fill=CYAN)
d.text((56, 64), "块大小的三条曲线：浪费 vs 块表 vs 墙钟", font=font(40, bold=True), fill=WHITE)
d.text((56, 118), "64 条序列 · 长度 100–1000 · 池 48,000 槽（4KB/token）· 每档同一种子", font=font(18), fill=GRAY)

L, R, T, B = 110, W - 130, 186, H - 196
d.rectangle([L, T, R, B], fill=PANEL, outline=(40, 56, 80))

# 左轴：浪费率 0-8%
YMAX = 8.0
def YL(v):
    return B - (B - T) * v / YMAX

for tick in range(0, 9, 2):
    y = YL(tick)
    d.line([(L, y), (R, y)], fill=GRID)
    d.text((L - 12, y), f"{tick}%", font=font(14), fill=GRAY, anchor="rm")
d.text((L, T - 26), "尾浪费（柱，左轴）", font=font(15), fill=GRAY, anchor="lm")

# 右轴：块表字节 0-18KB
TYMAX = 18000.0
def YR(v):
    return B - (B - T) * v / TYMAX

for tick in (0, 6000, 12000, 18000):
    d.text((R + 12, YR(tick)), f"{tick//1000} KB", font=font(14), fill=GRAY, anchor="lm")
d.text((R, T - 26), "块表峰值（线，右轴）", font=font(15), fill=GRAY, anchor="rm")

n = len(BLOCKS)
SLOT = (R - L) / n
xs = [L + SLOT * (i + 0.5) for i in range(n)]

# 柱：浪费率
bw = 92
for x, v in zip(xs, WASTE):
    top = YL(v)
    d.rounded_rectangle([x - bw / 2, top, x + bw / 2, B - 1], radius=6, fill=CYAN + (255,))
    d.text((x, top - 12), f"{v}%", font=font(16, bold=True), fill=WHITE, anchor="mb")

# 线：块表字节
pts = [(x, YR(v)) for x, v in zip(xs, TABLE_B)]
for i in range(len(pts) - 1):
    d.line([pts[i], pts[i + 1]], fill=AMBER, width=3)
for (x, y), v in zip(pts, TABLE_B):
    d.ellipse([x - 6, y - 6, x + 6, y + 6], fill=AMBER)
# 只标两端，避免与柱标签打架；中间读右轴
d.text((pts[0][0] + 18, pts[0][1] + 8), "17.2 KB", font=font(15, bold=True), fill=AMBER, anchor="lm")

# x 轴
for x, b in zip(xs, BLOCKS):
    d.text((x, B + 10), f"块 {b}", font=font(17, bold=True), fill=WHITE, anchor="ma")
d.text(((L + R) / 2, B + 44), "块大小（每块 token 数）——同一负载，仅换块大小", font=font(15), fill=GRAY, anchor="ma")

# 图例
d.rounded_rectangle([R - 300, T + 12, R - 12, T + 96], radius=8, fill=(10, 15, 26), outline=(40, 56, 80))
d.rectangle([R - 284, T + 28, R - 260, T + 44], fill=CYAN)
d.text((R - 250, T + 24), "尾浪费率（左轴）", font=font(14), fill=WHITE)
d.line([(R - 284, T + 68), (R - 260, T + 68)], fill=AMBER, width=3)
d.text((R - 250, T + 60), "块表内存（右轴）", font=font(14), fill=WHITE)

notes = [
    ("浪费随块大小近似线性", "每条序列平均浪费半块：块 4→0.6%，块 64→7.1%；块表按反比缩小：17.2 KB→1.2 KB"),
    ("gather 墙钟几乎不动", f"块 4：{WALL[0]/1000:.2f}s，块 64：{WALL[-1]/1000:.2f}s，只差 {100*(WALL[0]-WALL[-1])/WALL[0]:.1f}%——本形状下带宽不是块大小的函数"),
]
y = H - 128
for title, sub in notes:
    d.rounded_rectangle([56, y, W - 56, y + 44], radius=8, fill=PANEL, outline=(30, 44, 66))
    d.text((72, y + 4), title, font=font(16, bold=True), fill=WHITE)
    d.text((72, y + 25), sub, font=font(14), fill=GRAY)
    y += 54

im.save(OUT / "block-tradeoff.png")
print("saved", OUT / "block-tradeoff.png")
