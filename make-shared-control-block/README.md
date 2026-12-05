# Day3 次条2：make_shared 与 shared_ptr(new T)

对应文章：《make_shared 和 shared_ptr(new T) 差在哪？从控制块内存布局讲起》

## 编译运行

```bash
g++ -std=c++17 -Wall -Wextra -Werror -O0 make_shared_demo.cpp -o make_shared_demo
./make_shared_demo
```

本机输出：

```text
sizeof(shared_ptr<Widget>)=16 sizeof(weak_ptr<Widget>)=16

[make_shared<Widget>]
  ctor 1
  sizeof(sp)=16 allocs=1 frees=0
  dtor 1
  sp.reset(): expired=1 allocs=1 frees=0
  weak gone : allocs=1 frees=1

[shared_ptr<Widget>(new Widget)]
  ctor 2
  sizeof(sp)=16 allocs=2 frees=0
  dtor 2
  sp.reset(): expired=1 allocs=2 frees=1
  weak gone : allocs=2 frees=2
```

## 说明

- 文件重载了全局 `operator new/delete`，只用于统计分配/释放次数，生产代码不要照搬。
- `make_shared` 只分配 1 次：对象与控制块在同一块内存；`shared_ptr(new Widget)` 分配 2 次：对象一次、控制块一次。
- 两种写法在强引用归零时都会析构 Widget；但 `make_shared` 要等 `weak_ptr` 也销毁才释放内存，分离版本先释放对象、再释放控制块。
- `shared_ptr` / `weak_ptr` 均为 16 字节：对象指针 + 控制块指针。
- 控制块计数是原子操作；同一个 `shared_ptr` 实例的并发读写和所指对象的并发访问仍需自己加锁。
