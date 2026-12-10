#!/usr/bin/env python3
"""Benchmark llama.cpp decode/prompt speed across thread counts.

Usage:
  python3 bench_threads.py --bin ../llama.cpp/build/bin/llama-bench \
      --model ~/models/qwen2.5-0.5b-instruct-q4_k_m.gguf

Prints a markdown table: threads | pp512 t/s | tg128 t/s.
"""
import argparse
import re
import subprocess
import sys


def parse_llama_bench(text):
    """Extract {test: t_s} from llama-bench markdown output."""
    results = {}
    for line in text.splitlines():
        if not line.strip().startswith("|"):
            continue
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        test = None
        for cell in cells:
            if re.fullmatch(r"(pp|tg)\d+", cell):
                test = cell
                break
        if test is None:
            continue
        # t/s is the last numeric cell, possibly with a ± spread.
        for cell in reversed(cells):
            m = re.match(r"([\d.]+)(?:\s*±\s*[\d.]+)?\s*$", cell)
            if m and cell != test:
                results[test] = float(m.group(1))
                break
    return results


def run_one(bin_path, model, threads, prompt_tokens, gen_tokens, reps):
    cmd = [
        bin_path,
        "-m", model,
        "-p", str(prompt_tokens),
        "-n", str(gen_tokens),
        "-t", str(threads),
        "-r", str(reps),
    ]
    proc = subprocess.run(cmd, capture_output=True, text=True)
    if proc.returncode != 0:
        sys.stderr.write(proc.stdout + "\n" + proc.stderr)
        raise SystemExit(f"llama-bench failed for threads={threads}")
    return proc.stdout + proc.stderr


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bin", default="llama-bench")
    ap.add_argument("--model", required=True)
    ap.add_argument("--threads", default="1,2,4,8")
    ap.add_argument("--prompt-tokens", type=int, default=512)
    ap.add_argument("--gen-tokens", type=int, default=128)
    ap.add_argument("--reps", type=int, default=3)
    args = ap.parse_args()

    thread_list = [int(t) for t in args.threads.split(",") if t.strip()]
    pp_key = f"pp{args.prompt_tokens}"
    tg_key = f"tg{args.gen_tokens}"

    rows = []
    for t in thread_list:
        out = run_one(args.bin, args.model, t, args.prompt_tokens,
                      args.gen_tokens, args.reps)
        r = parse_llama_bench(out)
        if pp_key not in r or tg_key not in r:
            sys.stderr.write(out)
            raise SystemExit(f"could not parse results for threads={t}")
        rows.append((t, r[pp_key], r[tg_key]))
        print(f"threads={t}: {pp_key}={r[pp_key]:.2f} t/s, "
              f"{tg_key}={r[tg_key]:.2f} t/s", file=sys.stderr)

    print()
    print(f"| threads | {pp_key} t/s | {tg_key} t/s |")
    print("| --- | --- | --- |")
    for t, pp, tg in rows:
        print(f"| {t} | {pp:.2f} | {tg:.2f} |")


if __name__ == "__main__":
    main()
