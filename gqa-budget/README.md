# gqa-budget：GQA / MQA 的 KV 账单与读带宽实测

配套第二季 Day30 次条2《面试深挖｜14 个 Q 头只留 2 组 KV：GQA 省的 7 倍到底省在哪》。

环境：Ubuntu 24.04，g++ 13.3.0，4 vCPU，3.8GB 内存，无 GPU。模型几何取自 Qwen2.5-0.5B（24 层、14 Q 头、2 KV 头、头维度 64）。

## gqa_budget.cpp：四种头数结构的 KV 账单

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror gqa_budget.cpp -o gqa_budget
./gqa_budget
```

本机真实输出：

```text
MHA (14 KV heads): 86016 B/token (84.0 KiB)
  ctx=32K x 84 KB/token          2688.0 MiB   (x5.73 of weights)
GQA (4 KV heads): 24576 B/token (24.0 KiB)
  ctx=32K x 24 KB/token           768.0 MiB   (x1.64 of weights)
GQA (2 KV heads, qwen2.5): 12288 B/token (12.0 KiB)
  ctx=32K x 12 KB/token           384.0 MiB   (x0.82 of weights)
MQA (1 KV head): 6144 B/token (6.0 KiB)
  ctx=32K x 6 KB/token            192.0 MiB   (x0.41 of weights)
```

## gqa_bench.cpp：decode 每步读历史 KV 的实测

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror gqa_bench.cpp -o gqa_bench
./gqa_bench
```

本机真实输出（ctx=2048、fp16、20 轮取最好）：

```text
kv_heads=14  bytes=168.0 MiB  best=41.40 ms/step  read=4.3 GB/s
kv_heads= 4  bytes= 48.0 MiB  best=11.33 ms/step  read=4.4 GB/s
kv_heads= 2  bytes= 24.0 MiB  best= 5.56 ms/step  read=4.5 GB/s
kv_heads= 1  bytes= 12.0 MiB  best= 2.72 ms/step  read=4.6 GB/s
```

## 关键点

- KV 单价 = 2 × 层数 × KV 头数 × 头维度 × 2 字节；Q 头数（14）不参与。
- 14 组 KV 是 2 组的 7 倍容量；实测读时间 7.4 倍（5% 是块循环/缓存效应）。
- 读带宽恒定 4.3–4.6 GB/s（标量下限），时间 ∝ KV 字节数 ∝ KV 头数。
- 推理速度不会快 7 倍：decode 每步还要读全部权重（约 19GB/s、25ms 量级），Amdahl。
- GQA 是训练时定死的结构，不是推理端开关；读取配置：`llama-cli -v | grep -E "head_count|n_gqa"`。
