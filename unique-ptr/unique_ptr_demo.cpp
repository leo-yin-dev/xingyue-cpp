// 手写 unique_ptr：一个指针 + 压缩存储 + 数组特化
// g++ -std=c++17 -Wall -Wextra -O0 unique_ptr_demo.cpp -o unique_ptr_demo
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <utility>

template <class T>
struct DefaultDelete {
    void operator()(T* p) const noexcept { delete p; }
};

template <class T>
struct DefaultDelete<T[]> {
    void operator()(T* p) const noexcept { delete[] p; }
};

template <class T, class D, bool = std::is_empty_v<D> && !std::is_final_v<D>>
struct PtrStorage : private D {
    T* ptr;
    PtrStorage(T* p, D d) noexcept : D(std::move(d)), ptr(p) {}
    D& deleter() noexcept { return *this; }
    const D& deleter() const noexcept { return *this; }
};

template <class T, class D>
struct PtrStorage<T, D, false> {
    T* ptr;
    D del;
    PtrStorage(T* p, D d) noexcept : ptr(p), del(std::move(d)) {}
    D& deleter() noexcept { return del; }
    const D& deleter() const noexcept { return del; }
};

template <class T, class D = DefaultDelete<T>>
class UniquePtrBase : private PtrStorage<T, D> {
    using Base = PtrStorage<T, D>;

public:
    explicit UniquePtrBase(T* p = nullptr) noexcept : Base(p, D{}) {}
    UniquePtrBase(T* p, D d) noexcept : Base(p, std::move(d)) {}
    UniquePtrBase(const UniquePtrBase&) = delete;
    UniquePtrBase& operator=(const UniquePtrBase&) = delete;
    UniquePtrBase(UniquePtrBase&& o) noexcept
        : Base(o.release(), std::move(o.get_deleter())) {}
    UniquePtrBase& operator=(UniquePtrBase&& o) noexcept {
        if (this != &o) {
            reset(o.release());
            this->deleter() = std::move(o.get_deleter());
        }
        return *this;
    }
    ~UniquePtrBase() { reset(); }

    T* release() noexcept {
        T* p = this->ptr;
        this->ptr = nullptr;
        return p;
    }
    void reset(T* p = nullptr) noexcept {
        T* old = this->ptr;
        this->ptr = p;
        if (old) this->deleter()(old);
    }
    T* get() const noexcept { return this->ptr; }
    D& get_deleter() noexcept { return this->deleter(); }
    const D& get_deleter() const noexcept { return this->deleter(); }
    explicit operator bool() const noexcept { return this->ptr != nullptr; }
    void swap(UniquePtrBase& o) noexcept {
        std::swap(this->ptr, o.ptr);
        std::swap(this->deleter(), o.get_deleter());
    }
};

template <class T, class D = DefaultDelete<T>>
class UniquePtr : public UniquePtrBase<T, D> {
    using Base = UniquePtrBase<T, D>;

public:
    using Base::Base;
    T& operator*() const noexcept { return *this->get(); }
    T* operator->() const noexcept { return this->get(); }
};

template <class T, class D>
class UniquePtr<T[], D> : public UniquePtrBase<T, D> {
    using Base = UniquePtrBase<T, D>;

public:
    using Base::Base;
    T& operator[](std::size_t i) const noexcept { return this->get()[i]; }
};

struct Tracked {
    int id;
    Tracked() : id(0) { std::printf("  ctor %d\n", id); }
    explicit Tracked(int i) : id(i) { std::printf("  ctor %d\n", id); }
    ~Tracked() { std::printf("  dtor %d\n", id); }
};

struct FreeDeleter {
    void operator()(int* p) const noexcept { std::free(p); }
};

struct CountDeleter {
    int* calls;
    void operator()(int* p) const noexcept {
        ++*calls;
        std::free(p);
    }
};

void free_int(int* p) noexcept { std::free(p); }

UniquePtr<Tracked> make(bool fail) {
    UniquePtr<Tracked> p(new Tracked(7));
    if (fail) throw std::runtime_error("boom");
    return p;
}

int main() {
    auto no_cap = [](int* p) noexcept { std::free(p); };
    int cap_calls = 0;
    auto with_cap = [&cap_calls](int* p) noexcept {
        ++cap_calls;
        std::free(p);
    };

    std::puts("[1] sizeof 与空删除器 EBO");
    std::printf("UniquePtr<int>                     %zu\n", sizeof(UniquePtr<int>));
    std::printf("UniquePtr<int, FreeDeleter>        %zu\n", sizeof(UniquePtr<int, FreeDeleter>));
    std::printf("UniquePtr<int, void(*)(int*)>      %zu\n", sizeof(UniquePtr<int, void(*)(int*)>));
    std::printf("UniquePtr<int, CountDeleter>       %zu\n", sizeof(UniquePtr<int, CountDeleter>));
    std::printf("UniquePtr<int, lambda(no cap)>     %zu\n", sizeof(UniquePtr<int, decltype(no_cap)>));
    std::printf("UniquePtr<int, lambda(cap int)>    %zu\n", sizeof(UniquePtr<int, decltype(with_cap)>));

    std::puts("[2] 移动：源指针置空");
    {
        UniquePtr<Tracked> a(new Tracked(1));
        UniquePtr<Tracked> b(std::move(a));
        std::printf("  after move: a=%p b->id=%d bool(b)=%d bool(a)=%d\n",
                    (void*)a.get(), b->id, (bool)b, (bool)a);
    }

    std::puts("[3] 数组特化：operator[] 与 delete[]");
    {
        UniquePtr<int[]> arr(new int[4]{1, 2, 3, 4});
        arr[2] = 30;
        std::printf("  arr[2]=%d sizeof(arr)=%zu\n", arr[2], sizeof(arr));
        UniquePtr<Tracked[]> objs(new Tracked[3]);
        objs[1].id = 9;
    }

    std::puts("[4] 自定义删除器");
    {
        int calls = 0;
        UniquePtr<int, CountDeleter> p((int*)std::malloc(sizeof(int)), CountDeleter{&calls});
        *p = 5;
        p.reset();
        std::printf("  CountDeleter calls=%d\n", calls);
        UniquePtr<int, void(*)(int*)> fp((int*)std::malloc(sizeof(int)), free_int);
        *fp = 6;
        UniquePtr<int, decltype(no_cap)> lp((int*)std::malloc(sizeof(int)), no_cap);
        *lp = 8;
        UniquePtr<int, decltype(with_cap)> lc((int*)std::malloc(sizeof(int)), with_cap);
        *lc = 9;
        lc.reset();
        std::printf("  lambda deleter calls=%d\n", cap_calls);
    }

    std::puts("[5] release / reset / 异常安全");
    {
        UniquePtr<Tracked> r(new Tracked(3));
        Tracked* raw = r.release();
        std::printf("  after release: r=%p raw->id=%d\n", (void*)r.get(), raw->id);
        delete raw;
        try {
            make(true);
        } catch (const std::exception& e) {
            std::printf("  caught: %s\n", e.what());
        }
    }

    std::puts("[6] 与 std::unique_ptr 对照");
    {
        std::unique_ptr<int> a = std::make_unique<int>(42);
        std::unique_ptr<int> b = std::move(a);
        std::printf("  std: moved-from=%p value=%d sizeof=%zu\n",
                    (void*)a.get(), *b, sizeof(b));
    }
    return 0;
}
