// kv_bill.cpp — 推理内存四块账速算器（第二季导览篇配套，无依赖，单位统一 MiB）
// build : g++ -std=c++17 -O2 -Wall -Wextra -Werror kv_bill.cpp -o kv_bill
// usage : ./kv_bill --weights 463 --ctx 32768 --kv-kb 12
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

struct Args {
    double weights = 463;   // 常驻权重页，MiB（mmap 按需加载，通常比文件小几 MiB）
    long   ctx     = 32768; // 上下文长度（llama.cpp 的 -c）
    double kv_kb   = 12;    // 每 token 的 KV 字节数，KiB（fp16、GQA 之后；0.5B 为 12）
    double compute = 69;    // ggml 计算缓冲，MiB（实测值）
    double runtime = 42;    // tokenizer/输出/分配器等运行时开销，MiB（实测值）
};

bool parse_double(const char* s, double& v) {
    char* end = nullptr;
    v = std::strtod(s, &end);
    return end != s && *end == '\0';
}

bool parse_long(const char* s, long& v) {
    char* end = nullptr;
    v = std::strtol(s, &end, 10);
    return end != s && *end == '\0';
}

}  // namespace

int main(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; i += 2) {
        const char* opt = argv[i];
        if (i + 1 >= argc) {
            std::fprintf(stderr, "missing value for %s\n", opt);
            return 2;
        }
        const char* val = argv[i + 1];
        bool ok = false;
        if (std::strcmp(opt, "--weights") == 0)      ok = parse_double(val, a.weights);
        else if (std::strcmp(opt, "--ctx") == 0)     ok = parse_long(val, a.ctx);
        else if (std::strcmp(opt, "--kv-kb") == 0)   ok = parse_double(val, a.kv_kb);
        else if (std::strcmp(opt, "--compute") == 0) ok = parse_double(val, a.compute);
        else if (std::strcmp(opt, "--runtime") == 0) ok = parse_double(val, a.runtime);
        else {
            std::fprintf(stderr, "unknown option: %s\n", opt);
            return 2;
        }
        if (!ok) {
            std::fprintf(stderr, "bad value for %s: %s\n", opt, val);
            return 2;
        }
    }

    const double kv = a.kv_kb * static_cast<double>(a.ctx) / 1024.0;
    const double total = a.weights + kv + a.compute + a.runtime;
    std::printf("weights        %6.0f MiB\n", a.weights);
    std::printf("kv cache       %6.0f MiB   (%g KB/token x %ld tokens)\n",
                kv, a.kv_kb, a.ctx);
    std::printf("compute + rt   %6.0f MiB   (%g compute + %g runtime)\n",
                a.compute + a.runtime, a.compute, a.runtime);
    std::printf("total          %6.0f MiB\n", total);
    std::printf("+1K ctx        %6.1f MiB   (KV only)\n", a.kv_kb);
    return 0;
}
