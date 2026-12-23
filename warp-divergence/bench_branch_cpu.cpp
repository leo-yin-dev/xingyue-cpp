// warp-divergence/bench_branch_cpu.cpp
// CPU 分支 vs 无分支（谓词化）实测：同一份数据，不同布局 → 不同耗时。
// 注意：这是 CPU 分支预测的账，不是 GPU divergence 的账——
// 但「谓词化消灭分支」「重排数据让分支可预测」两条修法两边通用。
//
// v3 设计（v1/v2 翻车记录见 README）：
//   - v1 用 `s += p[i] ? A : B`，g++/clang -O2 把它 if-convert 成 cmove——
//     机器码层面根本没有分支，测出来当然没惩罚。
//   - v2 两条路径写同一个数组的同一地址，clang 仍能合并成单条 store + cmove。
//   - v3 两条路径写不同数组（acc_a / acc_b），任何编译器都无法合并，
//     分支必然保留，汇编里能直接看到 je 与 cmov 版的对别。
//
// 编译：g++ -std=c++17 -O2 -Wall -Wextra -Werror bench_branch_cpu.cpp -o bench_branch_cpu
// 运行：./bench_branch_cpu <N>   # N = 元素数，默认 1<<26

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

using clk = std::chrono::steady_clock;

constexpr std::size_t kAcc = 1024;  // 累计数组：8KB，放得下 L1

// 可复算的 xorshift64 随机 0/1 序列（seed 固定，任何机器跑出同一份数据）
void fill_random(std::vector<std::uint8_t>& v) {
  std::uint64_t x = 0x9E3779B97F4A7C15ull;
  for (std::size_t i = 0; i < v.size(); ++i) {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    v[i] = static_cast<std::uint8_t>(x & 1u);
  }
}

volatile std::uint64_t sink = 0;
std::array<std::uint64_t, kAcc> acc_a{};
std::array<std::uint64_t, kAcc> acc_b{};

double ms_between(clk::time_point t0, clk::time_point t1) {
  return std::chrono::duration<double, std::milli>(t1 - t0).count();
}

// 分支版：真实分支（两条路径写不同数组，任何编译器都无法合并成单条 store）
#if defined(__GNUC__)
__attribute__((noinline))
#endif
double run_branchy(const std::vector<std::uint8_t>& cls, int a, int b) {
  const std::size_t n = cls.size();
  const std::uint8_t* p = cls.data();
  auto t0 = clk::now();
  for (std::size_t i = 0; i < n; ++i) {
    if (p[i]) acc_a[i & (kAcc - 1)] += static_cast<std::uint64_t>(a);
    else acc_b[i & (kAcc - 1)] += static_cast<std::uint64_t>(b);
  }
  auto t1 = clk::now();
  sink = acc_a[0] + acc_b[0];
  return ms_between(t0, t1);
}

// 无分支版：算术选择，无分支（见汇编里的 cmove/lea，没有条件跳）
#if defined(__GNUC__)
__attribute__((noinline))
#endif
double run_branchless(const std::vector<std::uint8_t>& cls, int a, int b) {
  const std::size_t n = cls.size();
  const std::uint8_t* p = cls.data();
  const std::int64_t d = static_cast<std::int64_t>(a) - static_cast<std::int64_t>(b);
  auto t0 = clk::now();
  for (std::size_t i = 0; i < n; ++i)
    acc_a[i & (kAcc - 1)] += static_cast<std::uint64_t>(
        static_cast<std::int64_t>(b) + static_cast<std::int64_t>(p[i]) * d);
  auto t1 = clk::now();
  sink = acc_a[0] + acc_b[0];
  return ms_between(t0, t1);
}

// 重排：一趟计数 + 一趟 scatter，把 class 0 的元素全部挪到前面。
// 返回耗时 ms。out 与 cls 等长，重排后前 n0 个为 class 0。
double run_reorder(const std::vector<std::uint8_t>& cls,
                   std::vector<std::uint8_t>& out) {
  const std::size_t n = cls.size();
  auto t0 = clk::now();
  std::size_t n0 = 0;
  for (std::size_t i = 0; i < n; ++i) n0 += (cls[i] == 0);
  std::size_t i0 = 0, i1 = n0;
  for (std::size_t i = 0; i < n; ++i) {
    if (cls[i] == 0) out[i0++] = cls[i]; else out[i1++] = cls[i];
  }
  sink = n0;
  auto t1 = clk::now();
  return ms_between(t0, t1);
}

void run_one(const char* name, double (*fn)(const std::vector<std::uint8_t>&, int, int),
             const std::vector<std::uint8_t>& cls, int reps) {
  std::printf("%-14s", name);
  double best = 1e18;
  for (int r = 0; r < reps; ++r) {
    double ms = fn(cls, 7, 3);
    if (r == 0) std::printf(" %.1f", ms);
    if (ms < best) best = ms;
  }
  std::printf("  min=%.1f ms\n", best);
}

}  // namespace

int main(int argc, char** argv) {
  const std::size_t n =
      argc >= 2 ? static_cast<std::size_t>(std::strtoull(argv[1], nullptr, 10))
                : (std::size_t{1} << 26);

  std::vector<std::uint8_t> rnd(n), sorted(n), inter(n);
  fill_random(rnd);
  std::fill(sorted.begin(), sorted.end(), 0);
  for (std::size_t i = 0; i < n; ++i) inter[i] = static_cast<std::uint8_t>(i & 1);

  std::printf("# CPU 分支 vs 无分支，N=%zu，每项跑 5 次取 min\n", n);
  std::printf("# v3：两条路径写不同数组，分支无法被合并（v1/v2 的 if-convert 翻车见 README）\n");
  std::printf("\n# 随机 0/1（分支不可预测）\n");
  run_one("branchy", run_branchy, rnd, 5);
  run_one("branchless", run_branchless, rnd, 5);
  std::printf("\n# 全 0（分支永远不跳，完全可预测）\n");
  run_one("branchy", run_branchy, sorted, 3);
  run_one("branchless", run_branchless, sorted, 3);
  std::printf("\n# 0101 交错（模式固定，可预测）\n");
  run_one("branchy", run_branchy, inter, 3);
  run_one("branchless", run_branchless, inter, 3);

  std::printf("\n# 重排代价（一趟计数 + 一趟 scatter，把 class 0 挪到前面）\n");
  std::vector<std::uint8_t> out(n);
  double best = 1e18;
  for (int r = 0; r < 5; ++r) {
    double ms = run_reorder(rnd, out);
    if (r == 0) std::printf("reorder       %.1f", ms);
    if (ms < best) best = ms;
  }
  std::printf("  min=%.1f ms\n", best);
  return 0;
}
