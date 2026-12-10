#!/usr/bin/env bash
# kv_rss_sweep.sh — 用 -c 扫上下文长度，量 KV Cache 的"单价"
# 用法: bash kv_rss_sweep.sh
# 输出: ctx 与峰值 RSS 一行一组，相邻两行相减即 KV 增长量
set -u
BIN=${BIN:-$HOME/llama.cpp/build/bin/llama-cli}
MODEL=${MODEL:-$HOME/models/qwen2.5-0.5b-instruct-q4_k_m.gguf}
THREADS=${THREADS:-4}
CTX_LIST=${CTX_LIST:-"512 2048 8192 16384 32768"}

echo "bin=$BIN"
echo "model=$MODEL"
echo "threads=$THREADS ctx_list=$CTX_LIST"

for C in $CTX_LIST; do
  /usr/bin/time -v "$BIN" -m "$MODEL" -p "1+1=" -n 8 -t "$THREADS" \
    --temp 0 --no-display-prompt -st -c "$C" 2>&1 | \
    awk -v c="$C" '/Maximum resident/ {printf "ctx=%-6s max_rss_kb=%s\n", c, $NF}'
done
