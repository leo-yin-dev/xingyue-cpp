// gqa_budget.cpp — 同一模型几何下，MHA / GQA / MQA 的 KV Cache 账单
// 编译: g++ -std=c++17 -O2 -Wall -Wextra -Werror gqa_budget.cpp -o gqa_budget
// 运行: ./gqa_budget
#include <cstdio>

namespace {
struct Scheme { const char* name; long long kv_heads; };

void print_mib(const char* label, long long bytes, long long ref_bytes) {
    double mib = static_cast<double>(bytes) / (1024.0 * 1024.0);
    std::printf("  %-28s %8.1f MiB", label, mib);
    if (ref_bytes > 0)
        std::printf("   (x%.2f of weights)", static_cast<double>(bytes) / static_cast<double>(ref_bytes));
    std::printf("\n");
}
}  // namespace

int main() {
    const long long layers = 24;      // qwen2.5-0.5b: block_count
    const long long head_dim = 64;    // n_embd_head_k = n_embd_head_v = 64
    const long long bytes_per_elem = 2;  // fp16
    const long long kv_sides = 2;        // K 和 V 各一份
    const long long weights_bytes = 469LL * 1024 * 1024;  // Q4_K_M 文件
    const long long ctxs[] = {2048, 32768};

    const Scheme schemes[] = {
        {"MHA (14 KV heads)", 14},
        {"GQA (4 KV heads)", 4},
        {"GQA (2 KV heads, qwen2.5)", 2},
        {"MQA (1 KV head)", 1},
    };

    for (const Scheme& s : schemes) {
        long long per_token = layers * s.kv_heads * head_dim * bytes_per_elem * kv_sides;
        std::printf("%s: %lld B/token (%.1f KiB)\n", s.name, per_token,
                    static_cast<double>(per_token) / 1024.0);
        for (long long ctx : ctxs) {
            char label[64];
            std::snprintf(label, sizeof(label), "ctx=%lldK x %.0f KB/token", ctx / 1024,
                          static_cast<double>(per_token) / 1024.0);
            print_mib(label, per_token * ctx, weights_bytes);
        }
        std::printf("\n");
    }
    return 0;
}
