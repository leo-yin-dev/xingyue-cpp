// bank_sim.cpp —— bank 冲突模拟器主程序（Day11 · 第 11 讲）
// 用法：
//   ./bank_sim                    selftest + 广播 vs stride-32 对比
//   ./bank_sim --trace stride1    逐相位 trace：stride 1（无冲突）
//   ./bank_sim --trace stride32   逐相位 trace：stride 32（32-way 冲突）
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "bank_sim.hpp"

using simt_bank::ConflictResult;
using simt_bank::bank_of;
using simt_bank::kBanks;
using simt_bank::kWarpsize;
using simt_bank::simulate;
using simt_bank::word_of;

namespace {

// 场景：线程 t 读 word = t * stride（字节地址 ×4）。stride==0 → 全部同地址（广播）。
std::array<std::uint32_t, kWarpsize> make_addrs(int stride)
{
    std::array<std::uint32_t, kWarpsize> a{};
    for (int t = 0; t < kWarpsize; ++t)
        a[t] = static_cast<std::uint32_t>(t * stride) * 4u;
    return a;
}

void print_result(const char* name, int stride, const ConflictResult& r)
{
    std::printf("%-22s stride=%2d : phases=%2d  distinct_banks=%2d  max_way=%2d\n",
                name, stride, r.phases, r.distinct_banks, r.max_way);
    std::printf("    bank 直方图（不同地址数）:");
    for (int b = 0; b < kBanks; ++b) {
        if (r.words_per_bank[b] > 0)
            std::printf("  bank%2d:%d", b, r.words_per_bank[b]);
    }
    std::printf("\n");
}

void trace(int stride)
{
    const auto a = make_addrs(stride);
    const ConflictResult r = simulate(a);
    std::printf("=== trace：stride %d（线程 t 读 word t*%d，字节地址 ×4）===\n", stride, stride);
    for (int p = 0; p < r.phases; ++p) {
        const auto& lanes = r.phase_lanes[p];
        std::printf("phase %2d（%d/%d）: %2d lane%s |", p, p + 1, r.phases,
                    static_cast<int>(lanes.size()), lanes.size() > 1 ? "s" : " ");
        // lane 已按 (bank, word) 分组入栈，此处按原序输出即可（同相位内互不冲突）
        std::vector<int> sorted = lanes;
        std::sort(sorted.begin(), sorted.end());
        for (std::size_t i = 0; i < sorted.size() && i < 8; ++i) {
            const int t = sorted[i];
            std::printf(" t%-2d(bank%2d,word%3d)", t, bank_of(a[t]), word_of(a[t]));
        }
        if (sorted.size() > 8) std::printf(" …共%zu lane", sorted.size());
        std::printf("\n");
    }
}

bool selftest()
{
    bool ok = true;
    struct Case { std::uint32_t addr; int expect_bank; };
    const Case cases[] = {
        {0u, 0}, {4u, 1}, {124u, 31}, {127u, 31}, {128u, 0}, {4u * 33u, 1},
    };
    std::printf("=== selftest：bank = (byte_addr/4) %% 32 ===\n");
    for (const auto& c : cases) {
        const int got = bank_of(c.addr);
        std::printf("bank(%4u)=%2d  expect %2d  %s\n", c.addr, got, c.expect_bank,
                    got == c.expect_bank ? "OK" : "FAIL");
        if (got != c.expect_bank) ok = false;
    }
    // 广播场景：32 lane 同读 word 7 → 必须 1 相位（初版未处理广播时这里是 32）
    std::array<std::uint32_t, kWarpsize> bcast{};
    bcast.fill(7u * 4u);
    const ConflictResult rb = simulate(bcast);
    std::printf("bcast 32 lanes → word 7: phases=%d expect 1  %s\n", rb.phases,
                rb.phases == 1 ? "OK" : "FAIL");
    if (rb.phases != 1) ok = false;
    // stride 32：32 个不同 word 全落 bank 0 → 必须 32 相位
    const ConflictResult r32 = simulate(make_addrs(32));
    std::printf("stride 32: phases=%d expect 32  %s\n", r32.phases,
                r32.phases == 32 ? "OK" : "FAIL");
    if (r32.phases != 32) ok = false;
    std::printf("selftest %s\n\n", ok ? "ALL PASS" : "HAS FAILURE");
    return ok;
}

}  // namespace

int main(int argc, char** argv)
{
    std::printf("simt-bank：shared memory bank 冲突模拟器（32 bank × 4B，1 相位 = 1 周期）\n");
    std::printf("口径：周期为模拟器输出，非真机测量；真机佐证见 kernels/ 的 PTX/SASS。\n\n");

    const bool ok = selftest();
    if (!ok) return 1;

    if (argc == 3 && std::strcmp(argv[1], "--trace") == 0) {
        const std::string which = argv[2];
        if (which == "stride1") { trace(1); return 0; }
        if (which == "stride32") { trace(32); return 0; }
        std::fprintf(stderr, "未知 trace 场景：%s（可用：stride1 / stride32）\n", which.c_str());
        return 2;
    }

    std::printf("=== 同一块共享内存的两种「读同一个 bank」===\n");
    std::printf("A 广播：32 线程读【同一个地址】（word 7）\n");
    std::array<std::uint32_t, kWarpsize> bcast{};
    bcast.fill(7u * 4u);
    print_result("A 同地址广播", 0, simulate(bcast));
    std::printf("B 冲突：32 线程读【同一 bank 的 32 个不同地址】（word 0,32,...,992）\n");
    print_result("B stride32 冲突", 32, simulate(make_addrs(32)));
    std::printf("\n结论：广播 1 周期，32-way 冲突 32 周期——差别在「地址是否相同」。\n");
    return 0;
}
