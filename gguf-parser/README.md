# gguf-parser — 防御式 GGUF 解析器与坏文件全家桶（Day32 配套代码）

对应公众号「行樾」第二季第 4 讲：从零写一个 281 行的 GGUF 解析器，任何坏输入都返回错误信息而不是崩溃；再用 5 个字节手术过的坏文件验证防线；最后实测 mmap 的缺页账本。

## 文件

| 文件 | 说明 |
| --- | --- |
| `gguf_inspect.cpp` | 防御式解析器：mmap + 游标 + 上限/对齐/边界检查，输出 header/元数据/tensor 账本 |
| `naive_parser.cpp` | 故意不设防的解析器（读了不校验），用于对照坏文件如何让它崩溃 |
| `make_corrupt.py` | 从真实 GGUF 做字节手术生成 5 个坏文件（截断/坏 magic/坏计数/坏长度/坏 offset） |
| `test_corrupt.sh` | 一键回归：5 个坏文件 × 2 个解析器，打印错误信息与 exit 码 |
| `mmap_cost.cpp` | mmap vs read() 实测：VmSize/VmRSS、缺页次数、fault-around、耗时 |

## 编译与运行

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror gguf_inspect.cpp -o gguf_inspect
g++ -std=c++17 -g -fsanitize=address,undefined naive_parser.cpp -o naive_parser
g++ -std=c++17 -O2 -Wall -Wextra -Werror mmap_cost.cpp -o mmap_cost

./gguf_inspect model.gguf
./test_corrupt.sh model.gguf
./mmap_cost model.gguf
```

## 真文件输出（Qwen2.5-0.5B Q4_K_M，491,400,032 字节）

```text
file         : qwen2.5-0.5b-instruct-q4_k_m.gguf (491400032 bytes)
header       : version 3, tensors 291, kv 26
metadata     : 26 entries, alignment 32
tensor info  : 291 entries, info_end 5947741
data section : starts at 5947744 (aligned 32), 485452288 bytes
tensor bounds: OK (291/291 inside file)
params       : 630167424, avg 6.163 bit/param
```

tiny.gguf（496 字节）：`tensors 2, kv 6; info_end 433; data_start 448; data 48 bytes`。

解析开销：`/usr/bin/time -f "%e s, max RSS %M KB"` 三次一致 —— **0.01 s，max RSS 8,832 KB**（469MB 文件只触摸信息区 5.95MB）。

## 坏文件全家桶（test_corrupt.sh）

```text
trunc-1mb   error: unexpected end of file (at byte 999997)
bad-magic   error: bad magic 0x58585858 (expect 0x46554747) at byte 0
bad-count   error: implausible tensor_count 4294967295 at byte 8
bad-len     error: string length exceeds limit (at byte 32)
bad-offset  error: tensor 'output.weight' data beyond EOF
            (offset 1099511627776 + 144643072 > data 485452288)
```

全部 exit=1、零 sanitizer 报告。同一批文件喂 `naive_parser`（ASan 构建）：

| 坏文件 | naive_parser 的结局 |
| --- | --- |
| trunc-1mb | 「解析成功」，checksum 0（mmap 尾页补零被当合法结构） |
| bad-magic | 不查 magic，照常解析（checksum 19905） |
| bad-count | SEGV @ naive_parser.cpp:25（循环走进未映射地址） |
| bad-len | std::length_error → terminate（exit 134） |
| bad-offset | SEGV @ 0x…c160（base + 5,947,744 + 2^40） |

## mmap 实测（mmap_cost.cpp，五轮）

| 阶段 | 读数 |
| --- | --- |
| mmap 491,400,032 字节 | 5.5–12.5 µs，与缓存冷暖无关 |
| mmap 后 VmSize / VmRSS | 6,356 → 486,240 kB（+469MB）/ RSS 仅 +188 kB |
| 逐页触摸 119,971 页 | 缺页恒 7,498–7,499 次（fault-around 16 页/次，119,971÷16≈7,498） |
| touch 全文件耗时 | 暖 39.3–748.1 ms；drop_caches 后 597–3027 ms |
| read() 整读 | 260.6–3641.0 ms，缺页 119,970（一页一次），跑完 RSS 963,464 kB |

结论：mmap 是立字据（VMA + 虚拟地址空间），缺页在首次访问时补；read() 是一次付清还多占一份内存。llama-cli 第 1 讲实测的 133,941 次 minor fault 里约 12 万来自 mmap 权重逐页触摸。

## 三个面试点（第 4 讲次条2 展开）

1. **mmap 为什么「瞬间」返回**：只建 VMA 不填页表；VmSize 是承诺，RSS 是现货；
2. **为什么缺页数只有页数的 1/16**：内核 fault-around，一次缺页映射 16 页；
3. **mmap 一定比 read 快吗**：顺序读一遍的大文件两者同量级，read 内存翻倍；小文件、网络文件系统不适合 mmap。
