#!/usr/bin/env bash
# build_cpu.sh — build llama.cpp on a machine without CUDA.
# Verified on Ubuntu 24.04, g++ 13.3, cmake 3.28, 4 vCPU, no GPU.
set -euo pipefail

SRC="${SRC:-$HOME/llama.cpp}"

if [ ! -d "$SRC/.git" ]; then
    git clone --depth 1 https://github.com/ggerganov/llama.cpp.git "$SRC"
fi

cd "$SRC"

# 1) GGML_CUDA=OFF   : no nvcc / CUDA headers required
# 2) GGML_NATIVE=ON  : -march=native, enable AVX2/FMA of this CPU
# 3) Release         : Debug builds run an order of magnitude slower
# 4) only build the two targets we need; skip server/examples
cmake -B build \
    -DGGML_CUDA=OFF \
    -DGGML_NATIVE=ON \
    -DCMAKE_BUILD_TYPE=Release

cmake --build build -j"$(nproc)" --target llama-cli llama-bench

echo
echo "binaries:"
ls -l build/bin/llama-cli build/bin/llama-bench
echo
"$SRC/build/bin/llama-cli" --version | head -3
