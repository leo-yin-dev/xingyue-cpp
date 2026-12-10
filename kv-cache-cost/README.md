# kv-cache-cost：用 RSS 斜率量出 KV Cache 的单价

配套第二季 Day30 主条《2K 上下文占 24MB，32K 就要 384MB：KV Cache 的 12KB 单价是怎么算出来的》。

环境：Ubuntu 24.04，4 vCPU，3.8GB 内存，无 GPU；llama.cpp 1.1.1-dev（build 7de1119）；模型 Qwen2.5-0.5B-Instruct Q4_K_M（469MB）。

## kv_rss_sweep.sh：一条命令量出 12KB/token

```bash
bash kv_rss_sweep.sh
# 默认 BIN=~/llama.cpp/build/bin/llama-cli, MODEL=~/models/...q4_k_m.gguf
# CTX_LIST="512 2048 8192 16384 32768" 可在环境变量里改
```

本机真实输出（扫描两轮，同一档位两次差 <0.1%）：

```text
ctx=512     max_rss_kb=594596
ctx=2048    max_rss_kb=613016
ctx=8192    max_rss_kb=686592
ctx=16384   max_rss_kb=784932
ctx=32768   max_rss_kb=981700
```

相邻两行相减：

```text
512 -> 2048   : 18420 KB / 1536 = 11.99 KB/token
2048 -> 8192  : 73576 KB / 6144 = 11.98 KB/token
8192 -> 16384 : 98340 KB / 8192 = 12.00 KB/token
16384 -> 32768: 196768 KB / 16384 = 12.01 KB/token
```

## 单价公式（qwen2.5-0.5b 几何）

```text
2 (K/V) x 24 layers x 2 kv_heads x 64 head_dim x 2 bytes = 12288 B = 12 KiB
```

32,256 token（32768-512）x 12,288 B = 396,388,608 B = 387,098 KiB；实测 RSS 差 387,104 KiB，差 6 KiB。

## RSS 截距拆解（ctx=512 档）

```text
594,596 KB = 580.7 MiB
  = 模型权重页 463 MiB
  + CPU compute buffer 69.27 MiB
  + KV 512 x 12 KiB = 6 MiB
  + 词表/输出缓冲/tokenizer/运行时 ≈ 42 MiB
```

## 关键点

- KV Cache 随上下文严格线性：斜率 12.0 KB/token，四段区间误差 <0.2%。
- `-c` 是预分配：设了 32768 就整段占住 384MiB，与真实用了几 token 无关。
- 32K 上下文的 KV 是权重文件的 83%；并发槽位 `-np` 再线性叠加。
- 测量注意：`/usr/bin/time -v` 记峰值，必须串行跑；并发压测会把斜率盖掉。
