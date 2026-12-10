# 行樾 · 公众号配套代码

这是微信公众号「行樾」的配套代码仓库，收录每期文章的完整可运行示例。文章里的代码片段都摘自这里的源文件，代码保持发布时原样，不做改写。

所有示例均在 Ubuntu 22.04 / 24.04、g++ 13.x、libstdc++、x86-64 下实际编译运行。输出中的地址每次运行都会变化，属正常现象。

## 系列索引

### 导览（Day 00）：AI Infra 全景

| # | 主题 | 文章 | 代码 |
| --- | --- | --- | --- |
| 0 | 第二季导览 | AI Infra 是什么？一张图看懂模型从文件到 token 的旅程（文章链接待补） | [season-map/](season-map/) |

### Day 1：C++ 对象与迭代器

| # | 主题 | 文章 | 代码 |
| --- | --- | --- | --- |
| 1 | 移动语义 | C++ 移动语义到底移走了什么？从 std::string 的 32 字节布局讲起（文章链接待补） | [move-semantics/](move-semantics/) |
| 2 | string_view 与 ASan | C++ string_view 不是零拷贝：一次 ASan 抓到的悬垂指针（文章链接待补） | [string-view-asan/](string-view-asan/) |
| 3 | vector.erase | C++ 看代码找 bug：vector.erase 之后，这个 ++it 错在哪？（文章链接待补） | [vector-erase-bug/](vector-erase-bug/) |

> 文章发布后，把表中的「文章链接待补」替换为对应的公众号文章链接。

### Day 2：new / delete 与对象生命周期

| # | 主题 | 文章 | 代码 |
| --- | --- | --- | --- |
| 1 | new/delete 调用链 | new 到底做了什么：operator new、malloc、delete[] 的完整调用链（文章链接待补） | [new-delete-chain/](new-delete-chain/) |
| 2 | placement new | placement new：在别人的内存上构造对象，为什么必须手写析构？（文章链接待补） | [placement-new/](placement-new/) |
| 3 | new/delete 找 bug | C++ 看代码找 bug：4 个 new/delete 的雷，你能一眼看出几个？（文章链接待补） | [new-delete-bugs/](new-delete-bugs/) |

### Day 3：new 内存链路与智能指针

| # | 主题 | 文章 | 代码 |
| --- | --- | --- | --- |
| 1 | new 到缺页中断 | new 一次到底发生了什么？从 operator new 到 malloc、brk/mmap 与缺页中断（文章链接待补） | [new-malloc-brk-mmap/](new-malloc-brk-mmap/) |
| 2 | 手写 unique_ptr | 手写 unique_ptr：RAII、移动语义、删除器 80 行完整实现（文章链接待补） | [unique-ptr/](unique-ptr/) |
| 3 | shared_ptr 循环引用 | shared_ptr 循环引用：一个 20 行的内存泄漏现场（文章链接待补） | [shared-ptr-cycle/](shared-ptr-cycle/) |
| 4 | make_shared 与控制块 | make_shared 和 shared_ptr(new T) 差在哪？从控制块内存布局讲起（文章链接待补） | [make-shared-control-block/](make-shared-control-block/) |

### Day 4：移动语义

| # | 主题 | 文章 | 代码 |
| --- | --- | --- | --- |
| 1 | 右值引用与完美转发 | C++ 移动语义：右值引用、std::move、完美转发到底怎么用（文章链接待补） | [move-semantics-deep/](move-semantics-deep/) |
| 2 | moved-from 状态 | std::move 之后对象还能用吗？一个被忽略的标准细节（文章链接待补） | [moved-from-state/](moved-from-state/) |
| 3 | return std::move 与 NRVO | 这段“优化”过的字符串拼接，为什么反而慢了 3 倍？（文章链接待补） | [return-move-nrvo/](return-move-nrvo/) |

### Day 5：TCP 连接生命周期

| # | 主题 | 文章 | 代码 |
| --- | --- | --- | --- |
| 1 | 全连接队列与握手 | 为什么 connect 成功了，服务端却像没收到？TCP 全连接队列与 3 次握手的错位（文章链接待补） | [tcp-lifecycle/](tcp-lifecycle/) |
| 2 | backlog 与两个队列 | listen(fd, 128) 不是“最多 128 个连接”：backlog 满了，内核先丢 ACK 还是发 RST？（文章链接待补） | [tcp-backlog/](tcp-backlog/) |
| 3 | 半关闭与 RST | close 之后还能收到数据？shutdown(SHUT_WR) 与 close 的 1 个关键差别（文章链接待补） | [half-close/](half-close/) |

### Day 6：粘包与私有协议设计

