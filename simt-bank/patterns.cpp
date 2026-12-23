// patterns.cpp —— 访存模式实测（Day11 · 第 11 讲）
// 用法：
//   ./patterns                  stride 扫描表 + 32×32 转置（naive vs padded）
//   ./patterns --verify-gcd     stride 0..64 逐一验证 phases == gcd(stride,32)
#include <array>
#include <cstdio>
#include <cstring>

#include "bank_sim.hpp"

using simt_bank::ConflictResult;
using simt_bank::kBanks;
using simt_bank::kWarpsize;
using simt_bank::simulate;

namespace {

int gcd(int a, int b)
{
    while (b != 0) {
        const int r = a % b;
        a = b;
        b = r;
    }
    return a;
}

std::array<std::uint32_t, kWarpsize> stride_addrs(int stride)
{
    std::array<std::uint32_t, kWarpsize> a{};
    for (int t = 0; t < kWarpsize; ++t)
        a[t] = static_cast<std::uint32_t>(t * stride) * 4u;
    return a;
}

void scan()
{
    const int strides[] = {0, 1, 2, 3, 4, 8, 16, 31, 32, 33};
    std::printf("=== stride 扫描：线程 t 读 word t*stride（32 lane）===\n");
    std::printf("%6s %14s %8s %7s  %s\n", "stride", "distinct_banks", "max_way", "phases", "说明");
    for (int s : strides) {
        const ConflictResult r = simulate(stride_addrs(s));
        const char* note = "";
        if (s == 0) note = "全部同地址 → 广播";
        else if (s == 1) note = "相邻线程轮转 32 个 bank → 无冲突";
        else if (s == 32) note = "全落 bank 0 → 32-way 冲突";
        else if (s == 33) note = "33 mod 32 = 1 → 无冲突（padding 的数学）";
        else if (s == 31) note = "gcd(31,32)=1 → 无冲突";
        std::printf("%6d %14d %8d %7d  %s\n", s, r.distinct_banks, r.max_way, r.phases, note);
    }
    std::printf("\n规律：stride≥1 时 phases = gcd(stride, 32)；stride=0 是广播特例（1 相位）。\n\n");
}

void verify_gcd()
{
    std::printf("=== 验证：stride 0..64，phases == gcd(stride,32)？（stride 0 = 广播特例）===\n");
    std::printf("%6s %8s %6s %s\n", "stride", "phases", "gcd", "match");
    bool all = true;
    for (int s = 0; s <= 64; ++s) {
        const ConflictResult r = simulate(stride_addrs(s));
        const int g = (s == 0) ? 1 : gcd(s, 32);
        const bool m = (r.phases == g);
        if (!m) all = false;
        if (s <= 40 || s % 8 == 0)
            std::printf("%6d %8d %6d %s\n", s, r.phases, g, m ? "OK" : "MISMATCH");
    }
    std::printf("\n结论：%s\n", all ? "0..64 全部匹配（phases == gcd(stride,32)，stride 0 广播）"
                                : "存在 MISMATCH，见上表");
}

// 32×32 转置：与 kernels/transpose_*.cu 同一结构——两段 shared 访问，各 32 轮：
//   写（搬入）：线程 t 第 i 轮写 s[t][i]（word = t*row_stride + i）
//   读（转置读）：线程 t 第 i 轮读 s[t][i]（同一组地址，读回刚写入的行）
// naive：s[32][32] 行宽 32 字 → 相邻线程差 32 字 = 同一 bank → 写与读都 32-way
// padded：s[32][33] 行宽 33 字 → 33 mod 32 = 1 → 相邻线程差 1 bank → 无冲突
struct TransposeRow {
    int row_stride;          // 32 或 33（字）
    int write_phases;        // 32 轮搬入写的相位数合计
    int read_phases;         // 32 轮转置读的相位数合计
};

TransposeRow transpose_one(int row_stride)
{
    TransposeRow out{row_stride, 0, 0};
    for (int i = 0; i < 32; ++i) {
        std::array<std::uint32_t, kWarpsize> a{};
        for (int t = 0; t < kWarpsize; ++t)
            a[t] = static_cast<std::uint32_t>(t * row_stride + i) * 4u;   // s[t][i]
        out.write_phases += simulate(a).phases;
        out.read_phases += simulate(a).phases;                             // 读同一组地址
    }
    return out;
}

void transpose()
{
    std::printf("=== 32×32 转置：与 kernels/transpose_*.cu 同构（搬入写 + 转置读，各 32 轮）===\n");
    const TransposeRow naive = transpose_one(32);
    const TransposeRow padded = transpose_one(33);

    const int naive_total = naive.write_phases + naive.read_phases;
    const int padded_total = padded.write_phases + padded.read_phases;
    std::printf("%-16s %10s %10s %10s %10s %10s\n", "版本", "写相位/轮", "写合计", "读相位/轮",
                "读合计", "总计");
    std::printf("%-16s %10d %10d %10d %10d %10d\n", "naive [32][32]", naive.write_phases / 32,
                naive.write_phases, naive.read_phases / 32, naive.read_phases, naive_total);
    std::printf("%-16s %10d %10d %10d %10d %10d\n", "padded [32][33]", padded.write_phases / 32,
                padded.write_phases, padded.read_phases / 32, padded.read_phases, padded_total);
    std::printf("\n读提速：%d / %d = %.1fx；写提速同为 %.1fx；总计提速：%d / %d = %.2fx\n",
                naive.read_phases, padded.read_phases,
                static_cast<double>(naive.read_phases) / padded.read_phases,
                static_cast<double>(naive.write_phases) / padded.write_phases,
                naive_total, padded_total, static_cast<double>(naive_total) / padded_total);
    std::printf("（写回 out 是全局内存 STG，不参与 bank 账）\n");

    // 第 0 轮 s[t][0] 的 bank 直方图（naive vs padded，读写同地址同图）
    std::array<std::uint32_t, kWarpsize> a0_naive{}, a0_padded{};
    for (int t = 0; t < kWarpsize; ++t) {
        a0_naive[t] = static_cast<std::uint32_t>(t * 32) * 4u;
        a0_padded[t] = static_cast<std::uint32_t>(t * 33) * 4u;
    }
    const ConflictResult rn = simulate(a0_naive);
    const ConflictResult rp = simulate(a0_padded);
    std::printf("\n第 0 轮 s[t][0] bank 直方图（不同地址数）:\n");
    std::printf("  naive [32][32]:");
    for (int b = 0; b < kBanks; ++b)
        if (rn.words_per_bank[b] > 0) std::printf("  bank%2d:%d", b, rn.words_per_bank[b]);
    std::printf("\n  padded[32][33]:");
    for (int b = 0; b < kBanks; ++b)
        if (rp.words_per_bank[b] > 0) std::printf("  bank%2d:%d", b, rp.words_per_bank[b]);
    std::printf("\n");
    std::printf("写与读同地址：naive 两段都 32-way；padded 两段都无冲突。\n");
}

}  // namespace

int main(int argc, char** argv)
{
    std::printf("patterns：bank 冲突访存模式实测（32 bank × 4B，1 相位 = 1 周期，模拟器口径）\n\n");
    if (argc == 2 && std::strcmp(argv[1], "--verify-gcd") == 0) {
        verify_gcd();
        return 0;
    }
    scan();
    transpose();
    return 0;
}
