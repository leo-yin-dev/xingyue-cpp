#!/usr/bin/env bash
# bench_q4_q8.sh — same prompt/threads, only the quantization changes.
# Requires two GGUF files (469MB / 645MB for Qwen2.5-0.5B).
set -euo pipefail

BENCH="${BENCH:-$HOME/llama.cpp/build/bin/llama-bench}"
MODELS="${MODELS:-$HOME/models}"
Q4="${Q4:-$MODELS/qwen2.5-0.5b-instruct-q4_k_m.gguf}"
Q8="${Q8:-$MODELS/qwen2.5-0.5b-instruct-q8_0.gguf}"
THREADS="${THREADS:-4}"
REPS="${REPS:-3}"

for m in "$Q4" "$Q8"; do
    printf '%-52s %s\n' "$(basename "$m")" "$(du -h "$m" | cut -f1)"
done
echo

for m in "$Q4" "$Q8"; do
    echo "=== $(basename "$m") threads=$THREADS ==="
    "$BENCH" -m "$m" -p 512 -n 128 -t "$THREADS" -r "$REPS" 2>&1 |
        grep -E 'pp512|tg128'
done
