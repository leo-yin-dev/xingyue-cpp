#!/usr/bin/env python3
"""Run one Qwen prompt on the CPU and report prompt/decode speed.

Usage:
  python3 run_qwen.py --bin ../llama.cpp/build/bin/llama-cli \
      --model ~/models/qwen2.5-0.5b-instruct-q4_k_m.gguf --threads 4
"""
import argparse
import re
import subprocess
import sys


def parse_perf(text):
    """Parse both output styles:
    new:  [ Prompt: 119.4 t/s | Generation: 36.7 t/s ]
    old:  ... ( 1.99 ms per token, 503.62 tokens per second)
    """
    m = re.search(r"Prompt:\s*([\d.]+)\s*t/s\s*\|\s*Generation:\s*([\d.]+)\s*t/s", text)
    if m:
        return [float(m.group(1)), float(m.group(2))]
    speeds = re.findall(r"([\d.]+)\s+tokens per second", text)
    return [float(s) for s in speeds]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bin", default="llama-cli")
    ap.add_argument("--model", required=True)
    ap.add_argument("--threads", type=int, default=4)
    ap.add_argument("--n-predict", type=int, default=128)
    ap.add_argument("--prompt", default="用三句话解释什么是 TCP 粘包。")
    args = ap.parse_args()

    cmd = [
        args.bin,
        "-m", args.model,
        "-p", args.prompt,
        "-n", str(args.n_predict),
        "-t", str(args.threads),
        "--seed", "42",
        "--temp", "0",
        "--no-display-prompt",
        "-st",
    ]
    proc = subprocess.run(cmd, capture_output=True, text=True)
    text = proc.stdout + "\n" + proc.stderr
    if proc.returncode != 0:
        sys.stderr.write(text)
        raise SystemExit("llama-cli failed")

    print("===== answer =====")
    print(proc.stdout.strip())
    speeds = parse_perf(text)
    print("===== speed =====")
    if len(speeds) >= 2:
        print(f"prompt eval: {speeds[0]:.2f} t/s")
        print(f"decode:      {speeds[1]:.2f} t/s")
    else:
        for line in text.splitlines():
            if "tokens per second" in line:
                print(line.strip())


if __name__ == "__main__":
    main()
