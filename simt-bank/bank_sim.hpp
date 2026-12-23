// bank_sim.hpp —— shared memory bank 冲突模型（Day11 · 第 11 讲｜bank conflict）
//
// 模型（CUDA 编程指南共享内存章节的口径，模拟器实现，非真机测量）：
//   - 共享内存 = 32 个 bank × 4 字节，按字交织：bank = (byte_addr / 4) % 32
//   - 一个 warp（32 lane）的一条共享访存指令，按「相位」服务：
//       · 一个相位里，每个 bank 最多服务一个「不同地址」
//       · 同一 bank 的 n 个不同地址 → 串行成 n 个相位（n-way 冲突）
//       · 同一地址的多条 lane → 硬件广播，1 个相位，不算冲突
//   - 1 相位 = 1 个共享内存访问周期（模拟器口径）
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <vector>

namespace simt_bank {

constexpr int kWarpsize = 32;
constexpr int kBanks = 32;

inline int word_of(std::uint32_t byte_addr) { return static_cast<int>(byte_addr / 4); }
inline int bank_of(std::uint32_t byte_addr) { return word_of(byte_addr) % kBanks; }

struct ConflictResult {
    int phases = 0;                                // 需要的相位数 = 周期数（模拟器口径）
    int distinct_banks = 0;                        // 命中的不同 bank 数
    int max_way = 0;                               // 最大 n-way（同一 bank 内的不同地址数）
    std::array<int, kBanks> words_per_bank{};      // 每个 bank 承载的不同地址（字）数
    std::vector<std::vector<int>> phase_lanes;     // 每个相位里被服务的 lane 集合
};

// addrs[lane]：lane 访问的字节地址。同 bank 同地址 = 广播合并；同 bank 不同地址 = 串行。
inline ConflictResult simulate(const std::array<std::uint32_t, kWarpsize>& addrs)
{
    ConflictResult r;
    // bank → (word → lanes)，map 按 word 升序，相位分配确定化
    std::array<std::map<std::uint32_t, std::vector<int>>, kBanks> groups;
    for (int t = 0; t < kWarpsize; ++t)
        groups[bank_of(addrs[t])][word_of(addrs[t])].push_back(t);

    int max_phases = 0;
    for (int b = 0; b < kBanks; ++b) {
        r.words_per_bank[b] = static_cast<int>(groups[b].size());
        if (!groups[b].empty()) ++r.distinct_banks;
        max_phases = max_phases > r.words_per_bank[b] ? max_phases : r.words_per_bank[b];
    }
    r.max_way = max_phases;
    r.phases = max_phases;
    r.phase_lanes.resize(max_phases);
    for (int b = 0; b < kBanks; ++b) {
        int p = 0;
        for (const auto& kv : groups[b]) {
            for (int t : kv.second) r.phase_lanes[p].push_back(t);
            ++p;
        }
    }
    return r;
}

}  // namespace simt_bank