| # | 主题 | 文章 | 代码 |
| --- | --- | --- | --- |
| 1 | 长度前缀与流式解码 | TCP 根本不认识“消息”：一个 4 字节长度头如何终结粘包与半包（文章链接待补） | [tcp-framing/](tcp-framing/) |
| 2 | recv 返回值语义 | recv 返回 0 不是没数据：一个 0 字节 read 背后的 3 种结局（文章链接待补） | [recv-semantics/](recv-semantics/) |
| 3 | struct 对齐与字节序 | 协议头多写 4 个字节，为什么抓包对不上？struct 对齐与网络字节序的连环坑（文章链接待补） | [wire-format/](wire-format/) |

### Day 7：阻塞 socket 与 C10K

| # | 主题 | 文章 | 代码 |
| --- | --- | --- | --- |
| 1 | 阻塞模型与 C10K | 1 个客户端不读数据，为什么整个服务器都卡住？阻塞 socket 的 C10K 死局（文章链接待补） | [blocking-server/](blocking-server/) |
| 2 | TIME_WAIT 与端口复用 | SO_REUSEADDR 到底解决了什么？TIME_WAIT 下 bind 失败的 60 秒（文章链接待补） | [so-reuseaddr/](so-reuseaddr/) |
| 3 | send 与发送缓冲 | send 返回成功，数据就一定发出去了吗？8KB 发送缓冲区的“假成功”（文章链接待补） | [send-buffer/](send-buffer/) |

### Day 8：select 与 poll

| # | 主题 | 文章 | 代码 |
| --- | --- | --- | --- |
| 1 | 1024 位位图与第 1025 个 fd | select 的 1024 上限不是传说：第 1025 个连接为什么直接崩（文章链接待补） | [select-poll/](select-poll/) |
| 2 | fd_set 位图与参数坑 | fd_set 是位图不是数组：select 三个参数最常见的 2 种写错（文章链接待补） | [fdset-bitmap/](fdset-bitmap/) |
| 3 | poll 与扫描成本 | poll 比 select 强在哪？把 1000 个 fd 的扫描摊开算一遍（文章链接待补） | [poll-vs-select/](poll-vs-select/) |

### Day 9：epoll 原理与实战

| # | 主题 | 文章 | 代码 |
| --- | --- | --- | --- |
| 1 | 红黑树、就绪链表与回调 | epoll 快不是因为“事件驱动”：红黑树、就绪链表和回调的真实分工（文章链接待补） | [epoll-server/](epoll-server/) |
| 2 | ET 与 EAGAIN | epoll ET 模式少一次唤醒，为什么你的服务器却卡死了？（文章链接待补） | [epoll-et-drain/](epoll-et-drain/) |
| 3 | epoll_wait 返回值与惊群 | epoll_wait 返回 0 是出错了吗？超时、EINTR 和惊群的 3 种真相（文章链接待补） | [epoll-wait-cases/](epoll-wait-cases/) |

### Day 29：AI Infra 第二季开篇——CPU 推理基线

| # | 主题 | 文章 | 代码 |
| --- | --- | --- | --- |
| 1 | llama.cpp 与 CPU 推理 | 没有显卡，Qwen 怎么在 4 核 CPU 上跑起来？llama.cpp 的 mmap、量化与线程账本（文章链接待补） | [llama-cpu-baseline/](llama-cpu-baseline/) |
| 2 | 无 GPU 编译 | 没有 GPU 编译 llama.cpp：CMake 只要盯这 4 个选项（文章链接待补） | [llama-build/](llama-build/) |
| 3 | Q4 与 Q8 量化对照 | Q4_K_M 比 Q8_0 小 27%，为什么生成速度只快 6%？（文章链接待补） | [quant-speed/](quant-speed/) |

### Day 30：KV Cache 账本与 GQA

| # | 主题 | 文章 | 代码 |
| --- | --- | --- | --- |
| 1 | KV Cache 单价实测 | 2K 上下文占 24MB，32K 就要 384MB：KV Cache 的 12KB 单价是怎么算出来的（文章链接待补） | [kv-cache-cost/](kv-cache-cost/) |
| 2 | 无缓存重算对照 | 每生成一个 token 都重算全句？KV Cache 把 1K 上下文的重复计算砍掉 99%（文章链接待补） | [kv-recompute/](kv-recompute/) |
| 3 | GQA 深挖 | 面试深挖｜14 个 Q 头只留 2 组 KV：GQA 省的 7 倍到底省在哪（文章链接待补） | [gqa-budget/](gqa-budget/) |

### Day 31：GGUF 文件格式拆解

| # | 主题 | 文章 | 代码 |
| --- | --- | --- | --- |
| 1 | GGUF 字节布局 | GGUF 不是“一个模型文件”：4 字节 magic 后面，藏着 7 种量化块（文章链接待补） | [gguf-format/](gguf-format/) |
| 2 | metadata 编码 | GGUF 的 metadata 用什么类型编码？strings 命令看不到的细节（文章链接待补） | [gguf-format/](gguf-format/) |
| 3 | 解析器找 bug | 看代码找 bug｜offset 是相对文件头还是 data section？三个解析器都栽在这（文章链接待补） | [gguf-format/](gguf-format/) |

