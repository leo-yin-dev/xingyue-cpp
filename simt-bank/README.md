# simt-bank（Day11 · 第 11 讲｜bank conflict）

32 个线程读同一块共享内存，为什么要等 32 个周期？—— shared memory bank 冲突模拟器 + padding 修复 + 真 PTX/SASS 对照。

全部在 multipass `dev` 虚拟机（Ubuntu 24.04，4 vCPU / 3.8GB，无 GPU）上跑通。

## 文件

| 文件 | 说明 |
|---|---|
| `bank_sim.hpp` | bank 模型：32 bank × 4B，bank = (byte_addr/4) % 32；同 bank 不同地址串行成相位，同地址广播合并 |
| `bank_sim.cpp` | 模拟器主程序：selftest + 广播 vs stride-32 对比 + `--trace` 逐相位调度 |
| `patterns.cpp` | 访存模式：stride 0–33 扫描、phases == gcd(stride,32) 全量验证（0–64）、32×32 转置 naive vs padded |
| `kernels/*.cu` | 真 kernel 对照：`transpose_naive`（[32][32]）vs `transpose_padded`（[32][33]），一行之差 |

## 编译与运行

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror bank_sim.cpp -o bank_sim
./bank_sim                       # selftest + 广播 vs stride-32
./bank_sim --trace stride1       # 1 相位 32 lane 一起走
./bank_sim --trace stride32      # 32 相位，每相位 1 条 lane 独走

g++ -std=c++17 -O2 -Wall -Wextra -Werror patterns.cpp -o patterns
./patterns                       # stride 扫描表 + 转置 naive vs padded
./patterns --verify-gcd          # stride 0..64 验证 phases == gcd(stride,32)

nvcc -ptx -arch=sm_75 kernels/transpose_naive.cu -o out/naive.ptx
nvcc -ptx -arch=sm_75 kernels/transpose_padded.cu -o out/padded.ptx
nvcc -cubin -arch=sm_75 kernels/transpose_naive.cu -o out/naive.cubin
nvcc -cubin -arch=sm_75 kernels/transpose_padded.cu -o out/padded.cubin
cuobjdump -sass out/naive.cubin    # 地址常数 0x80（128 = 32 字 × 4B）
cuobjdump -sass out/padded.cubin   # 地址常数 0x84（132 = 33 字 × 4B）
```

## 模型口径（重要）

- 周期数是**模拟器输出**，不是真 GPU 测量。模型：1 相位 = 1 个共享内存访问周期；一个相位里每个 bank 最多服务一个不同地址；同一地址的多条 lane 硬件广播、只占 1 相位（不算冲突）。
- 转置数字与 kernels/transpose_*.cu 同构：**搬入写 + 转置读**两段 shared 访问，各 32 轮。naive 两段都 32-way（1024+1024=2048），padded 两段都无冲突（32+32=64），总计 32×。写回 out 是全局内存，不参与 bank 账。
- PTX/SASS 是 nvcc 12.0 / ptxas / cuobjdump 的**真实编译器输出**（sm_75 离线编译，无 GPU）。
- 广播是 v1 翻车后补的：初版把「同 bank 同地址」按不同地址算成 32 相位，selftest 的 stride-0 用例当场暴露（素材 raw/14 保留 v1 输出）。
