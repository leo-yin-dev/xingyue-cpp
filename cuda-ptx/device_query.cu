// device_query.cu — 无 GPU 机器上的三层版本查询与返回值陷阱
// 编译: nvcc -O2 device_query.cu -o device_query
#include <cstdio>
#include <cuda_runtime.h>

int main() {
    int runtime_ver = 0, driver_ver = 0;
    cudaRuntimeGetVersion(&runtime_ver);
    cudaDriverGetVersion(&driver_ver);
    std::printf("cudaRuntimeGetVersion = %d (%d.%d)\n", runtime_ver,
                runtime_ver / 1000, (runtime_ver % 1000) / 10);
    std::printf("cudaDriverGetVersion  = %d\n", driver_ver);

    // 坑一：不检查返回值——count 是 0 还是没被写？
    int count = 0;
    cudaGetDeviceCount(&count);
    std::printf("[naive]   cudaGetDeviceCount -> count=%d\n", count);

    // 正确写法：先填哨兵，看 API 到底写没写；错误码单独接
    count = 12345;
    cudaError_t err = cudaGetDeviceCount(&count);
    std::printf("[checked] err=%d (%s), count=%d\n", err,
                cudaGetErrorString(err), count);

    cudaDeviceProp prop{};
    cudaError_t perr = cudaGetDeviceProperties(&prop, 0);
    std::printf("[prop]    err=%d (%s)\n", perr, cudaGetErrorString(perr));
    return 0;
}
