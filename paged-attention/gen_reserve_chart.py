#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""预留 vs 实际：64 条序列、1024 上限，连续预留的浪费面积 vs 分页块表。"""
import csv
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
RED = (248, 113, 113)


def font(size, bold=False):
    return ImageFont.truetype(FONT_PATH, size, index=2 if bold else 0)


def mono(size):
    return ImageFont.truetype(MONO_PATH, size, index=1)


steps, cr, cu, pr, pu = [], [], [], [], []
with open(str(pathlib.Path(__file__).resolve().parent / "uniform.csv")) as f:
    for row in csv.DictReader(f):
        steps.append(int(row["step"]))
        cr.append(int(row["contig_reserved"]))
        cu.append(int(row["contig_used"]))
        pr.append(int(row["paged_reserved"]))
        pu.append(int(row["paged_used"]))

W, H = 1080, 720
im = Image.new("RGB", (W, H), BG)
d = ImageDraw.Draw(im)
for x in range(0, W, 48):
    d.line([(x, 0), (x, H)], fill=(12, 17, 29))
for y in range(0, H, 48):
    d.line([(0, y), (W, y)], fill=(12, 17, 29))
d.rectangle([0, 0, W, 4], fill=CYAN)

d.text((56, 34), "SEASON 2 · LECTURE 6", font=mono(20), fill=CYAN)
d.text((56, 64), "预留 47,104 槽，实际峰值 16,752", font=font(40, bold=True), fill=WHITE)
d.text((56, 118), "64 条序列 · 长度 100–1000 · 上限 1024/条 · 块 16 · 每步每条写 1 token", font=font(18), fill=GRAY)

L, R, T, B = 96, W - 60, 178, H - 186
d.rectangle([L, T, R, B], fill=PANEL, outline=(40, 56, 80))

xmax = max(steps)
ymax = 50000


def X(s):
    return L + (R - L) * s / xmax


def Y(v):
    return B - (B - T) * v / ymax


for tick in range(0, 50001, 10000):
    y = Y(tick)
    d.line([(L, y), (R, y)], fill=GRID)
    d.text((L - 10, y), f"{tick//1000}k", font=font(14), fill=GRAY, anchor="rm")
for tick in range(0, 1300, 200):
    x = X(tick)
    d.line([(x, T), (x, B)], fill=GRID)
    d.text((x, B + 8), str(tick), font=font(14), fill=GRAY, anchor="ma")
d.text(((L + R) / 2, B + 30), "步（每步 64 条活跃序列各写 1 个 token）", font=font(15), fill=GRAY, anchor="ma")
d.text((L, T - 24), "KV 槽位（token 数）", font=font(15), fill=GRAY, anchor="lm")

# 连续预留的浪费面积：reserved 与 used 之间
overlay = Image.new("RGBA", (W, H), (0, 0, 0, 0))
od = ImageDraw.Draw(overlay)
pts = []
for s, r, u in zip(steps, cr, cu):
    pts.append((X(s), Y(r)))
for s, r, u in reversed(list(zip(steps, cr, cu))):
    pts.append((X(s), Y(u)))
od.polygon(pts, fill=AMBER + (46,))
im.paste(Image.alpha_composite(im.convert("RGBA"), overlay).convert("RGB"), (0, 0))
d = ImageDraw.Draw(im)
d.rectangle([L, T, R, B], outline=(40, 56, 80))


def line(xs, ys, color, width, dash=False):
    prev = None
    for i, (s, v) in enumerate(zip(xs, ys)):
        p = (X(s), Y(v))
        if prev is not None:
            if dash and i % 2 == 0:
                prev = p
                continue
            d.line([prev, p], fill=color, width=width)
        prev = p


line(steps, cu, (255, 255, 255), 3)
line(steps, cr, AMBER, 3)
line(steps[:len(pu)], pu, CYAN, 3)
line(steps[:len(pr)], pr, CYAN, 1)

# 图例
d.rounded_rectangle([R - 360, T + 12, R - 288, T + 152], radius=8, fill=(10, 15, 26), outline=(40, 56, 80))
d.line([(R - 348, T + 30), (R - 318, T + 30)], fill=AMBER, width=3)
d.text((R - 310, T + 20), "连续预留", font=font(14), fill=WHITE)
d.line([(R - 348, T + 60), (R - 318, T + 60)], fill=(255, 255, 255), width=3)
d.text((R - 310, T + 50), "连续实际使用", font=font(14), fill=WHITE)
d.line([(R - 348, T + 90), (R - 318, T + 90)], fill=CYAN, width=3)
d.text((R - 310, T + 80), "分页实际使用", font=font(14), fill=WHITE)
d.line([(R - 348, T + 120), (R - 318, T + 120)], fill=CYAN, width=1)
d.text((R - 310, T + 110), "分页预留（贴住使用）", font=font(14), fill=WHITE)

# 浪费率大字
d.rounded_rectangle([R - 268, T + 164, R - 12, T + 248], radius=10, fill=(10, 15, 26), outline=(40, 56, 80))
d.text((R - 252, T + 172), "预留浪费", font=font(15), fill=GRAY)
d.text((R - 252, T + 192), "64.4%", font=font(34, bold=True), fill=AMBER)
d.text((R - 118, T + 172), "分页浪费", font=font(15), fill=GRAY)
d.text((R - 118, T + 192), "1.7%", font=font(34, bold=True), fill=CYAN)

notes = [
    ("浪费去哪了", "预留按最坏情况 1024 整段占位，实际平均只用 100–1000；未用的槽位别的请求也借不走"),
    ("分页的代价（下讲展开）", "按块借还后容量基本贴合真实用量，但按块 gather 读取：读带宽 9.8 → 6.3 GB/s，步数 1213 → 993"),
]
y = H - 122
for title, sub in notes:
    d.rounded_rectangle([56, y, W - 56, y + 42], radius=8, fill=PANEL, outline=(30, 44, 66))
    d.text((72, y + 4), title, font=font(16, bold=True), fill=WHITE)
    d.text((72, y + 24), sub, font=font(14), fill=GRAY)
    y += 50

im.save(OUT / "reserve-waste.png")
print("saved", OUT / "reserve-waste.png")
