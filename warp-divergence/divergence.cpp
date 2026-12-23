// warp-divergence/divergence.cpp
// SIMT warp 模拟器：32 条 lane 共享一个 PC，active mask + 分支栈
//
// 模型（诚实声明）：
//   - 教科书 lockstep 模型：每 warp 每条指令 1 周期；
//   - 周期与活跃 lane 数无关——被掩掉的 lane 照样占发射槽，这就是 SIMT；
//   - 分支发散时 active mask 一分为二：一路先跑，另一路压进分支栈，串行执行。
// 所有周期数字都是「模拟器输出」，不是真 GPU 测量。
//
// 编译：g++ -std=c++17 -O2 -Wall -Wextra -Werror divergence.cpp -o divergence
// 运行：./divergence                     # 全部场景 + K 扫描 + 重排 batch
//       ./divergence --trace <场景名>    # 逐指令 trace（看 mask 怎么动）

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

namespace {

constexpr int kLanes = 32;

enum class Op : std::uint8_t {
  SETI,   // r[d] = imm
  ADD,    // r[d] = r[a] + r[b]
  SETLT,  // r[d] = (r[a] < r[b]) ? 1 : 0
  SETEQ,  // r[d] = (r[a] == r[b]) ? 1 : 0
  MOD,    // r[d] = r[a] % imm
  LDT,    // r[d] = table[r[a]]（查表，table = {1..8}）
  ADDP,   // 谓词执行：若 r[c]!=0，r[d] = r[a] + r[b]
  ADDPN,  // 谓词执行（取反）：若 r[c]==0，r[d] = r[a] + r[b]
  BRA_T,  // 发散点：pred 真假两路 → 不活跃的一路压栈，串行执行
  JMP,    // 无条件跳转
  RECONV, // 分支栈出栈恢复 mask（栈空则 no-op，仍占 1 周期——模型税，见 README）
  EXIT,
};

const char* op_name(Op op) {
  switch (op) {
    case Op::SETI: return "SETI";
    case Op::ADD: return "ADD";
    case Op::SETLT: return "SETLT";
    case Op::SETEQ: return "SETEQ";
    case Op::MOD: return "MOD";
    case Op::LDT: return "LDT";
    case Op::ADDP: return "ADDP";
    case Op::ADDPN: return "ADDPN";
    case Op::BRA_T: return "BRA_T";
    case Op::JMP: return "JMP";
    case Op::RECONV: return "RECONV";
    case Op::EXIT: return "EXIT";
  }
  return "?";
}

struct Ins {
  Op op{Op::EXIT};
  int d{-1}, a{-1}, b{-1}, c{-1};
  int imm{0};
  int tgt{-1}, resume{-1};
};

Ins mk_seti(int d, int imm) { Ins i; i.op = Op::SETI; i.d = d; i.imm = imm; return i; }
Ins mk_add(int d, int a, int b) { Ins i; i.op = Op::ADD; i.d = d; i.a = a; i.b = b; return i; }
Ins mk_setlt(int d, int a, int b) { Ins i; i.op = Op::SETLT; i.d = d; i.a = a; i.b = b; return i; }
Ins mk_seteq(int d, int a, int b) { Ins i; i.op = Op::SETEQ; i.d = d; i.a = a; i.b = b; return i; }
Ins mk_mod(int d, int a, int imm) { Ins i; i.op = Op::MOD; i.d = d; i.a = a; i.imm = imm; return i; }
Ins mk_ldt(int d, int a) { Ins i; i.op = Op::LDT; i.d = d; i.a = a; return i; }
Ins mk_addp(int d, int a, int b, int c) { Ins i; i.op = Op::ADDP; i.d = d; i.a = a; i.b = b; i.c = c; return i; }
Ins mk_addpn(int d, int a, int b, int c) { Ins i; i.op = Op::ADDPN; i.d = d; i.a = a; i.b = b; i.c = c; return i; }
Ins mk_bra_t(int c, int tgt, int resume) { Ins i; i.op = Op::BRA_T; i.c = c; i.tgt = tgt; i.resume = resume; return i; }
Ins mk_jmp(int tgt) { Ins i; i.op = Op::JMP; i.tgt = tgt; return i; }
Ins mk_reconv() { Ins i; i.op = Op::RECONV; return i; }
Ins mk_exit() { Ins i; i.op = Op::EXIT; return i; }

struct Warp {
  // 每 lane 8 个寄存器：
  //   r0=tid（初始化写死） r1=累加结果(初值 1) r2=常量 2（then 路加数）
  //   r3=谓词/杂项        r4=常量 3（else 路加数） r5=常量 16
  //   r6=业务类别         r7=mod 结果/表索引
  std::array<std::array<int, 8>, kLanes> r{};
  std::uint32_t active{0xFFFFFFFFu};
  std::uint32_t pc{0};
  std::vector<std::pair<std::uint32_t, std::uint32_t>> stack;  // (resume_pc, mask)
  std::uint64_t cycles{0};
  std::uint64_t lane_cycles{0};  // Σ 每周期活跃 lane 数（算平均利用率）
  std::uint64_t divergences{0};  // 发散分支次数（yes 和 no 都不为空）

