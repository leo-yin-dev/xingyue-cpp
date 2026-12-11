# 第二季 23 讲课程表（导览 + 22 讲正课）

| 讲 | 日期 | DayN | 标题 | 代码目录 |
|---|---|---|---|---|
| 0 | 01-01 | Day00 | 文件才 469MiB，进程却占 958MiB：跑大模型的内存都花哪了？ | season-map |
| 1 | 01-02 | Day29 | 没有显卡，Qwen 怎么在 4 核 CPU 上跑起来？llama.cpp 的 mmap、量化与线程账本 | llama-cpu-baseline / llama-build / quant-speed |
| 2 | 01-03 | Day30 | 2K 上下文占 24MB，32K 就要 384MB：KV Cache 的 12KB 单价是怎么算出来的 | kv-cache-cost / kv-recompute / gqa-budget |
| 3 | 01-04 | Day31 | GGUF 不是"一个模型文件"：4 字节 magic 后面，藏着 7 种量化块 | gguf-format |
| 4 | 01-05 | Day32 | 281 行手写 gguf_inspect：从 mmap 里把 291 个 tensor 捞出来 | gguf-parser |
| 5 | 01-06 | Day33 | Q4_0 的 32 个权重共用一个 scale，误差为什么没把模型毁掉？ | quant-error |
| 6 | 01-07 | Day34 | 每个请求都按 2048 预留 KV：为什么 8 个并发就把 8GB 吃满？ | paged-attention |
| 7 | 01-08 | Day35 | 分页块表把 KV 浪费压到 1.7%：16 个 token 一块的代价是什么？ | paged-attention |
| 8 | 01-09 | Day36 | cudaGetDeviceCount 返回 0，不是没装驱动：nvcc、驱动、运行时谁在说谎？ | cuda-ptx |
| 9 | 01-10 | Day37 | 没有 GPU 也能编译 CUDA：nvcc -ptx 生成的 55 行 PTX 到底写了什么？ | ptx-read |
| 10 | 01-11 | Day38 | 32 个线程共享一个 PC：SIMT 与 warp divergence 的 2 倍耗时 | warp-divergence |
| 11 | 01-12 | Day39 | 32 个线程同时读一个 bank，为什么要等 32 个周期？CPU 模拟 shared memory | simt-bank |
| 12 | 01-13 | Day40 | 合并访存不是"连续地址"：一个 warp 的 4 种访问模式与 cache line 事务 | coalescing |
| 13 | 01-14 | Day41 | 4 核手写 GEMM（上）：朴素三重循环到分块，8 倍从 cache 来 | gemm-opt |
| 14 | 01-15 | Day42 | 4 核手写 GEMM（下）：AVX2/FMA 与 OpenMP，SIMD 为什么只贡献 2 倍 | openmp-gemm |
| 15 | 01-16 | Day43 | 没有 N 卡，FFmpeg 的 hwaccel 为什么还能"探测成功"？硬解回退的 4 个坑 | ffmpeg-hwprobe |
| 16 | 01-17 | Day44 | 内存带宽 20GB/s，为什么 0.5B 只能跑 20 tok/s？roofline 一道乘法算清上限 | membw / roofline |
| 17 | 01-18 | Day45 | perf 采样 99Hz，为什么火焰图上看不到那 30% 的耗时？ | perf-flame |
| 18 | 01-19 | Day46 | 没有 root 怎么画火焰图？gprof + callgrind 的替代路线 | gprof-fallback |
| 19 | 01-20 | Day47 | 连续批处理不是"把请求攒一批"：12 个请求的调度模拟，P99 为什么降 40% | continuous-batching |
| 20 | 01-21 | Day48 | 前缀缓存命中 90%，为什么首 token 只快了 30%？Copy-on-Write 的隐藏成本 | prefix-cache |
| 21 | 01-22 | Day49 | 100 个并发要多少内存？模型、KV、批处理的账算清再谈上线 | capacity-planner |
| 22 | 01-23 | Day50 | 收口：epoll + 假 backend 的最小推理服务，哪 3 个模块不能省？ | service-skeleton |
