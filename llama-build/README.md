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

本机真实配置日志（节选）：

```text
-- llama.cpp version: 1.1.1-dev
-- Warning: ccache not found - consider installing it for faster
   compilation or disable this warning with GGML_CCACHE=OFF
-- CMAKE_SYSTEM_PROCESSOR: x86_64
-- GGML_SYSTEM_ARCH: x86
-- Including CPU backend
-- x86 detected
-- Adding CPU backend variant ggml-cpu: -march=native
-- ggml version: 1.2.0
-- ggml commit:  7de1119
-- OpenSSL found: 3.0.13
-- Configuring done (0.4s)
-- Generating done (0.7s)
-- Build files have been written to: /home/ubuntu/llama.cpp/build
```

`Adding CPU backend variant ggml-cpu: -march=native` 说明 NATIVE 生效。

## 编译耗时（4 核虚拟机，-j4）

```bash
/usr/bin/time -f "BUILD_WALL_S=%e" \
  cmake --build build --clean-first -j4 \
    --target llama-cli llama-bench
```

本机真实输出：

```text
BUILD_WALL_S=510.72
BUILD_MAXRSS_KB=719212
[100%] Built target llama-bench
```

从零编译两个目标 8 分 31 秒，编译峰值内存约 719MB。增量编译（不加 `--clean-first`）只重编改动的文件，几十秒完成。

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

`lscpu` 关键行：

```text
Architecture:          x86_64
CPU(s):                4
Thread(s) per core:    1
Core(s) per socket:    4
```

四物理核、无超线程——这是压测里"8 线程 decode 崩掉"的物理基础。

## 四个选项各管什么

- `GGML_CUDA=OFF`：没有 nvcc/CUDA 头文件时不让 CMake 去找 GPU 工具链；
- `GGML_NATIVE=ON`：`-march=native`，用上本机 AVX2/FMA；跨机器分发要改用 `-DGGML_AVX2=ON` 这类保守选项；
- `CMAKE_BUILD_TYPE=Release`：不写会是 Debug/无优化，推理慢一个数量级；
- `--target llama-cli llama-bench`：跳过 server、示例和测试；本机 -j4 全新编译 510.72 秒。

## 常见坑

- 没装 `libgomp`：可加 `-DGGML_OPENMP=OFF` 回退到自带线程池；
- 老 g++：升级到 12+；
- 虚拟机里 `-march=native` 可能探测到宿主机指令集而虚拟机不透传：先跑 `check_flags` 再压速度；
- CMake 报错要从第一行读，后面通常是连锁反应。