  Warp() {
    for (int t = 0; t < kLanes; ++t) {
      r[t][0] = t;  // tid
      r[t][1] = 1;  // 累加结果初值
      r[t][2] = 2;  // 常量：then 路加 2
      r[t][4] = 3;  // 常量：else 路加 3
      r[t][5] = 16; // 常量 16
    }
  }

  // 业务类别：uniform → 全部 lane 同类（0）；divergent → 每 lane 各不同（tid）
  void set_class(bool divergent) {
    for (int t = 0; t < kLanes; ++t) r[t][6] = divergent ? t : 0;
  }

  // 业务类别：显式数组（重排/1-31 分割等场景）
  void set_class_array(const int* cls) {
    for (int t = 0; t < kLanes; ++t) r[t][6] = cls[t];
  }

  // 直接设 active mask（演示「周期数与活跃 lane 数无关」）
  void set_mask(std::uint32_t m) { active = m; }

  bool step(const Ins& p, bool trace) {
    ++cycles;
    lane_cycles += static_cast<std::uint64_t>(__builtin_popcount(active));
    bool reconv_popped = false;

    auto lanes = [&](auto fn) {
      for (int t = 0; t < kLanes; ++t)
        if (active & (1u << t)) fn(t);
    };

    switch (p.op) {
      case Op::SETI:
        lanes([&](int t) { r[t][p.d] = p.imm; });
        ++pc;
        break;
      case Op::ADD:
        lanes([&](int t) { r[t][p.d] = r[t][p.a] + r[t][p.b]; });
        ++pc;
        break;
      case Op::SETLT:
        lanes([&](int t) { r[t][p.d] = (r[t][p.a] < r[t][p.b]) ? 1 : 0; });
        ++pc;
        break;
      case Op::SETEQ:
        lanes([&](int t) { r[t][p.d] = (r[t][p.a] == r[t][p.b]) ? 1 : 0; });
        ++pc;
        break;
      case Op::MOD:
        lanes([&](int t) { r[t][p.d] = r[t][p.a] % p.imm; });
        ++pc;
        break;
      case Op::LDT: {
        static const int table[8] = {1, 2, 3, 4, 5, 6, 7, 8};
        lanes([&](int t) { r[t][p.d] = table[r[t][p.a] % 8]; });
        ++pc;
        break;
      }
      case Op::ADDP:
        lanes([&](int t) { if (r[t][p.c] != 0) r[t][p.d] = r[t][p.a] + r[t][p.b]; });
        ++pc;
        break;
      case Op::ADDPN:
        lanes([&](int t) { if (r[t][p.c] == 0) r[t][p.d] = r[t][p.a] + r[t][p.b]; });
        ++pc;
        break;
      case Op::BRA_T: {
        std::uint32_t yes = 0, no = 0;
        for (int t = 0; t < kLanes; ++t) {
          if (!(active & (1u << t))) continue;
          if (r[t][p.c] != 0) yes |= (1u << t); else no |= (1u << t);
        }
        if (yes != 0 && no != 0) {
          // 发散！不活跃的一路（no）压栈，活跃的一路（yes）先跑
          ++divergences;
          stack.emplace_back(static_cast<std::uint32_t>(p.resume), no);
          active = yes;
          pc = static_cast<std::uint32_t>(p.tgt);
        } else if (yes != 0) {
          pc = static_cast<std::uint32_t>(p.tgt);  // uniform taken，无发散
        } else {
          ++pc;  // uniform not-taken，无发散
        }
        break;
      }
      case Op::JMP:
        pc = static_cast<std::uint32_t>(p.tgt);
        break;
      case Op::RECONV:
        if (!stack.empty()) {
          std::uint32_t resume = stack.back().first;
          std::uint32_t mask = stack.back().second;
          stack.pop_back();
          active = mask;
          pc = resume;
          reconv_popped = true;
        } else {
          ++pc;
        }
        break;
      case Op::EXIT:
        return false;
    }

    if (trace) {
      std::printf("pc=%u %-6s active=%08x lanes=%u\n", pc, op_name(p.op),
                  active, __builtin_popcount(active));
      if (p.op == Op::BRA_T && !stack.empty())
        std::printf("          ^ BRA_T 发散：push(resume=%d, mask=%08x)\n",
                    stack.back().first, stack.back().second);
      if (p.op == Op::RECONV)
        std::printf("          ^ RECONV：%s\n",
                    reconv_popped ? "出栈恢复 mask" : "栈空，no-op");
    }
    return true;
  }

