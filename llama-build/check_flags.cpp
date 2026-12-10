// check_flags.cpp — print the CPU features that matter to ggml's CPU backend.
// build: g++ -std=c++17 -O2 -Wall -Wextra -Werror check_flags.cpp -o check_flags
#include <cstdio>
#include <fstream>
#include <string>

namespace {

std::string cpu_model() {
    std::ifstream f("/proc/cpuinfo");
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("model name", 0) == 0) {
            const auto pos = line.find(':');
            if (pos != std::string::npos) return line.substr(pos + 2);
        }
    }
    return "unknown";
}

bool has_flag(const std::string& flag) {
    std::ifstream f("/proc/cpuinfo");
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("flags", 0) != 0) continue;
        return line.find(" " + flag + " ") != std::string::npos ||
               line.find(" " + flag + "\n") != std::string::npos;
    }
    return false;
}

}  // namespace

int main() {
    std::printf("cpu model : %s\n", cpu_model().c_str());
    std::printf("avx2      : %s\n", __builtin_cpu_supports("avx2") ? "yes" : "no");
    std::printf("fma       : %s\n", __builtin_cpu_supports("fma") ? "yes" : "no");
    std::printf("avx512f   : %s\n", __builtin_cpu_supports("avx512f") ? "yes" : "no");
    std::printf("flags     : avx2=%d fma=%d sse4_2=%d\n",
                has_flag("avx2") ? 1 : 0,
                has_flag("fma") ? 1 : 0,
                has_flag("sse4_2") ? 1 : 0);
    std::printf("compiler  : g++ %d.%d\n", __GNUC__, __GNUC_MINOR__);
    return 0;
}
