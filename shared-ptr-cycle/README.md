# Day3 次条1：shared_ptr 循环引用

对应文章：《shared_ptr 循环引用：一个 20 行的内存泄漏现场》

## 编译运行

```bash
g++ -std=c++17 -Wall -Wextra -Werror -O0 cycle_demo.cpp -o cycle_demo
./cycle_demo        # shared_ptr 双向引用：A、B 都不析构
./cycle_demo fix    # prev 改成 weak_ptr：析构正常
```

普通版本的输出：

```text
== shared_ptr 版 ==
  ctor A
  ctor B
  A.use_count=2 B.use_count=2
  leaving scope
  end of main
```

`leaving scope` 之后没有 `dtor A` / `dtor B`，因为 A 仍被 `b->prev` 持有、B 仍被 `a->next` 持有，两个强引用计数都停在 1。

修复版本：

```text
== weak_ptr 版 ==
  ctor A
  ctor B
  A.use_count=1 B.use_count=2 prev.expired=0
  lock() -> A, A.use_count=2
  leaving scope
  dtor A
  dtor B
  end of main
```

## 用 ASan 复现泄漏

```bash
g++ -std=c++17 -g -O1 -fsanitize=address cycle_demo.cpp -o cycle_asan
./cycle_asan
```

本机输出（节选）：

```text
=================================================================
==...==ERROR: LeakSanitizer: detected memory leaks

Indirect leak of 80 byte(s) in 1 object(s) allocated from:
    ...
    #8 in cycle_demo() .../cycle_demo.cpp:33

Indirect leak of 80 byte(s) in 1 object(s) allocated from:
    ...
    #8 in cycle_demo() .../cycle_demo.cpp:32

SUMMARY: AddressSanitizer: 160 byte(s) leaked in 2 allocation(s).
```

`./cycle_asan fix` 不会再报泄漏。

## 说明

- `SharedNode` 的 `prev` 是 `shared_ptr`，形成强引用环；`WeakNode` 的 `prev` 改成 `weak_ptr`，环被打断。
- `weak_ptr::lock()` 成功时临时把强计数加一，`locked` 析构后恢复；对象已销毁时返回空 `shared_ptr`。
- 高频路径不要反复 `lock()` 同一个 `weak_ptr`，把提升后的 `shared_ptr` 缓存在局部变量里复用。