  void run(const std::vector<Ins>& prog, bool trace) {
    while (pc < prog.size() && step(prog[pc], trace)) {}
  }

  double avg_active() const {
    return static_cast<double>(lane_cycles) /
           static_cast<double>(cycles * kLanes) * 100.0;
  }
};

// ---------------------------------------------------------------- 场景程序

// 无分支基线：K 条 ADD
std::vector<Ins> prog_no_branch(int k) {
  std::vector<Ins> p;
  for (int i = 0; i < k; ++i) p.push_back(mk_add(1, 1, 2));
  p.push_back(mk_exit());
  return p;
}

// 2 路 if/else：if (class < 16) r1 += 2 ×K  else r1 += 3 ×K
// 布局：
//   0: SETLT r3, r6, r5    ; 谓词 = (class < 16)，r5=16 由 Warp 构造设好
//   1: BRA_T r3, then, else_resume
//   then: ADD ×K → JMP reconv
//   else: ADD ×K → JMP reconv
//   reconv: RECONV → EXIT
std::vector<Ins> prog_two_way(int k) {
  std::vector<Ins> p;
  p.push_back(mk_setlt(3, 6, 5));
  int then_start = 2;
  int jmp1 = then_start + k;
  int else_start = jmp1 + 1;
  int jmp2 = else_start + k;
  int reconv = jmp2 + 1;
  p.push_back(mk_bra_t(3, then_start, else_start));
  for (int i = 0; i < k; ++i) p.push_back(mk_add(1, 1, 2));
  p.push_back(mk_jmp(reconv));
  for (int i = 0; i < k; ++i) p.push_back(mk_add(1, 1, 4));
  p.push_back(mk_jmp(reconv));
  p.push_back(mk_reconv());
  p.push_back(mk_exit());
  return p;
}

// 8 路 switch(class % 8)：if-else 链 7 级比较+分支，8 路 body 串行
std::vector<Ins> prog_switch8(int k) {
  std::vector<Ins> p;
  p.push_back(mk_mod(7, 6, 8));  // r7 = class % 8
  int reconv = 0;                // 回填
  std::vector<Ins> tail;
  for (int c8 = 0; c8 < 8; ++c8) {
    if (c8 < 7) {
      p.push_back(mk_seti(3, c8));
      p.push_back(mk_seteq(3, 7, 3));
      int case_start = static_cast<int>(p.size()) + 1;
      int next = case_start + k + 1;
      p.push_back(mk_bra_t(3, case_start, next));
      for (int i = 0; i < k; ++i) p.push_back(mk_add(1, 1, 2));
      p.push_back(mk_jmp(0));  // 目标回填为 reconv
    } else {
      for (int i = 0; i < k; ++i) p.push_back(mk_add(1, 1, 2));
      p.push_back(mk_jmp(0));  // 目标回填为 reconv
    }
  }
  reconv = static_cast<int>(p.size());
  for (Ins& ins : p)
    if (ins.op == Op::JMP && ins.tgt == 0) ins.tgt = reconv;
  // BRA_T 的 resume 指向「下一级比较」，发散路径逐级压栈；栈深恒为 1。
  tail.push_back(mk_reconv());
  tail.push_back(mk_exit());
  p.insert(p.end(), tail.begin(), tail.end());
  return p;
}

// 谓词版 2 路（无分支）：r1 += (class<16 ? 2 : 3)，两条谓词指令各管一半
// 注意：ADDP 与 ADDPN 对全体 lane 都发射——谓词化省的是分支簿记，不是活。
std::vector<Ins> prog_predicated(int k) {
  std::vector<Ins> p;
  p.push_back(mk_setlt(3, 6, 5));
  for (int i = 0; i < k; ++i) {
    p.push_back(mk_addp(1, 1, 2, 3));
    p.push_back(mk_addpn(1, 1, 4, 3));
  }
  p.push_back(mk_exit());
  return p;
}

// 查表版 8 路（无分支）：r1 = table[class % 8]
std::vector<Ins> prog_table8(int k) {
  (void)k;
  std::vector<Ins> p;
  p.push_back(mk_mod(7, 6, 8));
  p.push_back(mk_ldt(1, 7));
  p.push_back(mk_exit());
  return p;
}

// 单 lane 干活：if (tid == 0) 干 K 条活，其余 31 条 lane 空转
std::vector<Ins> prog_tid0(int k) {
  std::vector<Ins> p;
  p.push_back(mk_seti(5, 0));
  p.push_back(mk_seteq(3, 0, 5));     // r3 = (tid == 0)
  int then_start = 3;
  int jmp = then_start + k;
  int reconv = jmp + 1;
  p.push_back(mk_bra_t(3, then_start, reconv));
  for (int i = 0; i < k; ++i) p.push_back(mk_add(1, 1, 2));
  p.push_back(mk_jmp(reconv));
  p.push_back(mk_reconv());
  p.push_back(mk_exit());
  return p;
}

// ---------------------------------------------------------------- 场景表

// class_mode: 0 = uniform（全 0），1 = divergent（tid），2 = 1/31 分割
struct Scene {
  const char* name;
  std::vector<Ins> (*build)(int);
  int class_mode;
};

const Scene kScenes[] = {
    {"no_branch", prog_no_branch, 0},
    {"uniform2", prog_two_way, 0},
    {"diverge2", prog_two_way, 1},
    {"split1_31", prog_two_way, 2},
    {"uniform8", prog_switch8, 0},
    {"switch8", prog_switch8, 1},
    {"predicated", prog_predicated, 1},
    {"table8", prog_table8, 1},
    {"tid0_only", prog_tid0, 0},
};

void set_class_for_mode(Warp& w, int mode) {
  if (mode == 1) {
    w.set_class(true);
  } else if (mode == 2) {
    // 1/31 分割：只有 lane 0 的 class < 16（then），其余 31 lane ≥ 16（else）
    int cls[kLanes];
    for (int t = 0; t < kLanes; ++t) cls[t] = (t == 0) ? 0 : 16;
    w.set_class_array(cls);
  } else {
    w.set_class(false);
  }
}

void run_scene(const Scene& s, int k, bool trace) {
  Warp w;
  set_class_for_mode(w, s.class_mode);
  std::vector<Ins> prog = s.build(k);
  w.run(prog, trace);
  std::printf("%-11s K=%-3d cycles=%-4llu avg_active=%5.1f%% (%.1f/32) divergences=%llu\n",
              s.name, k, static_cast<unsigned long long>(w.cycles),
              w.avg_active(), w.avg_active() * kLanes / 100.0,
              static_cast<unsigned long long>(w.divergences));
}

// mask 演示：同一条程序，32 lane vs 1 lane，周期数一个不少
void run_mask_demo(int k) {
  std::vector<Ins> p = prog_no_branch(k);
  Warp full;
  full.run(p, false);
  Warp one;
  one.set_mask(0x1u);
  one.run(p, false);
  std::printf("no_branch K=%d  full_mask: cycles=%-4llu avg_active=%5.1f%%\n",
              k, static_cast<unsigned long long>(full.cycles), full.avg_active());
  std::printf("no_branch K=%d  mask=0x01: cycles=%-4llu avg_active=%5.1f%%\n",
              k, static_cast<unsigned long long>(one.cycles), one.avg_active());
}

// 重排 batch：W 个 warp，2 路 class<16 分支（class 取值 0 或 16）
//   交错布局 class[t]=(t&1)?16:0 → 每个 warp 都发散（16/16）
//   重排布局 class[t]=(w<W/2)?0:16 → 前半 warp 全 then，后半全 else → 每个 warp 都 uniform
void run_reorder_batch(int n_warps, int k) {
  std::uint64_t inter_total = 0, sorted_total = 0;
  std::uint64_t inter_div = 0, sorted_div = 0;
  int cls[kLanes];
  std::vector<Ins> pi = prog_two_way(k);
  for (int w = 0; w < n_warps; ++w) {
    Warp wi;
    for (int t = 0; t < kLanes; ++t) cls[t] = (t & 1) ? 16 : 0;
    wi.set_class_array(cls);
    wi.run(pi, false);
    inter_total += wi.cycles;
    inter_div += wi.divergences;

    Warp ws;
    for (int t = 0; t < kLanes; ++t) cls[t] = (w < n_warps / 2) ? 0 : 16;
    ws.set_class_array(cls);
    ws.run(pi, false);
    sorted_total += ws.cycles;
    sorted_div += ws.divergences;
  }
  std::printf("reorder_batch W=%d K=%d\n", n_warps, k);
  std::printf("  interleaved: total=%-9llu per_warp=%.2f diverged_warps=%llu/%d\n",
              static_cast<unsigned long long>(inter_total),
              static_cast<double>(inter_total) / n_warps,
              static_cast<unsigned long long>(inter_div), n_warps);
  std::printf("  sorted     : total=%-9llu per_warp=%.2f diverged_warps=%llu/%d\n",
              static_cast<unsigned long long>(sorted_total),
              static_cast<double>(sorted_total) / n_warps,
              static_cast<unsigned long long>(sorted_div), n_warps);
  std::printf("  ratio interleaved/sorted = %.2fx\n",
              static_cast<double>(inter_total) / static_cast<double>(sorted_total));
}

void run_all() {
  std::printf("# warp 模拟器：32 lanes 共享一个 PC，1 warp 指令 = 1 周期（与活跃 lane 数无关）\n");
  std::printf("# 场景表（class_mode：uniform=全同类 / divergent=tid / split1_31=1 对 31）\n");
  run_scene(kScenes[0], 16, false);
  run_scene(kScenes[1], 16, false);
  run_scene(kScenes[2], 16, false);
  run_scene(kScenes[3], 16, false);
  run_scene(kScenes[4], 16, false);
  run_scene(kScenes[5], 16, false);
  run_scene(kScenes[6], 16, false);
  run_scene(kScenes[7], 16, false);
  run_scene(kScenes[8], 16, false);
  std::printf("\n# mask 演示：同一条程序，mask 掉 31 条 lane，周期一个不少\n");
  run_mask_demo(16);
  std::printf("\n# K 扫描：2 路 if/else，uniform（整齐） vs divergent（tid 分散）\n");
  std::printf("# K     uniform2  diverge2  ratio\n");
  for (int k : {1, 2, 4, 8, 16, 32, 64, 128}) {
    Warp wu;
    wu.set_class(false);
    std::vector<Ins> pu = prog_two_way(k);
    wu.run(pu, false);
    Warp wd;
    wd.set_class(true);
    std::vector<Ins> pd = prog_two_way(k);
    wd.run(pd, false);
    double ratio = static_cast<double>(wd.cycles) / static_cast<double>(wu.cycles);
    std::printf("%-5d %-9llu %-9llu %.2fx\n", k,
                static_cast<unsigned long long>(wu.cycles),
                static_cast<unsigned long long>(wd.cycles), ratio);
  }
  std::printf("\n# K 扫描：8 路 switch，uniform vs divergent\n");
  std::printf("# K     uniform8  switch8   ratio\n");
  for (int k : {1, 2, 4, 8, 16, 32, 64}) {
    Warp wu;
    wu.set_class(false);
    std::vector<Ins> pu = prog_switch8(k);
    wu.run(pu, false);
    Warp wd;
    wd.set_class(true);
    std::vector<Ins> pd = prog_switch8(k);
    wd.run(pd, false);
    double ratio = static_cast<double>(wd.cycles) / static_cast<double>(wu.cycles);
    std::printf("%-5d %-9llu %-9llu %.2fx\n", k,
                static_cast<unsigned long long>(wu.cycles),
                static_cast<unsigned long long>(wd.cycles), ratio);
  }
  std::printf("\n# 重排 batch\n");
  run_reorder_batch(1024, 4);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc >= 3 && std::strcmp(argv[1], "--trace") == 0) {
    for (const Scene& s : kScenes) {
      if (std::strcmp(s.name, argv[2]) == 0) {
        Warp w;
        set_class_for_mode(w, s.class_mode);
        std::vector<Ins> prog = s.build(8);
        std::printf("# trace: %s (K=8)\n", s.name);
        w.run(prog, true);
        std::printf("# 总周期 %llu\n", static_cast<unsigned long long>(w.cycles));
        return 0;
      }
    }
    std::printf("未知场景：%s\n", argv[2]);
    return 1;
  }
  run_all();
  return 0;
}
