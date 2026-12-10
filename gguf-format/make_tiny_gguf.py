#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""make_tiny_gguf.py — 手写一个最小 GGUF v3，用于离线测试解析器。

结构：header -> metadata KV -> tensor info -> 对齐 -> tensor data
两个 F32 张量：token_embd.weight [4,2]、output_norm.weight [4]
"""
import pathlib
import struct

OUT = pathlib.Path("tiny.gguf")

# KV 类型
U32, F32, STR, ARR = 4, 6, 8, 9


def s(x: str) -> bytes:
    b = x.encode("utf-8")
    return struct.pack("<Q", len(b)) + b


def kv_str(key, val):
    return s(key) + struct.pack("<I", STR) + s(val)


def kv_u32(key, val):
    return s(key) + struct.pack("<I", U32) + struct.pack("<I", val)


def kv_f32(key, val):
    return s(key) + struct.pack("<I", F32) + struct.pack("<f", val)


def kv_str_arr(key, items):
    out = s(key) + struct.pack("<I", ARR)
    out += struct.pack("<I", STR)  # 元素类型
    out += struct.pack("<Q", len(items))
    for it in items:
        out += s(it)
    return out


# ggml 类型
T_F32 = 0

metas = b"".join([
    kv_str("general.architecture", "tiny"),
    kv_str("general.name", "tiny-gguf-demo"),
    kv_u32("general.quantization_version", 2),
    kv_u32("tiny.block_count", 1),
    kv_f32("tiny.demo_scale", 0.5),
    kv_str_arr("tokenizer.ggml.tokens", ["<unk>", "你", "好", "world", "</s>"]),
])
kv_count = 6

# tensor info: name, n_dims, dims, type, offset
tensors = [
    ("token_embd.weight", [4, 2], T_F32, 0),
    ("output_norm.weight", [4], T_F32, 32),  # 4*2*4=32 字节之后
]
header = b"GGUF" + struct.pack("<I", 3) + struct.pack("<Q", len(tensors)) + struct.pack("<Q", kv_count)

info = b""
for name, dims, ttype, off in tensors:
    info += s(name)
    info += struct.pack("<I", len(dims))
    for d in dims:
        info += struct.pack("<Q", d)
    info += struct.pack("<I", ttype)
    info += struct.pack("<Q", off)

body = header + metas + info
pad = (32 - len(body) % 32) % 32
body += b"\x00" * pad
assert len(body) % 32 == 0

import math
# 张量数据：token_embd 8 个 float，output_norm 4 个 float
data = struct.pack("<8f", *[i * 0.25 for i in range(8)])
data += struct.pack("<4f", *[1.0, 1.0, 1.0, 1.0])
body += data
OUT.write_bytes(body)
print(f"wrote {OUT} ({len(body)} bytes, data_offset={len(body)-len(data)})")
