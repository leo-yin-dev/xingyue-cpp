# ptx-read — Day09：没有 GPU 也能编译 CUDA，55 行 PTX 逐行读

无 GPU 机器（4 vCPU / 3.8GB / Ubuntu 24.04 / CUDA toolkit 12.0.140）实测产物。
编译不需要设备，执行才需要：`nvcc -ptx`、`ptxas`、`cuobjdump`、`nvdisasm` 全程离线跑通。

## 环境与复现

```bash
nvcc --version    # Cuda compilation tools, release 12.0, V12.0.140
# 无任何 NVIDIA 设备（cudaGetDeviceCount 返回 0），所有命令照常执行
```

三步复现主条数据：

```bash
nvcc -ptx vecadd.cu -o vecadd.ptx     # 55 行 PTX（含 8 行注释头），38 行实体 = 22 指令 + 16 声明
wc -l vecadd.ptx                      # 55
python3 inspect_ptx.py vecadd.ptx     # 总览：指令分类 / 虚拟寄存器 / 特殊寄存器
ptxas -arch=sm_75 vecadd.ptx -o vecadd.cubin   # 2,472 字节；ptxas -v 报 Used 12 registers
```

## 目录内容

| 文件 | 说明 |
|---|---|
| `vecadd.cu` | 基线 kernel（与 cuda-ptx/ 同款），一个命令生成 sample.ptx |
| `sample.ptx` | 真实产物：55 行 PTX（`nvcc -ptx vecadd.cu -o sample.ptx` 的输出，逐字节一致） |
| `inspect_ptx.py` | PTX 静态分析器：行数口径、指令分类、.reg 虚拟寄存器、特殊寄存器、状态空间 |
| `reg_hog.cu` | 寄存器实验 v1：可重算的 64 元素数组 → 64 寄存器；压到 32 时不溢出（编译器重算） |
| `reg_hog2.cu` | 寄存器实验 v2：链式依赖被循环融合 → 只用了 12 寄存器（编译器比想象强） |
| `reg_hog3.cu` | 寄存器实验 v3：64 个累加器 → 80 寄存器；`-maxrregcount=32` 时 444/424 字节 spill |
| `variants/vecadd_else.cu` | 边界判断实验：if 只护取值、写回在 if 外 → PTX 里 st.global 无条件执行 |
| `variants/vecadd_unsigned.cu` | 边界判断实验：n 声明成 unsigned → setp.ge.s32 变 setp.ge.u32 |
| `variants/vecadd_types.cu` | char/double 元素：mul.wide.s32 的由来（sizeof=1 无乘法、sizeof=8 乘 8） |
| `variants/vecadd_i64.cu` | long long 下标：64 位索引的 cvt/mul.wide.u32/shl.b64 |
| `variants/shared_demo.cu` | shared memory：.shared 声明、st.shared/ld.shared、bar.sync 0 |
| `variants/cvta_shared.cu` | 通用指针指向 shared：编译期已知空间，直接用 st.shared，无 cvta.to.shared |
| `run_all.sh` / `run_all2.sh` / `run_all3.sh` | 全部实验的复跑脚本（输出进 raw/） |
| `capture.sh` | 按「一命令一文件」归档原始终端输出 |

## 关键实测数字（raw 见公众号仓库 04-第二季_AI-Infra与无卡CUDA/素材/Day09/raw/）

| 数字 | 命令 |
|---|---|
| 55 行 PTX（8 注释 + 9 空行 + 38 实体；22 指令 + 16 声明） | `nvcc -ptx vecadd.cu -o vecadd.ptx` |
| cubin 2,472 字节 | `ptxas -arch=sm_75 vecadd.ptx -o vecadd.cubin` |
| PTX 虚拟寄存器 23 个 vs 真实分配 12 个 | `ptxas -v -arch=sm_75 vecadd.ptx` |
| 22 条 PTX → 15 条 SASS（另有 1 条尾部安全 BRA） | `cuobjdump -sass vecadd.cubin` |
| -G 调试版 PTX 896 行；-O3 版 55 行 | `nvcc -ptx -G vecadd.cu` |
| sm_52/sm_70/sm_75/sm_80/sm_90：PTX 仅 .target 一行不同 | `diff` |
| 裸 cubin（nvcc -cubin / ptxas）不含 PTX；-fatbin 和链接后二进制含 PTX | `cuobjdump -ptx` |
| reg_hog3：80 寄存器 0 溢出 → 限 32：444 spill stores / 424 spill loads / 232 栈帧 → 限 24：544 / 524 / 304 | `-Xptxas -v` |

## 出错排查

- `nvcc: command not found` → 先装 toolkit（见 cuda-ptx/README.md），本机路径 /usr/local/cuda/bin
- `ptxas fatal: Value 'sm_90' is not defined` → CUDA 版本太低，sm_90 需要 CUDA 11.8+
- `cuobjdump -ptx` 输出为空 → 对象是裸 cubin（只有 SASS），换 -fatbin 产物或链接后的二进制
- `-maxrregcount=16` 报 warning 并调到 24 → ptxas 对 sm_75 有寄存器下限（24 个），属正常行为
