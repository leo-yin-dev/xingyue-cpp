// string_view_fixed.cpp
// g++ -std=c++17 -g -fsanitize=address string_view_fixed.cpp -o sv_good && ./sv_good
#include <cstdio>
#include <string>
#include <string_view>

// string_view 只做“函数参数的视图”：调用期间 owner 一定活着
void print_host(std::string_view line) {
    auto pos = line.find('=');
    std::string_view host = line.substr(pos + 1, 4);
    std::printf("host=%.*s\n", static_cast<int>(host.size()), host.data());
}

// 如果要返回，就返回拥有所有权的 std::string
std::string get_host() {
    std::string config = "host=db01;port=5432";
    auto pos = config.find('=');
    return config.substr(pos + 1, 4);   // 拷贝，生命周期跟着返回值走
}

int main() {
    std::string config = "host=db01;port=5432";
    print_host(config);                  // owner 在 main 里，安全

    std::string host = get_host();       // 返回值拥有内存，安全
    std::printf("host=%s\n", host.c_str());
    return 0;
}
