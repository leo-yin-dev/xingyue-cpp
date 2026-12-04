// string_view_dangling.cpp
// g++ -std=c++17 -g -fsanitize=address string_view_dangling.cpp -o sv_bad && ./sv_bad
#include <cstdio>
#include <string>
#include <string_view>

// 从配置行里取 host，看着很“零拷贝”
std::string_view get_host() {
    std::string config = "host=db01;port=5432";   // 19 字符 + '\0' = 20 字节，堆上分配
    auto pos = config.find('=');
    return std::string_view(config).substr(pos + 1, 4);  // 指向 config 的堆缓冲区
}

int main() {
    std::string_view host = get_host();   // config 已析构，缓冲区已释放
    volatile char first = host[0];        // 触发一次真实读取
    std::printf("host=%.*s (first=%c)\n", static_cast<int>(host.size()),
                host.data(), first);
    return 0;
}
