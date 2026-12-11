# cuda-ptx — 无卡机器上的 CUDA 环境验证与 PTX 编译（Day36 配套代码）

对应公众号「行樾」第二季第 8 讲：在没有 NVIDIA GPU 的机器上装 CUDA 12.0 Toolkit，验证「工具链 / 用户态驱动 / 内核驱动 / 硬件」四层各自的缺失症状；用 `nvcc -ptx` 生成并统计 55 行 PTX、`ptxas` 编 cubin。

## 文件

| 文件 | 说明 |
| --- | --- |
| `check_env.sh` | 一屏打出 OS、PCI 设备、/dev/nvidia*、内核驱动、nvcc、libcuda/libcudart 六组事实 |
| `device_query.cu` | 打印 runtime/driver 版本；naive 与 checked 两种 `cudaGetDeviceCount` 写法；哨兵值验证 API 是否写 count |
| `vecadd.cu` | 最小向量加法 kernel + host 端；`nvcc -ptx` 的输入 |

## 编译与运行（Ubuntu 24.04，无 GPU）

```bash
sudo apt-get install -y --no-install-recommends nvidia-cuda-toolkit   # Ubuntu 源 12.0.140
bash check_env.sh
nvcc -O2 device_query.cu -o device_query && ./device_query
nvcc -O2 vecadd.cu -o vecadd && ./vecadd          # 运行时报 no CUDA-capable device
nvcc -ptx vecadd.cu -o vecadd.ptx && wc -l vecadd.ptx   # 55
ptxas -arch=sm_75 vecadd.ptx -o vecadd.cubin && ls -l vecadd.cubin
```

## 实测输出

```text
cudaRuntimeGetVersion = 12000 (12.0)
cudaDriverGetVersion  = 13000
[naive]   cudaGetDeviceCount -> count=0
[checked] err=100 (no CUDA-capable device is detected), count=12345
[prop]    err=100 (no CUDA-capable device is detected)
```

- `count=0` 是初始值：出错时 `cudaGetDeviceCount` 不写 count，哨兵 12345 原样保留；
- `driver=13000` 是 `libnvidia-compute-580`（96MB 用户态库）自报，机器上没有内核模块和 /dev/nvidia*；
- 把 `libcuda.so.580.196.07` 临时挪走再跑：`cudaDriverGetVersion = 0`，错误码变 `err=35 (insufficient driver)`——35 和 100 是两层不同的缺失。

## PTX 统计

- `wc -l vecadd.ptx` = 55 行；注释/空行 17 行；实体 38 行 = 22 条指令 + 16 行声明/括号/标签；
- `ptxas -arch=sm_75` 产出 2,472 字节 cubin，全程不需要 GPU。
