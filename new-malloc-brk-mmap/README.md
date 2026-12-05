# Day3 主条：new 的完整内存链路

对应文章：《new 一次到底发生了什么？从 operator new 到 malloc、brk/mmap 与缺页中断》

## 编译运行

```bash
g++ -std=c++17 -O0 -Wall -Wextra -Werror alloc_path_demo.cpp -o alloc_path_demo
./alloc_path_demo
```

在 Ubuntu 22.04、g++ 13.4.0、glibc 2.35、x86-64、4KB 页上零警告通过。实测输出（地址每次运行都会变，RSS 与 minflt 的具体数字会随进程启动状态浮动）：

```text
[0] glibc 2.35, page=4096

[1] 进程刚起来：小分配先用现成的堆空间
  malloc(64): usable=72, sbrk +0 B

[2] 请求大小 vs 实际去向（每次先收干净 top chunk）
  malloc(     64): heap      brk      +0 B, usable=72
  malloc(   1024): heap      brk      +0 B, usable=1032
  malloc(  65536): heap      brk  +65536 B, usable=65544
  malloc( 130048): heap      brk +131072 B, usable=130056
  malloc( 131048): heap      brk +131072 B, usable=131048
  malloc( 131049): anon mmap brk      +0 B, usable=135152
  malloc( 131072): anon mmap brk      +0 B, usable=135152
  malloc(1048576): anon mmap brk      +0 B, usable=1052656

[3] free 之后发生了什么
  尾部再 malloc(96KB): 落在 heap
  free(127KB heap): sbrk +0 B
  free(128KB mmap): 原地址还有映射? 否
  free 后 sbrk 不动，malloc_trim(0) 收回 106496 B

[4] 缺页中断：malloc 只给虚拟地址
  malloc(64MB) 后：minflt +3, RSS +0 页
  逐页写入后：   minflt +16383, RSS +16382 页（共 16384 页）

[5] new[] / delete[] 与构造析构
  ctor 1
  ctor 2
  ctor 3
  数组 cookie = 3
  dtor 3
  dtor 2
  dtor 1
```

## 验证要点

- `mallopt(M_MMAP_THRESHOLD, 128 * 1024)` 把 mmap 阈值钉死；`mallopt(M_TOP_PAD, 0)` 关掉 brk 默认多要的 128KB，让每次扩展只覆盖请求所需页数。
- 请求 131048 字节仍走 brk 堆，131049 字节改走 mmap：glibc 判定的是请求加 8 字节 chunk 头、按 16 字节对齐后的 `nb`，131049 正好让 `nb` 达到 131072。
- 131049 与 131072 的 `malloc_usable_size` 是 135152：mmap 长度按页向上取整到 33 页，再扣掉两个 chunk 头。
- `free` 127KB 堆块后 `sbrk(0)` 不变；`free` mmap 块后原地址立刻从 `/proc/self/maps` 消失；`malloc_trim(0)` 把堆顶的 106496 字节还给内核。
- `malloc(64MB)` 后 RSS 不涨；逐页写入触发 16383 次 minor fault，RSS 增加 16382 页。
- `operator new[]` 为 `new Tracked[3]` 申请 20 字节：3×4 加 8 字节数组 cookie；`cookie == 3`，析构顺序 3→2→1。
- `operator new` 只收到对象大小：`new int` 是 4 字节，`malloc_usable_size` 返回 24，证明底层就是 malloc chunk。

## 注意

- `sbrk`、`/proc/self/maps`、`malloc_usable_size`、`mallopt`、`malloc_trim` 都是 Linux/glibc 扩展，不是标准 C++，只用于观察实现，生产代码不要依赖。
- `malloc_trim` 只能把堆顶还给内核，堆中间的空洞仍然还不了。
- 数组 cookie 来自 Itanium ABI / GCC 实现，标准不保证布局；生产代码不要读取 `arr[-1]`。
