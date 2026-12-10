# paged-attention — 预留浪费模拟与分页块表（Day34 配套代码）

对应公众号「行樾」第二季第 6 讲：模拟 64 条序列共用 KV 池，对比「按 max_len 整段预留」与「按块借还」的容量浪费；三种请求长度分布下的浪费率；以及分页按块 gather 的读带宽代价。

## 文件

| 文件 | 说明 |
| --- | --- |
| `reserve_sim.cpp` | 模拟器：连续预留 vs 分页块表；`uniform|bimodal|tail` 三种长度分布；`--csv` 导出逐 step 轨迹 |
| `gen_reserve_chart.py` | 用轨迹 CSV 画「预留 vs 实际」浪费面积图（PIL，本地生成） |
| `uniform.csv` | uniform 负载的 1,213 行逐 step 轨迹（图的数据源） |
| `reserve-waste.png` | 对比图成品 |

## 编译与运行

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror reserve_sim.cpp -o reserve_sim

./reserve_sim uniform --csv uniform.csv
./reserve_sim bimodal
./reserve_sim tail
```

## 实测结果（uniform 100–1000，64 条，池 48,000 槽，上限 1024，块 16）

```text
contiguous steps=1213 completed=64 peak_reserved=47104 peak_used=16752 waste=64.4% stalls=0 wall=137.7ms read=9.8GB/s
paged      steps= 993 completed=64 peak_reserved=17408 peak_used=17115 waste= 1.7% stalls=0 wall=214.6ms read=6.3GB/s
checksum: contiguous=82908920741.8 paged=82908920741.8
```

- **连续预留浪费 64.4%**：池子只能切 46 段 × 1024 = 47,104 槽，峰值实际使用 16,752；
- **分页浪费 1.7%**：17,408 对 17,115，差值是块内碎片；
- **checksum 逐位一致**：分页不改变任何读写内容，只改 KV 的存放与寻址；
- **代价**：按块 gather 让读带宽 9.8 → 6.3 GB/s，墙钟 137.7 → 214.6 ms（本设定下连续反而更快，分页的价值在「请求数远超段数」的服务里）。

## 三种分布（次条1）

| 分布 | 总 token | 连续峰值预留/使用 | 连续浪费 | 分页浪费 |
| --- | --- | --- | --- | --- |
| uniform 100–1000 | 32,588 | 47,104 / 16,752 | 64.4% | 1.7% |
| bimodal 半短半长 | 32,785 | 47,104 / 25,082 | 46.8% | 1.3% |
| tail 重尾（50+950×u³） | 18,684 | 47,104 / 7,376 | 84.3% | 2.2% |

浪费率的分母（47,104）被系统锁死，分子由「同时活跃的请求有多长」决定：分布越偏短（tail）浪费越大；分页在三种分布下都只剩 1.3–2.2% 的块内碎片。

## 换算成字节

- Qwen2.5-0.5B（12KB/token，见 Day30）：47,104 槽 ≈ 565 MiB 预留 vs 201 MiB 使用；
- Llama-2-7B 级（512KB/token）：23.6 GiB 预留 vs 8.4 GiB 使用——8GB 卡只能接 8 条 2048 上限的请求。

## 两个注意点

1. **连续分配在本设定下墙钟更快**：顺序读的带宽优势压过了并发劣势（46 vs 64 条）。分页的收益在容量：请求数远超段数时，连续分配要么排队要么 OOM。
2. **checksum 相等是刻意的验收**：改模拟器后先看这一行，不等就是读写逻辑改坏了，再看浪费率。
