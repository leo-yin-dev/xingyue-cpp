# warp-divergence（Day10 · 第 10 讲｜SIMT 与 warp divergence）

32 条 lane 共享一个 PC：warp 模拟器（active mask + 分支栈）+ 真 PTX/SASS 对照 + CPU 分支实测。

全部在 multipass `dev` 虚拟机（Ubuntu 24.04，4 vCPU / 3.8GB，无 GPU）上跑通。

## 文件

| 文件 | 说明 |
|---|---|
| `divergence.cpp` | warp 模拟器：1 warp 指令 = 1 周期（与活跃 lane 数无关）；发散分支把不活跃一路压进分支栈串行执行 |
| `bench_branch_cpu.cpp` | CPU 分支 vs 无分支（谓词化）实测 + 重排（计数+scatter）代价实测。v3：两路写不同数组，逼出真分支（v1 `s += p[i]?A:B` 被 g++/clang if-convert 成 cmove；v2 同地址 store 被 clang 合并成单条 store+cmove，均测不出惩罚） |
| `kernels/*.cu` | 5 个真 kernel：`divergent`（if/else）、`predicated`（三元）、`switch8`（8 路 switch）、`table8`（__constant__ 查表）、`divergent_fat`（两路肥 body，逼出真分支） |

## 编译与运行

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror divergence.cpp -o divergence
./divergence                     # 场景表 + mask 演示 + K 扫描（2 路/8 路）+ 重排 batch
./divergence --trace diverge2    # 逐指令 trace（看 active mask 与分支栈怎么动）
./divergence --trace switch8
./divergence --trace tid0_only

g++ -std=c++17 -O2 -Wall -Wextra -Werror bench_branch_cpu.cpp -o bench_branch_cpu
./bench_branch_cpu               # N=2^26，各 5 次取 min
```

## 模型口径（重要）

- 周期数是**模拟器输出**，不是真 GPU 测量。模型：每条指令 1 周期，与活跃 lane 数无关（lockstep）。
- `RECONV` 是玩具 ISA 的显式收束指令：出栈 1 周期，栈空 no-op 也 1 周期（模型税）。发散版比 uniform 版多出的 `JMP+RECONV` 每路固定 2 周期，所以 K 小时 ratio < 2，K→∞ 才逼近 2×。
- 真 PTX/SASS 证据在 `kernels/`：`nvcc -ptx` 看 `@%p1 bra` 与谓词版的无分支形态；`cuobjdump -sass` 看 sm_75 的真实收束指令（BSSY/BSYNC，分支同步栈）。

## 主要结论（素材/Day10 有完整 raw）

- 周期数与活跃 lane 数无关：mask 成 1 lane 与 32 lane 同样周期数（利用率 3.1% vs 100%）。
- 发散代价取决于「路径数」不取决于「lane 分布」：16/16 与 1/31 一样慢。
- 2 路发散 K→∞ 时 ≈ 2×，8 路 ≈ 8×；发散只放大分歧段，公共段 1 倍（K=16：39 vs 21 周期 = 1.86×）。
- 三个修法：谓词（省分支簿记 5 周期，不省活——body 照样 2k 条）、查表（8 路 K=16 的 167→3 周期）、重排（W=1024 个 warp 从 1024/1024 发散降到 0/1024，1.67×）。
- 真 PTX/SASS：便宜 if/else 被 nvcc 谓词化（selp / @!P0 SHF，无 bra）；switch8 保住真分支且 SASS 出现 BSSY/BSYNC（硬件分支同步栈）；divergent_fat 肥 body 逼出真 @!P0 BRA 但无 BSSY（两路各自 EXIT 无汇合）。
- CPU bench v3（VM）：随机 0/1 分支 262.6 ms vs 无分支 48.2 ms（5.4×）；全 0 可预测 47.8 ms（惩罚消失）；重排一趟 309.0 ms → 跑 ≥2 趟回本。
