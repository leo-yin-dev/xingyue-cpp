#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""误差分布图：Q4_K / Q6_K 在真实 ffn_down 上每个 256 权重块的 RMSE。"""
import csv
import math
import pathlib

from PIL import Image, ImageDraw, ImageFont

FONT_PATH = "/System/Library/Fonts/Hiragino Sans GB.ttc"
MONO_PATH = "/System/Library/Fonts/Menlo.ttc"
OUT = pathlib.Path(__file__).resolve().parent
OUT.mkdir(parents=True, exist_ok=True)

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


def load(path):
    xs = []
    with open(path) as f:
        for row in csv.reader(f):
            if len(row) == 2:
                xs.append(float(row[1]))
    return xs


q4k = load("/tmp/season2/quant-error/q4k_blocks.csv")
q6k = load("/tmp/season2/quant-error/q6k_blocks.csv")

W, H = 1080, 700
im = Image.new("RGB", (W, H), BG)
d = ImageDraw.Draw(im)
for x in range(0, W, 48):
    d.line([(x, 0), (x, H)], fill=(12, 17, 29))
for y in range(0, H, 48):
    d.line([(0, y), (W, y)], fill=(12, 17, 29))
d.rectangle([0, 0, W, 4], fill=CYAN)

d.text((56, 34), "SEASON 2 · LECTURE 5", font=mono(20), fill=CYAN)
d.text((56, 64), "每个 256 权重块的 RMSE 分布", font=font(40, bold=True), fill=WHITE)
d.text((56, 118), "真实 ffn_down · 4,358,144 权重 · 17,024 块 · 参考 = Q8_0 反量化", font=font(18), fill=GRAY)

L, R, T, B = 96, W - 60, 176, H - 158
d.rectangle([L, T, R, B], fill=PANEL, outline=(40, 56, 80))

bin_w = 2e-5
xmax = 1.2e-3
nbins = int(xmax / bin_w)


def hist(xs):
    h = [0] * nbins
    for v in xs:
        idx = int(v / bin_w)
        if idx >= nbins:
            idx = nbins - 1
        h[idx] += 1
    return h


h4 = hist(q4k)
h6 = hist(q6k)
logmax = math.log10(max(max(h4), max(h6)) + 1)


def x_of(v):
    return L + (R - L) * v / xmax


def y_of(c):
    return B - (B - T) * (math.log10(c + 1) / logmax)


# 网格
for tick in [0, 2e-4, 4e-4, 6e-4, 8e-4, 1e-3, 1.2e-3]:
    x = x_of(tick)
    d.line([(x, T), (x, B)], fill=GRID)
    d.text((x, B + 8), f"{tick*1e4:.0f}", font=font(15), fill=GRAY, anchor="ma")
d.text(((L + R) / 2, B + 32), "每块 RMSE（单位 1e-4，256 个权重一组）", font=font(16), fill=GRAY, anchor="ma")

for lv in [1, 10, 100, 1000]:
    if lv <= logmax and lv <= 10 ** logmax:
        y = y_of(lv)
        d.line([(L, y), (R, y)], fill=GRID)
        d.text((L - 10, y), str(lv), font=font(14), fill=GRAY, anchor="rm")
d.text((L, T - 24), "块数（对数刻度）", font=font(15), fill=GRAY, anchor="lm")

# 半透明直方柱（RGBA 叠加）
overlay = Image.new("RGBA", (W, H), (0, 0, 0, 0))
od = ImageDraw.Draw(overlay)


def draw_hist(h, color):
    for i, c in enumerate(h):
        if c == 0:
            continue
        x0 = x_of(i * bin_w)
        x1 = x_of((i + 1) * bin_w) - 1
        y0 = y_of(c)
        od.rectangle([x0, y0, x1, B], fill=color + (100,))


draw_hist(h4, AMBER)
draw_hist(h6, CYAN)
im.paste(Image.alpha_composite(im.convert("RGBA"), overlay).convert("RGB"), (0, 0))

# 重画边框（叠加后保住）
d = ImageDraw.Draw(im)
d.rectangle([L, T, R, B], outline=(40, 56, 80))

p50_4 = sorted(q4k)[len(q4k) // 2]
p50_6 = sorted(q6k)[len(q6k) // 2]
for v, color, label, dy in [
    (p50_4, AMBER, f"Q4_K p50 {p50_4*1e4:.2f}", 0),
    (p50_6, CYAN, f"Q6_K p50 {p50_6*1e4:.2f}", 24),
]:
    x = x_of(v)
    d.line([(x, T + 44), (x, B)], fill=color, width=2)
    d.text((x + 5, T + 46 + dy), label, font=font(15, bold=True), fill=color)

# 图例（最后画，盖住柱体）
d.rounded_rectangle([R - 240, T + 8, R - 10, T + 60], radius=8, fill=(10, 15, 26), outline=(40, 56, 80))
d.rectangle([R - 228, T + 18, R - 214, T + 32], fill=AMBER)
d.text((R - 206, T + 16), "Q4_K（blk.3.ffn_down）", font=font(14), fill=WHITE)
d.rectangle([R - 228, T + 38, R - 214, T + 52], fill=CYAN)
d.text((R - 206, T + 36), "Q6_K（blk.0.ffn_down）", font=font(14), fill=WHITE)

notes = [
    ("尾部比中位数可怕得多", "Q4_K 最坏块 #1186：RMSE 3.06e-3 ≈ p50 的 10 倍（落在最右溢出桶）；Q6_K 最坏块 #5966：1.20e-3 ≈ p50 的 5.6 倍"),
    ("两个分布几乎不重叠", "Q6_K 主峰（2.1e-4）整体落在 Q4_K 主峰（3.1e-4）左侧——多 1.5 个精度档，正好对应 6.6 vs 4.5 bit"),
]
y = H - 96
for title, sub in notes:
    d.rounded_rectangle([56, y, W - 56, y + 40], radius=8, fill=PANEL, outline=(30, 44, 66))
    d.text((72, y + 4), title, font=font(16, bold=True), fill=WHITE)
    d.text((72, y + 22), sub, font=font(14), fill=GRAY)
    y += 46

im.save(OUT / "quant-rmse-dist.png")
print("saved", OUT / "quant-rmse-dist.png")
