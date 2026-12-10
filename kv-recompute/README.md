# kv-recompute：没有 KV Cache 的世界，每生成一个 token 都重算全句

配套第二季 Day30 次条1《每生成一个 token 都重算全句？KV Cache 把 1K 上下文的重复计算砍掉 99%》。

环境：Ubuntu 24.04，g++ 13.3.0，4 vCPU，无 GPU。

## 编译与运行

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror recompute.cpp -o recompute
./recompute
```

## 本机真实输出

```text
dim=32 heads=4 (single-head attention, scalar loops)
n=  64  no-cache: 0.033 ms/step matvecs=   4224   cache: 0.003 ms/step matvecs=  192   speedup= 10.8x
n= 256  no-cache: 0.134 ms/step matvecs=  66048   cache: 0.007 ms/step matvecs=  768   speedup= 18.2x
n=1024  no-cache: 0.546 ms/step matvecs=1050624   cache: 0.027 ms/step matvecs= 3072   speedup= 20.5x
checksum 两版完全一致（0.645 对 0.645）
```

## 两个实现

- no-cache：第 t 步把 0..t 全部 token 的 K/V 重新投影，计算量 ≈ n²·dim²；
- cache：第 t 步只为新 token 投影，历史从缓存读，计算量 ≈ n·dim² + n²·dim。

## 关键点

- 1K 上下文下投影次数差 342 倍，墙钟只快 20.5 倍——cache 版仍要付 O(n²) 的 attention 读取，Amdahl 定律。
- 上下文越长，cache 收益越大：10.8x → 18.2x → 20.5x。
- 每组跑多轮取最小值，滤掉虚拟机调度噪声；checksum 累加防止编译器把循环优化掉。
- 真实框架对照：transformers 的 `use_cache=False` 就是 no-cache 版；llama.cpp 没有无缓存模式。
