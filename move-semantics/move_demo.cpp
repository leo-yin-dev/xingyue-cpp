// move_demo.cpp
// g++ -std=c++17 -O0 -Wall -Wextra move_demo.cpp -o move_demo && ./move_demo
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

static_assert(std::is_same_v<decltype(std::move(std::declval<std::string&>())),
                             std::string&&>,
              "std::move 的返回类型就是 T&&");

static void dump(const char* tag, const std::string& s) {
    auto p = reinterpret_cast<std::uintptr_t>(s.data());
    auto obj = reinterpret_cast<std::uintptr_t>(&s);
    bool in_object = p >= obj && p < obj + sizeof(s);
    std::printf("%-20s size=%2zu data=%p %s\n", tag, s.size(),
                static_cast<const void*>(s.data()),
                in_object ? "[对象内 SSO]" : "[堆]");
}

struct Buffer {
    char* data = nullptr;
    std::size_t len = 0;

    explicit Buffer(const char* s)
        : data(new char[std::strlen(s) + 1]), len(std::strlen(s)) {
        std::memcpy(data, s, len + 1);
        std::printf("[Buffer ctor] this=%p data=%p len=%zu\n",
                    static_cast<void*>(this), static_cast<void*>(data), len);
    }
    Buffer(const Buffer& other)
        : data(new char[other.len + 1]), len(other.len) {
        std::memcpy(data, other.data, len + 1);
        std::printf("[Buffer copy] this=%p data=%p len=%zu\n",
                    static_cast<void*>(this), static_cast<void*>(data), len);
    }
    Buffer(Buffer&& other) noexcept
        : data(other.data), len(other.len) {
        other.data = nullptr;
        other.len = 0;
        std::printf("[Buffer move] this=%p data=%p len=%zu\n",
                    static_cast<void*>(this), static_cast<void*>(data), len);
    }
    Buffer& operator=(const Buffer&) = delete;
    Buffer& operator=(Buffer&&) = delete;
    ~Buffer() { delete[] data; }
};

struct Widget {
    Widget() = default;
    Widget(const Widget&) { std::puts("  copy"); }
    Widget(Widget&&) { std::puts("  move"); }  // 故意不标 noexcept
};

struct WidgetNoThrow {
    WidgetNoThrow() = default;
    WidgetNoThrow(const WidgetNoThrow&) { std::puts("  copy"); }
    WidgetNoThrow(WidgetNoThrow&&) noexcept { std::puts("  move"); }
};

int main() {
    std::puts("=== 0. std::move 的类型 ===");
    std::puts("static_assert 通过：decltype(std::move(string&)) == string&&");

    std::puts("\n=== 1. 对象大小 ===");
    std::printf("sizeof(std::string)=%zu  sizeof(std::vector<int>)=%zu\n",
                sizeof(std::string), sizeof(std::vector<int>));

    std::puts("\n=== 2. SSO 边界（本机 libstdc++） ===");
    std::string s15(15, 'a');
    std::string s16(16, 'a');
    dump("string(15,'a')", s15);
    dump("string(16,'a')", s16);

    std::puts("\n=== 3. 长字符串 move ===");
    std::string long_src(64, 'L');
    dump("long_src before", long_src);
    const char* old_long = long_src.data();
    std::string long_dst = std::move(long_src);
    dump("long_dst after", long_dst);
    dump("long_src after", long_src);
    std::printf("long_dst.data() == old long_src.data() ? %s\n",
                long_dst.data() == old_long ? "yes" : "no");

    std::puts("\n=== 4. 短字符串 move ===");
    std::string short_src = "hello";
    dump("short_src before", short_src);
    const char* old_short = short_src.data();
    std::string short_dst = std::move(short_src);
    dump("short_dst after", short_dst);
    dump("short_src after", short_src);
    std::printf("short_dst.data() == old short_src.data() ? %s\n",
                short_dst.data() == old_short ? "yes" : "no");

    std::puts("\n=== 5. vector move ===");
    std::vector<int> vec_src(1000000, 7);
    int* old_vec = vec_src.data();
    std::printf("vec_src before: size=%zu data=%p\n", vec_src.size(),
                static_cast<void*>(old_vec));
    std::vector<int> vec_dst = std::move(vec_src);
    std::printf("vec_dst after : size=%zu data=%p same=%s\n", vec_dst.size(),
                static_cast<void*>(vec_dst.data()),
                vec_dst.data() == old_vec ? "yes" : "no");
    std::printf("vec_src after : size=%zu data=%p\n", vec_src.size(),
                static_cast<void*>(vec_src.data()));

    std::puts("\n=== 6. 自定义 Buffer ===");
    Buffer buf_src("0123456789abcdef");
    std::printf("buf_src data=%p len=%zu\n",
                static_cast<void*>(buf_src.data), buf_src.len);
    Buffer buf_dst = std::move(buf_src);
    std::printf("buf_dst data=%p  buf_src data=%p  buf_src len=%zu\n",
                static_cast<void*>(buf_dst.data),
                static_cast<void*>(buf_src.data), buf_src.len);

    std::puts("\n=== 7. const 对象的 move ===");
    const std::string const_src(64, 'C');
    dump("const_src", const_src);
    const char* old_const = const_src.data();
    std::string const_dst = std::move(const_src);
    dump("const_dst", const_dst);
    std::printf("const_dst.data() == old const_src.data() ? %s\n",
                const_dst.data() == old_const ? "yes" : "no");

    std::puts("\n=== 8. vector 扩容：move 是否 noexcept ===");
    {
        std::vector<Widget> v;
        v.reserve(1);
        v.emplace_back();
        std::puts("Widget（move 未标 noexcept）扩容时：");
        v.emplace_back();
    }
    {
        std::vector<WidgetNoThrow> v;
        v.reserve(1);
        v.emplace_back();
        std::puts("WidgetNoThrow（move 标了 noexcept）扩容时：");
        v.emplace_back();
    }
    return 0;
}
