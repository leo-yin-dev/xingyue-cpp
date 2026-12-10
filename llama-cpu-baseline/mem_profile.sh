#!/usr/bin/env bash
# mem_profile.sh — one llama-cli run under /usr/bin/time, report file size,
# max RSS, page faults and elapsed time.
set -euo pipefail

MODEL="${MODEL:-$HOME/models/qwen2.5-0.5b-instruct-q4_k_m.gguf}"
BIN="${BIN:-$HOME/llama.cpp/build/bin/llama-cli}"
THREADS="${THREADS:-4}"
N_PREDICT="${N_PREDICT:-64}"

echo "model=$MODEL"
ls -lh "$MODEL" | awk '{print "file_size=" $5}'
echo "threads=$THREADS n_predict=$N_PREDICT"

/usr/bin/time -v "$BIN" -m "$MODEL" \
    -p "用一句话解释什么是 KV Cache。" \
    -n "$N_PREDICT" -t "$THREADS" --seed 42 --temp 0 \
    --no-display-prompt -st 2>&1 | grep -E \
    "Prompt:|Maximum resident set size|Elapsed \(wall clock\)|Minor \(reclaiming|Major \(requiring" || true
