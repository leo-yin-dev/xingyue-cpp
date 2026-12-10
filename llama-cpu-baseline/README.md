# llama-cpu-baseline：无 GPU、4 核 CPU 上的 Qwen 推理基线

配套第二季 Day29 主条《没有显卡，Qwen 怎么在 4 核 CPU 上跑起来？llama.cpp 的 mmap、量化与线程账本》。

环境：Ubuntu 24.04，4 vCPU，3.8GB 内存，无 GPU；llama.cpp build 7de1119；模型 Qwen2.5-0.5B-Instruct Q4_K_M（469MB）。

## 准备

```bash
# 模型（hf-mirror）
mkdir -p ~/models && cd ~/models
curl -L -o qwen2.5-0.5b-instruct-q4_k_m.gguf \
  https://hf-mirror.com/Qwen/Qwen2.5-0.5B-Instruct-GGUF/resolve/main/qwen2.5-0.5b-instruct-q4_k_m.gguf

# llama.cpp（CPU 后端）
git clone --depth 1 https://github.com/ggerganov/llama.cpp.git ~/llama.cpp
cmake -S ~/llama.cpp -B ~/llama.cpp/build \
  -DGGML_CUDA=OFF -DGGML_NATIVE=ON -DCMAKE_BUILD_TYPE=Release
cmake --build ~/llama.cpp/build -j"$(nproc)" --target llama-cli llama-bench
```

## bench_threads.py：1/2/4/8 线程

```bash
python3 bench_threads.py \
  --bin ~/llama.cpp/build/bin/llama-bench \
  --model ~/models/qwen2.5-0.5b-instruct-q4_k_m.gguf \
  --threads 1,2,4,8 --reps 3
```

本机真实输出：

```text
| threads | pp512 t/s | tg128 t/s |
| --- | --- | --- |
| 1 | 32.86 | 16.18 |
| 2 | 114.76 | 33.56 |
| 4 | 145.43 | 43.28 |
| 8 | 140.79 | 3.03 |
```

同一频率（1392MHz）下 4/8 线程交替复测：4 线程 tg 42.25 / 39.05 t/s，8 线程 tg 2.92 / 3.12 t/s。8 线程崩掉不是降频，是 4 个物理核上的自旋屏障在互相抢。

## run_qwen.py：单轮问答

```bash
python3 run_qwen.py \
  --bin ~/llama.cpp/build/bin/llama-cli \
  --model ~/models/qwen2.5-0.5b-instruct-q4_k_m.gguf \
  --threads 4 --prompt "用一句话说明 TCP 和 UDP 的区别。"
```

本机真实输出（节选）：

```text
[ Prompt: 132.9 t/s | Generation: 41.3 t/s ]
```

## mem_profile.sh：RSS 与缺页

```bash
bash mem_profile.sh
```

本机真实输出：

```text
file_size=469M
Elapsed (wall clock) time: 0:06.29
Maximum resident set size (kbytes): 981484
Minor (reclaiming a frame) page faults: 133983
```

## 关键点

- mmap 不会一次性读入 469MB，13.4 万次 minor page fault 是按需加载的账单；RSS 981MB 包含运行时和 KV，不等于模型文件大小。
- decode 每 token 读一遍权重：43 t/s × 469MB ≈ 20GB/s，已接近这台 4 核虚拟机的内存带宽上限。
- 4 线程是甜点；超过物理核（8 线程）decode 从 43 t/s 崩到 3 t/s，预填充不受影响。