### Day 32：防御式 GGUF 解析器与坏文件

| # | 主题 | 文章 | 代码 |
| --- | --- | --- | --- |
| 1 | 手写解析器 | 281 行手写 gguf_inspect：从 mmap 里把 291 个 tensor 捞出来（文章链接待补） | [gguf-parser/](gguf-parser/) |
| 2 | 坏文件全家桶 | 截断 1MB、改 magic、改 offset：坏 GGUF 文件怎么让解析器崩掉（文章链接待补） | [gguf-parser/](gguf-parser/) |
| 3 | mmap 与缺页 | 面试深挖｜mmap 一个 469MB 文件为什么瞬间返回？page fault 与虚拟地址空间（文章链接待补） | [gguf-parser/](gguf-parser/) |

### Day 33：量化块解剖与误差

| # | 主题 | 文章 | 代码 |
| --- | --- | --- | --- |
| 1 | 量化误差实测 | Q4_0 的 32 个权重共用一个 scale，误差为什么没把模型毁掉？（文章链接待补） | [quant-error/](quant-error/) |
| 2 | 逐块误差分布 | 把一个 tensor 从 Q4_K 反量化回 fp16，重建误差长什么样？（文章链接待补） | [quant-error/](quant-error/) |
| 3 | 量化速度面试 | 面试深挖｜量化省的是带宽不是算力：为什么 5-bit 反而比 8-bit 慢 33%？（文章链接待补） | [quant-error/](quant-error/) |

### Day 34：PagedAttention（一）预留浪费

| # | 主题 | 文章 | 代码 |
| --- | --- | --- | --- |
| 1 | 预留浪费模型 | 每个请求都按 2048 预留 KV：为什么 8 个并发就把 8GB 吃满？（文章链接待补） | [paged-attention/](paged-attention/) |
| 2 | 分布敏感性 | 按 max_len 预留错在哪？三种请求长度分布下的浪费率（文章链接待补） | [paged-attention/](paged-attention/) |
| 3 | 概念辨析 | 面试深挖｜PagedAttention 解决的是内存管理还是注意力算法？（文章链接待补） | [paged-attention/](paged-attention/) |

## 目录结构

