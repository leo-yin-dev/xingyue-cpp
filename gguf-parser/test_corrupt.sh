#!/usr/bin/env bash
# 坏文件全家桶：防御式解析器给错误信息，裸解析器崩溃
set -u
MODEL=${1:?usage: ./test_corrupt.sh model.gguf}
DIR=./corrupt
mkdir -p "$DIR"
python3 make_corrupt.py "$MODEL" "$DIR" >/dev/null

echo "=== 正常文件：gguf_inspect ==="
./gguf_inspect "$MODEL"
echo "exit=$?"

for f in trunc-1mb bad-magic bad-count bad-len bad-offset; do
  echo
  echo "=== $f：gguf_inspect ==="
  ./gguf_inspect "$DIR/$f.gguf"
  echo "exit=$?"
  echo "=== $f：naive_parser（ASan）==="
  timeout 10 ./naive_parser "$DIR/$f.gguf" 2>&1 | tail -4
  echo "exit=${PIPESTATUS[0]}"
done
