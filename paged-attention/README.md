# paged-attention — 预留浪费、分页块表与前缀共享（Day34–35 配套代码）

对应公众号「行樾」第二季第 6–7 讲：模拟 64 条序列共用 KV 池，对比「按 max_len 整段预留」与「按块借还」的容量浪费；块大小 4–64 的扫描（尾浪费 / 块表 / gather）；以及 100 条请求共享 512 token system prompt 的并发与内存收益。

## 文件

| 文件 | 说明 |
| --- | --- |
| `reserve_sim.cpp` | Day34：连续预留 vs 分页块表；`uniform|bimodal|tail` 三种长度分布；`--csv` 导出逐 step 轨迹 |
| `gen_reserve_chart.py` | Day34：用轨迹 CSV 画「预留 vs 实际」浪费面积图（PIL，本地生成） |
| `uniform.csv` | Day34：uniform 负载的 1,213 行逐 step 轨迹（图的数据源） |
| `reserve-waste.png` | Day34：对比图成品 |
| `block_manager.cpp` | Day35：块大小 4/8/16/32/64 扫描；尾浪费、块表字节、gather 带宽 |
| `gen_block_chart.py` | Day35：块大小三条曲线图（PIL，本地生成） |
| `block-tradeoff.png` | Day35：块大小扫描成品图 |
| `prefix_share.cpp` | Day35：100 条请求共享 512 token 前缀；no-share vs shared，含调度器按最坏情况放行 |

## 编译与运行

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror reserve_sim.cpp -o reserve_sim
g++ -std=c++17 -O2 -Wall -Wextra -Werror block_manager.cpp -o block_manager
g++ -std=c++17 -O2 -Wall -Wextra -Werror prefix_share.cpp -o prefix_share

./reserve_sim uniform --csv uniform.csv
./reserve_sim bimodal
./reserve_sim tail
./block_manager
./prefix_share
```

## Day34 实测（uniform 100–1000，64 条，池 48,000 槽，上限 1024，块 16）

```text
contiguous steps=1213 completed=64 peak_reserved=47104 peak_used=16752 waste=64.4% stalls=0 wall=137.7ms read=9.8GB/s
paged      steps= 993 completed=64 peak_reserved=17408 peak_used=17115 waste= 1.7% stalls=0 wall=214.6ms read=6.3GB/s
checksum: contiguous=82908920741.8 paged=82908920741.8
```

- **连续预留浪费 64.4%**：池子只能切 46 段 × 1024 = 47,104 槽，峰值实际使用 16,752；
- **分页浪费 1.7%**：17,408 对 17,115，差值是块内碎片；
- **checksum 逐位一致**：分页不改变任何读写内容，只改 KV 的存放与寻址；
- **代价**：按块 gather 让读带宽 9.8 → 6.3 GB/s（本设定下连续反而更快，分页的价值在「请求数远超段数」的服务里）。

## Day34 三种分布（次条1）

| 分布 | 总 token | 连续峰值预留/使用 | 连续浪费 | 分页浪费 |
| --- | --- | --- | --- | --- |
| uniform 100–1000 | 32,588 | 47,104 / 16,752 | 64.4% | 1.7% |
| bimodal 半短半长 | 32,785 | 47,104 / 25,082 | 46.8% | 1.3% |
| tail 重尾（50+950×u³） | 18,684 | 47,104 / 7,376 | 84.3% | 2.2% |

## Day35 块大小扫描（64 条，4KB/token，池 48,000 槽）

```text
block   reserved     used   waste%  table_B   steps  wall_ms  read_GB/s
4          17220    17115     0.6%    17220     993  14033.6        3.1
8          17360    17115     1.4%     8680     993  13830.5        3.1
16         17408    17115     1.7%     4352     993  13653.1        3.2
32         17920    17115     4.5%     2240     993  13594.0        3.2
64         18432    17115     7.1%     1152     993  13571.9        3.2
checksum-sum=13265429613858.3
```

- **尾浪费随块大小近似线性**：0.6% → 7.1%（每条序列平均空半块）；
- **块表内存反比缩小**：17.2KB → 1.2KB（峰值 64 条序列的总表项 × 4B）；
- **gather 墙钟几乎不动**：14.03s → 13.57s，只差 3.3%——块 16KB 以上后预取器抹平粒度差异；本形状下带宽不是块大小的函数（与 Day34 的「连续 vs 散块」是两回事）；
- 每槽按 4KB（1024 维 fp32）算，工作集 68MB 超出 L3，量到的是内存带宽而不是缓存命中。

## Day35 前缀共享（100 条，前缀 512，生成 U(100,500)，池 48,000 槽，块 16）

```text
workload: seq=100 prefix=512 own=uniform(100,500) total_own=29670 pool=48000 block=16
no-share steps= 835 completed=100 peak_active= 58 peak_blocks=2999 peak_slots= 47984 wall= 26360.3ms
shared   steps= 495 completed=100 peak_active=100 peak_blocks=1931 peak_slots= 30896 wall= 24822.6ms
checksum: no-share=627802536450.7 shared=627802536450.7
```

- **并发 58 → 100**：每条 512 token 前缀 = 6MB（12KB/token），各存一份时池子只够 58 条同时在场；
- **完成步数 835 → 495（−41%）**：吞吐收益来自并发，不是单条变快；
- **峰值占用 47,984 → 30,896 槽（−36%）**：省的是重复副本（100 条并发时理论 99 份 ≈ 594 MiB）；
- **checksum 逐位一致**：共享只改「存在哪」，不改任何读到的数值；
- 进场按「前缀 + 自己全长」的块数预检（调度器按最坏情况放行），这是无死锁的关键。

## 两个注意点

1. **连续分配在 Day34 设定下墙钟更快**：顺序读的带宽优势压过了并发劣势（46 vs 64 条）。分页的收益在容量：请求数远超段数时，连续分配要么排队要么 OOM。
2. **checksum 相等是刻意的验收**：改模拟器后先看这一行，不等就是读写逻辑改坏了，再看浪费率。
