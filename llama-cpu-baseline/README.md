# llama-cpu-baseline：无 GPU、4 核 CPU 上的 Qwen 推理基线

配套第二季 Day29 主条《没有显卡，Qwen 怎么在 4 核 CPU 上跑起来？llama.cpp 的 mmap、量化与线程账本》。

环境：Ubuntu 24.04，4 vCPU（无超线程），3.8GB 内存，无 GPU；llama.cpp 1.1.1-dev（build 7de1119）；模型 Qwen2.5-0.5B-Instruct Q4_K_M（469MB）。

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

## bench_threads.py / llama-bench：1/2/4/8 线程

```bash
python3 bench_threads.py \
  --bin ~/llama.cpp/build/bin/llama-bench \
  --model ~/models/qwen2.5-0.5b-instruct-q4_k_m.gguf \
  --threads 1,2,4,8 --reps 3
```

两轮完整扫描的真实输出（第一轮一行一个配置，第二轮直接 `llama-bench -o md`，± 为标准差）：

```text
| threads | pp512 t/s (run1 / run2) | tg128 t/s (run1 / run2) |
| ------- | ----------------------- | ----------------------- |
| 1       | 32.86 / 54.45 ± 6.97   | 16.18 / 18.31 ± 0.34    |
| 2       | 114.76 / 100.93 ± 1.52 | 33.56 / 28.53 ± 0.67    |
| 4       | 145.43 / 134.12 ± 2.07 | 43.28 / 37.82 ± 1.24    |
| 8       | 140.79 / 129.91 ± 2.45 | 3.03 / 3.25 ± 0.03      |

build: 7de1119 (1)
```

同一频率（1392MHz）下 4/8 线程交替复测：4 线程 tg 42.25 / 39.05 t/s，8 线程 tg 2.92 / 3.12 t/s。8 线程崩掉不是降频，是 4 个物理核上的自旋屏障在互相抢。两轮之间 1 线程预填充差 66%，这是虚拟机共享宿主机时间片的噪声；"4 线程 tg 38–43、8 线程崩到 3" 两轮都成立。

## 模型元数据（llama-cli -v）

```text
llama_model_loader: loaded meta data with 26 key-value pairs
                    and 291 tensors (version GGUF V3 (latest))
llama_model_loader: - type  f32:  121 tensors
llama_model_loader: - type q5_0:  133 tensors
llama_model_loader: - type q8_0:   13 tensors
llama_model_loader: - type q4_K:   12 tensors
llama_model_loader: - type q6_K:   12 tensors
print_info: file type   = Q4_K - Medium
print_info: file size   = 462.96 MiB (6.16 BPW)
print_info: model params          = 630.17 M
sched_reserve:        CPU compute buffer size =    69.27 MiB
```

qwen2 架构：24 层、隐层 896、FFN 4864、14 头 / 2 KV 头（GQA 7:1）、上下文长度 32768。KV 每 token 24×2×64×2×2 = 12KB；默认 n_ctx=32768 时 KV Cache 约 384MiB。

## run_qwen.py：单轮问答

```bash
python3 run_qwen.py \
  --bin ~/llama.cpp/build/bin/llama-cli \
  --model ~/models/qwen2.5-0.5b-instruct-q4_k_m.gguf \
  --threads 4 --prompt "用一句话说明 TCP 和 UDP 的区别。"
```

本机真实输出（节选，回答在 64 token 处被截断）：

```text
TCP（传输控制协议）和UDP（用户数据报协议）是两种不同的网络传输协议……
[ Prompt: 132.2 t/s | Generation: 40.4 t/s ]
```

## mem_profile.sh：RSS 与缺页

```bash
bash mem_profile.sh
```

本机热缓存单轮的真实输出：

```text
User time (seconds): 8.39
System time (seconds): 0.81
Elapsed (wall clock) time (h:mm:ss or m:ss): 0:03.46
Maximum resident set size (kbytes): 981476
Major (requiring I/O) page faults: 0
Minor (reclaiming a frame) page faults: 133941
Voluntary context switches: 483
Involuntary context switches: 492
File system inputs: 0
```

清页缓存后同一命令测到过 10.3 秒（早前一次冷缓存运行 wall 6.29s、RSS 981484KB、缺页 133983）。

## 关键点

- mmap 不会一次性读入 469MB，13.4 万次 minor page fault 是按需加载的账单；热缓存 major fault = 0、File system inputs = 0。
- RSS 981MB = 模型页 463MiB + KV Cache（默认 32K 上下文约 384MiB）+ 计算缓冲 69MiB + 词表与运行时。
- decode 每 token 读一遍权重：38–43 t/s × 463MiB ≈ 18–21GB/s，已接近这台 4 核虚拟机的内存带宽上限。
- 4 线程是甜点；超过物理核（8 线程）decode 从 38–43 t/s 崩到 3 t/s，预填充不受影响。