```
.
├── season-map/           # Day00 导览：三张图（全景/生命周期/岗位）+ 22 讲课程表
│   ├── gen_diagrams.py
│   ├── ai-infra-map.png
│   ├── request-lifecycle.png
│   ├── jobs-map.png
│   └── courses.md
├── move-semantics/        # Day1 主条：std::move 与 SSO、指针交接
│   └── move_demo.cpp
├── string-view-asan/      # Day1 次条1：string_view 悬垂与 ASan 报错
│   ├── string_view_dangling.cpp
│   └── string_view_fixed.cpp
├── vector-erase-bug/      # Day1 次条2：erase 之后迭代器失效
│   └── erase_bug.cpp
├── new-delete-chain/      # Day2 主条：new/delete 调用链与数组 cookie
│   ├── new_delete_demo.cpp
│   └── default_new_malloc.cpp
├── placement-new/         # Day2 次条1：placement new 与显式析构
│   ├── placement_new_demo.cpp
│   └── placement_delete_wrong.cpp
├── new-delete-bugs/       # Day2 次条2：四个 new/delete 错误示例
│   └── bug_hunt.cpp
├── new-malloc-brk-mmap/   # Day3 主条：new → operator new → malloc → brk/mmap → 缺页
│   └── alloc_path_demo.cpp
├── unique-ptr/            # Day3 次条1：手写 unique_ptr、EBO、数组特化
│   └── unique_ptr_demo.cpp
├── shared-ptr-cycle/      # Day3 次条2：shared_ptr 循环引用与 weak_ptr 修法
│   └── cycle_demo.cpp
├── make-shared-control-block/  # Day3 次条3：make_shared 分配次数与控制块
│   └── make_shared_demo.cpp
├── move-semantics-deep/   # Day4 主条：引用折叠、Rule of Five、noexcept、完美转发
│   └── move_semantics_demo.cpp
├── moved-from-state/      # Day4 次条1：moved-from 状态与 SSO/堆移动成本
│   └── moved_from_state.cpp
├── return-move-nrvo/      # Day4 次条2：return std::move、NRVO 与 O(n²) 拼接
│   └── return_move_nrvo.cpp
├── tcp-lifecycle/         # Day5 主条：全连接队列、connect/accept 错位
│   ├── tcp_state.cpp
│   └── burst_client.cpp
├── tcp-backlog/           # Day5 次条1：backlog 四组对照与 ListenOverflows
│   └── backlog_probe.cpp
├── half-close/            # Day5 次条2：shutdown(SHUT_WR) 与 close 的 FIN/RST
│   └── half_close.cpp
├── tcp-framing/           # Day6 主条：12 字节协议头、CRC32 与流式解码器
│   ├── protocol.hpp
│   ├── protocol.cpp
│   └── framing_test.cpp
├── recv-semantics/        # Day6 次条1：recv 的四种返回值与 poll 循环
│   └── recv_cases.cpp
├── wire-format/           # Day6 次条2：struct 对齐、htonl 与线上字节序
│   └── wire_format.cpp
├── blocking-server/       # Day7 主条：单线程/线程阻塞 echo、慢客户端与压测
│   ├── blocking_echo.cpp
│   ├── slow_client.cpp
│   └── bench.sh
├── so-reuseaddr/          # Day7 次条1：TIME_WAIT、SO_REUSEADDR 与 SO_REUSEPORT
│   └── reuseaddr.cpp
├── send-buffer/           # Day7 次条2：send 返回值、SO_SNDBUF 与 TIOCOUTQ
│   └── send_buffer.cpp
├── select-poll/           # Day8 主条：1024 位位图、第 1025 个 fd 与 poll echo
│   ├── select_echo.cpp
│   ├── poll_echo.cpp
│   ├── conn_bench.cpp
│   └── fd_limit.cpp
├── fdset-bitmap/          # Day8 次条1：fd_set 位图与 select 参数两种写错
│   └── fdset_demo.cpp
├── poll-vs-select/        # Day8 次条2：1000 个空闲 fd 的 select/poll 扫描成本
│   └── poll_scan.cpp
├── epoll-server/          # Day9 主条：epoll echo、1 万空闲连接压测
│   ├── epoll_echo.cpp
│   ├── conn_stress.cpp
│   └── bench.sh
├── epoll-et-drain/        # Day9 次条1：ET 只读一次 vs 读到 EAGAIN
│   ├── et_bug.cpp
│   ├── et_fixed.cpp
│   └── et_client.cpp
├── epoll-wait-cases/      # Day9 次条2：timeout、EINTR 与惊群对照
│   └── epoll_wait_cases.cpp
├── llama-cpu-baseline/    # Day29 主条：Qwen CPU 推理、线程扩展与 RSS
│   ├── run_qwen.py
│   ├── bench_threads.py
│   └── mem_profile.sh
├── llama-build/           # Day29 次条1：无 GPU 编译 llama.cpp 的四个选项
│   ├── build_cpu.sh
│   └── check_flags.cpp
├── quant-speed/          # Day29 次条2：Q4_K_M 与 Q8_0 速度/反量化对照
│   ├── bench_q4_q8.sh
│   └── dequant_cost.cpp
├── kv-cache-cost/        # Day30 主条：-c 扫描 RSS 斜率，量出 12KB/token
│   └── kv_rss_sweep.sh
├── kv-recompute/         # Day30 次条1：no-cache vs KV Cache 重算对照
│   └── recompute.cpp
├── gqa-budget/           # Day30 次条2：GQA/MQA 的 KV 账单与读带宽实测
│   ├── gqa_budget.cpp
│   └── gqa_bench.cpp
├── paged-attention/      # Day34：预留浪费模拟、三种分布与分页块表对照
│   ├── reserve_sim.cpp
│   ├── gen_reserve_chart.py
│   ├── uniform.csv
│   └── reserve-waste.png
├── quant-error/          # Day33：量化误差、逐块 RMSE 分布与反量化速度
│   ├── quant_err.cpp
│   ├── gen_quant_err.py
│   ├── block_dump.py
│   ├── q4k_blocks.csv
│   ├── q6k_blocks.csv
│   └── quant-rmse-dist.png
├── gguf-format/          # Day31：GGUF 解析、最小 GGUF 生成与布局图
│   ├── gguf_dump.cpp
│   ├── make_tiny_gguf.py
│   ├── gen_gguf_layout.py
│   └── gguf-layout.png
└── gguf-parser/          # Day32：防御式解析器、坏文件回归、mmap 缺页实测
    ├── gguf_inspect.cpp
    ├── naive_parser.cpp
    ├── make_corrupt.py
    ├── test_corrupt.sh
    └── mmap_cost.cpp
```

每个目录下的 README 都有对应的编译命令、运行方式和示例说明。

## 编译环境

- 编译器：g++ 13.x（C++17）
- 平台：Ubuntu 22.04 / 24.04 / x86-64
- 部分示例需要 `-fsanitize=address` 或 `-D_GLIBCXX_DEBUG`，见各目录 README。
