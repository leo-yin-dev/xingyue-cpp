# gguf-format — 手写 GGUF 解析器（Day31 配套代码）

对应公众号「行樾」第二季第 3 讲：不依赖任何库，把 Qwen2.5-0.5B-Instruct Q4_K_M（469MB）的 GGUF 从字节层面拆开；并附一个 496 字节的最小 GGUF 生成器，用于离线验证解析器。

## 文件

| 文件 | 说明 |
| --- | --- |
| `gguf_dump.cpp` | 纯 C++17（mmap，无第三方库），解析 header、26 条 metadata、291 条 tensor 目录；带边界检查 |
| `make_tiny_gguf.py` | 手写二进制生成 496 字节的 GGUF v3（6 条 KV、2 个 F32 tensor、32 字节对齐） |
| `gen_gguf_layout.py` | 用真实数字画布局图（PIL，本地生成） |
| `gguf-layout.png` | 布局图成品（与公众号插图同源） |

## 编译与运行

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror gguf_dump.cpp -o gguf_dump

./gguf_dump model.gguf            # 概览：头部 + 元数据摘要 + tensor 统计
./gguf_dump model.gguf --meta     # 逐条列出全部 metadata KV
./gguf_dump model.gguf --all      # 逐条列出全部 291 条 tensor 目录
```

## 真实输出（Qwen2.5-0.5B-Instruct Q4_K_M，491,400,032 字节）

```text
== header ==
magic        : GGUF (0x46554747)
version      : 3
tensors      : 291
metadata_kv  : 26
file_size    : 491400032 bytes

== tensor info ==
info_end     : 5947741
data_start   : 5947744 (aligned to 32)
data_bytes   : 485452288
tensor bytes : 485452288
bounds check : OK

output.weight                    dims=[896,151936] type=Q8_0  offset=0 file_off=5947744 bytes=144643072
token_embd.weight                dims=[896,151936] type=Q5_0  offset=144643072 file_off=150590816 bytes=93592576
blk.0.attn_norm.weight           dims=[896] type=F32   offset=238235648 file_off=244183392 bytes=3584
blk.0.ffn_down.weight            dims=[4864,896] type=Q6_K  offset=238239232 file_off=244186976 bytes=3575040
...

== type summary ==
F32   : 121 tensors
Q5_0  : 133 tensors
Q8_0  : 13 tensors
Q4_K  : 12 tensors
Q6_K  : 12 tensors
```

26 条元数据之外的关键点：

- `info_end 5,947,741` → `data_start 5,947,744`：数据区按 32 字节对齐，补了 3 个填充字节；
- tensor 的 `offset` **相对 data section**，不是文件头；`file_off = data_start + offset`；
- `output.weight` 的 144,643,072 字节 = 896 × 151936 ÷ 32 × 34（Q8_0 每块 34 字节），与下一个 tensor 的 offset 精确衔接；
- 291 条 dims 累乘 = 630,167,424 个参数；485,452,288 × 8 ÷ 630,167,424 = 6.163 bit/参数。

## 首块 Q8_0 的手工解码

data 区第一块在文件偏移 5,947,744（0x5AC160）：

```text
005ac160: 430d e07f 1e00 acf7 fcc3 59eb ebd2 2f03
```

- 前 2 字节 `43 0d`（小端 0x0d43）= fp16 scale **0.00032115**；
- 后 32 字节 int8：`-32 127 30 0 -84 -9 -4 -61 89 -21 ...`；
- 权重 = q × scale，前 8 个还原：`-0.010277 0.040786 0.009634 0.000000 -0.026977 -0.002890 -0.001285 -0.019590`。

## 最小 GGUF 离线验证

```bash
python3 make_tiny_gguf.py tiny.gguf
./gguf_dump tiny.gguf --all
```

tiny.gguf 共 496 字节：magic/version/tensor_count 2/kv_count 6；info_end 433 → data_start 448（32 对齐）；两个 F32 tensor（`token_embd.weight [4,2]`、`output_norm.weight [4]`）。任何解析器改完，先用它回归，再上 469MB 真文件。

## 三个常见坑（第 3 讲次条2 展开）

1. **offset 基准**：`offset=0` 的 tensor 真身在 `data_start`，不是文件第 0 字节（那里是 magic）；
2. **对齐**：`data_start = align_up(info_end, general.alignment)`，漏掉会整体错位 3 字节；
3. **dims 顺序**：ggml 的 `dims[0]` 是最内维（每行长度），`dims[1]` 才是行数；量化块沿最内维切分，取反后量化张量全错、一维 F32 却看不出来。

## 布局图

`gen_gguf_layout.py` 生成 `gguf-layout.png`：全文件 1.2%/98.8% 分条 + 信息区放大（header/metadata/tensor info/pad）+ 四张带真实 hex 与偏移的注卡。
