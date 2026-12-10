# quant-speed：Q4_K_M 与 Q8_0 的大小、速度与反量化成本

配套第二季 Day29 次条2《Q4_K_M 比 Q8_0 小 27%，为什么生成速度只快 6%？》。

环境：Ubuntu 24.04，4 vCPU，3.8GB 内存，无 GPU；llama.cpp build 7de1119。模型为同一份 Qwen2.5-0.5B-Instruct 的两个量化版本。

## bench_q4_q8.sh：只换量化压同一条 prompt

```bash
bash bench_q4_q8.sh
# 默认 BENCH=~/llama.cpp/build/bin/llama-bench，MODELS=~/models，THREADS=4，REPS=3
```

本机文件大小与真实输出：

```text
qwen2.5-0.5b-instruct-q4_k_m.gguf   469M
qwen2.5-0.5b-instruct-q8_0.gguf     645M

Q4_K_M 4 threads: pp512 94.34 ± 13.37 t/s, tg128 39.68 ± 4.35 t/s
Q8_0   4 threads: pp512 175.63 ± 12.34 t/s, tg128 37.50 ± 0.28 t/s
```

## 张量构成与 BPW：27% 差额的出处

`llama-cli -v` 加载日志（Q4_K_M）：

```text
llama_model_loader: loaded meta data with 26 key-value pairs
                    and 291 tensors (version GGUF V3 (latest))
llama_model_loader: - type  f32:  121 tensors
llama_model_loader: - type q5_0:  133 tensors
llama_model_loader: - type q8_0:   13 tensors
llama_model_loader: - type q4_K:   12 tensors
llama_model_loader: - type q6_K:   12 tensors
print_info: file size   = 462.96 MiB (6.16 BPW)
print_info: model params          = 630.17 M
```

Q8_0：

```text
llama_model_loader: - type  f32:  121 tensors
llama_model_loader: - type q8_0:  170 tensors
```

Q4_K_M 名字里的 4 只是主体风格：291 个张量里 q4_K 只有 12 个，133 个 q5_0、12 个 q6_K、13 个 q8_0、121 个 f32，平均 6.16 bit/权重。Q8_0 全为 q8_0 张量，按 645MiB 反推约 8.6 bit/权重。6.16 : 8.6 ≈ 0.72，正好对上文件小 27%——"Q4 比 Q8 小一半"是错觉。

同一配置多轮会波动（这台虚拟机共享宿主机资源），Q4 的 pp512 在别的轮次测到过 134–145 t/s；decode 稳定在 38–43 t/s 区间。结论不变：文件小 27%，decode 只快 6%，预填充反而 Q8 快 86%。

## dequant_cost.cpp：反量化微基准

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror dequant_cost.cpp -o dequant_cost
./dequant_cost
```

本机真实输出（100 万个 32 权重块，简化 Q4_0/Q8_0 格式）：

```text
q4: 385.61 ms, 1.44 ns/weight, 0.39 GB/s
    mse=2.19e-05, cos=0.995617
q8: 471.39 ms, 1.76 ns/weight, 0.61 GB/s
    mse=7.15e-08, cos=0.999986
q4/q8 time ratio: 0.82
```

注意：这是朴素标量循环，测的是解包指令成本；真实推理里 ggml 把反量化与矩阵乘融合、用 SIMD 处理整块，不能把这个微基准当端到端速度。

## 关键点

- 量化省的是内存和带宽，不是等比例的加速；小模型上固定开销（15.2 万词表 logits、KV、每 token 同步）占比更大。
- Q4_K_M 是混合量化（部分张量 Q6_K），文件只比 Q8 小 27%，不是理论上的 47%。
- Q8 预填充更快：int8×scale 的反量化比 Q4_K 的 super-block 解包简单，计算密集时更占优。
- Q4 的量化误差比 Q8 大两个数量级（MSE 2.19e-5 对 7.15e-8）。
