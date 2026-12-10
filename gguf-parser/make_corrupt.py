#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""从真实 GGUF 生成 5 个坏文件：截断/坏 magic/坏计数/坏长度/坏 offset。"""
import pathlib
import struct
import sys

src = pathlib.Path(sys.argv[1])
outdir = pathlib.Path(sys.argv[2])
outdir.mkdir(parents=True, exist_ok=True)
data = bytearray(src.read_bytes())


def emit(name, buf):
    p = outdir / name
    p.write_bytes(bytes(buf))
    print(f"{name}: {p.stat().st_size} bytes")


# 1) 截断到 1MB：数据区全丢，信息区也只留前 1MB
emit("trunc-1mb.gguf", data[:1_000_000])

# 2) 坏 magic：把 'GGUF' 改成 'XXXX'，其余完好
b = bytearray(data)
b[0:4] = b"XXXX"
emit("bad-magic.gguf", b)

# 3) 坏 tensor_count：写成 0xFFFFFFFF（40 亿条）
b = bytearray(data)
struct.pack_into("<Q", b, 8, 0xFFFFFFFF)
emit("bad-count.gguf", b)

# 4) 坏字符串长度：第一条 KV 的 key 长度写成 2^63-1
b = bytearray(data)
struct.pack_into("<Q", b, 24, (1 << 63) - 1)
emit("bad-len.gguf", b)

# 5) 坏 offset：把 output.weight 的 offset 改成 2^40（1TB）
SIZES = {0: 1, 1: 1, 2: 2, 3: 2, 4: 4, 5: 4, 6: 4, 7: 1, 10: 8, 11: 8, 12: 8}


def skip_value(buf, pos, t):
    if t == 8:
        n = struct.unpack_from("<Q", buf, pos)[0]
        return pos + 8 + n
    if t == 9:
        et, n = struct.unpack_from("<IQ", buf, pos)
        pos += 12
        if et == 8:
            for _ in range(n):
                l = struct.unpack_from("<Q", buf, pos)[0]
                pos += 8 + l
            return pos
        return pos + n * SIZES[et]
    return pos + SIZES[t]


nkv = struct.unpack_from("<Q", data, 16)[0]
pos = 24
for _ in range(nkv):
    kl = struct.unpack_from("<Q", data, pos)[0]
    pos += 8 + kl
    t = struct.unpack_from("<I", data, pos)[0]
    pos += 4
    pos = skip_value(data, pos, t)

b = None
for _ in range(100000):
    nl = struct.unpack_from("<Q", data, pos)[0]
    name = bytes(data[pos + 8:pos + 8 + nl]).decode("utf-8", "replace")
    pos += 8 + nl
    nd = struct.unpack_from("<I", data, pos)[0]
    pos += 4 + 8 * nd
    pos += 4  # type
    off_pos = pos
    off = struct.unpack_from("<Q", data, pos)[0]
    pos += 8
    if name == "output.weight":
        b = bytearray(data)
        struct.pack_into("<Q", b, off_pos, 1 << 40)
        print(f"output.weight offset field at byte {off_pos} (was {off})")
        break
if b is None:
    raise SystemExit("output.weight not found")
emit("bad-offset.gguf", b)
