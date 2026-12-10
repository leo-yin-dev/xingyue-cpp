# quant-error — 量化块解剖与误差实测（Day33 配套代码）

对应公众号「行樾」第二季第 5 讲：把 Qwen2.5-0.5B 从 Q8_0 重新量化成 Q4_0 / Q5_0 / Q4_K_M，在真实权重上量 SQNR、余弦相似度和逐块 RMSE；五种反量化的实现与 gguf-py 逐值核对过。

## 文件

| 文件 | 说明 |
| --- | --- |
| `quant_err.cpp` | 读两个 GGUF、反量化同一 tensor、算 MSE/RMSE/max/cos/SQNR；`--blocks 256` 逐块统计，`--blocks-csv` 导出，`--speed` 测反量化速度，`--dump` 导出数值用于核对 |
| `gen_quant_err.py` | 用逐块 CSV 画 RMSE 分布直方图（PIL，本地生成） |
| `block_dump.py` | 用 gguf-py 解码真实 Q4_0 首块（scale、nibble 顺序、逐权重误差），教学/核对用 |
| `q4k_blocks.csv` / `q6k_blocks.csv` | 17,024 个 256 块的逐块 RMSE 原始数据（图的数据源） |
| `quant-rmse-dist.png` | 误差分布图成品 |

## 准备模型（llama.cpp）

```bash
llama-quantize --allow-requantize q8.gguf out-q4_0.gguf Q4_0
llama-quantize --allow-requantize q8.gguf out-q5_0.gguf Q5_0
llama-quantize --allow-requantize q8.gguf out-q4km.gguf Q4_K_M
```

## 编译与运行

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror quant_err.cpp -o quant_err

# 全张量误差（参考 = Q8_0 反量化）
./quant_err q8.gguf out-q4_0.gguf blk.3.ffn_down.weight --n 4358144
# → n=4358144  mse=1.4276e-07  rmse=3.7783e-04  max=1.8644e-02  cos=0.996486  sqnr=21.53 dB

# 逐块分布（17,024 个 256 块）
./quant_err q8.gguf out-q4km.gguf blk.3.ffn_down.weight \
    --n 4358144 --blocks 256 --blocks-csv blocks.csv
# → per-256 block rmse: min=1.2725e-04 p50=3.0535e-04 p95=3.6207e-04
#   max=3.0594e-03 (worst block #1186)

# 反量化速度
./quant_err q8.gguf out-q4_0.gguf blk.3.ffn_down.weight --n 4194304 --speed
# → dequant: 0.76 ns/weight, 0.74 GB/s (Q4_0, 4194304 weights x 5)
```

## 实测结果（Qwen2.5-0.5B，参考 = Q8_0）

误差（blk.3.ffn_down 全量 4,358,144 权重，Q6_K 为 blk.0）：

| 格式 | bit/权重 | RMSE | max | cos | SQNR |
| --- | --- | --- | --- | --- | --- |
| Q4_0 | 4.5 | 3.78e-4 | 1.86e-2 | 0.996486 | 21.53 dB |
| Q5_0 | 5.5 | 1.90e-4 | 1.47e-2 | 0.999109 | 27.49 dB |
| Q4_K | 4.5 | 3.10e-4 | 1.69e-2 | 0.997638 | 23.26 dB |
| Q6_K | 6.6 | 2.40e-4 | 7.87e-3 | 0.999818 | 34.38 dB |

逐块 RMSE（256 权重/块）：Q4_K min 1.2725e-04 / p50 3.0535e-04 / p95 3.6207e-04 / max 3.0594e-03（块 #1186）；Q6_K max 1.1973e-03（块 #5966）。最坏块 #1186 的块内 max|w| = 2.841，是全张量第 1（中位块 0.0127 的 224 倍）——长尾由离群权重制造。

反量化速度（标量，4M 权重 ×5）：Q4_0 0.76 ns/w（0.74 GB/s）、Q4_K 0.89、Q8_0 1.13、Q5_0 1.31、Q6_K 1.34。

## 两个踩坑记录

1. **Q4_0 的 scale 可能是负数**：ggml 量化器用 `d = max/−8`（max 为块内绝对值最大的权重，带符号），负号是设计而非 bug；反量化 `q×d` 自然恢复符号。
2. **K-quant 要求最内维是 256 的倍数**：`output.weight`（896 宽）强制 Q4_K 会报 `invalid size 9576 for type q4_K`；`attn_v`（896 宽）同理，官方 Q4_K_M 的 13 个 Q8_0 = output.weight + 12 层 attn_v。

## 正确性验证

`block_dump.py`（gguf-py）与 `quant_err --dump` 对同一张量前 8 个值逐位对比，Q4_0/Q5_0/Q4_K/Q6_K 四种格式全部一致到小数点后 7 位。改代码后先跑这个对比，再相信任何统计。
