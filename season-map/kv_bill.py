#!/usr/bin/env python3
"""kv_bill.py — 推理内存四块账速算器（第二季导览篇配套，无依赖）

用法示例：
    python3 kv_bill.py --weights 463 --ctx 32768 --kv-kb 12
"""
import argparse


def main():
    ap = argparse.ArgumentParser(description="推理内存四块账速算（单位统一 MiB）")
    ap.add_argument("--weights", type=float, default=463,
                    help="常驻权重页，MiB（mmap 按需加载；通常比文件小几 MiB）")
    ap.add_argument("--ctx", type=int, default=32768,
                    help="上下文长度（llama.cpp 的 -c），token 数")
    ap.add_argument("--kv-kb", type=float, default=12,
                    help="每 token 的 KV 字节数，KB（fp16、GQA 之后；0.5B 为 12）")
    ap.add_argument("--compute", type=float, default=69,
                    help="ggml 计算缓冲，MiB（实测值）")
    ap.add_argument("--runtime", type=float, default=42,
                    help="tokenizer/输出/分配器等运行时开销，MiB（实测值）")
    a = ap.parse_args()

    kv = a.kv_kb * a.ctx / 1024
    total = a.weights + kv + a.compute + a.runtime
    print(f"weights        {a.weights:6.0f} MiB")
    print(f"kv cache       {kv:6.0f} MiB   ({a.kv_kb:g} KB/token x {a.ctx} tokens)")
    print(f"compute + rt   {a.compute + a.runtime:6.0f} MiB   ({a.compute:g} compute + {a.runtime:g} runtime)")
    print(f"total          {total:6.0f} MiB")
    print(f"+1K ctx        {a.kv_kb:6.1f} MiB   (KV only)")


if __name__ == "__main__":
    main()
