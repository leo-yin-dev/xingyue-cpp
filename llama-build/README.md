# llama-build：无 GPU 编译 llama.cpp 的四个关键选项

配套第二季 Day29 次条1《没有 GPU 编译 llama.cpp：CMake 只要盯这 4 个选项》。

## 一键编译

```bash
bash build_cpu.sh
```

脚本实际执行：

```bash
git clone --depth 1 https://github.com/ggerganov/llama.cpp.git ~/llama.cpp
cmake -B ~/llama.cpp/build \
    -DGGML_CUDA=OFF \
    -DGGML_NATIVE=ON \
    -DCMAKE_BUILD_TYPE=Release
cmake --build ~/llama.cpp/build -j"$(nproc)" --target llama-cli llama-bench
```

本机真实输出（配置阶段）：

```text
-- Adding CPU backend variant ggml-cpu: -march=native
```

版本确认：

```text
version: 1.1.1-dev (build 1, commit 7de1119)
built with GNU 13.3.0 for Linux x86_64
```

## check_flags.cpp：先确认指令集

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror check_flags.cpp -o check_flags
./check_flags
```

本机真实输出（4 vCPU 虚拟机，宿主机 Intel i5-8257U）：

```text
cpu model : 06/8e
avx2      : yes
fma       : yes
avx512f   : no
flags     : avx2=1 fma=1 sse4_2=1
compiler  : g++ 13.3
```

## 四个选项各管什么

- `GGML_CUDA=OFF`：没有 nvcc/CUDA 头文件时不让 CMake 去找 GPU 工具链；
- `GGML_NATIVE=ON`：`-march=native`，用上本机 AVX2/FMA；跨机器分发要改用 `-DGGML_AVX2=ON` 这类保守选项；
- `CMAKE_BUILD_TYPE=Release`：不写会是 Debug/无优化，推理慢一个数量级；
- `--target llama-cli llama-bench`：跳过 server、示例和测试，4 核机器几分钟出二进制。

## 常见坑

- 没装 `libgomp`：可加 `-DGGML_OPENMP=OFF` 回退到自带线程池；
- 老 g++：升级到 12+；
- 虚拟机里 `-march=native` 可能探测到宿主机指令集而虚拟机不透传：先跑 `check_flags` 再压速度；
- CMake 报错要从第一行读，后面通常是连锁反应。
