// vecadd.cu — 最小可编译 CUDA：主机端在无 GPU 机器上会报错，
// 但 nvcc -ptx 只做编译，不需要任何 GPU。
// 编译: nvcc -O2 vecadd.cu -o vecadd      （可链接，运行时会报 no device）
// 只要 PTX: nvcc -ptx vecadd.cu -o vecadd.ptx
#include <cstdio>
#include <cuda_runtime.h>

__global__ void vecadd(const float* a, const float* b, float* c, int n) {
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n) c[i] = a[i] + b[i];
}

int main() {
    const int n = 1 << 20;
    float *a = nullptr, *b = nullptr, *c = nullptr;
    cudaMalloc(&a, n * sizeof(float));
    cudaMalloc(&b, n * sizeof(float));
    cudaMalloc(&c, n * sizeof(float));
    vecadd<<<(n + 255) / 256, 256>>>(a, b, c, n);
    cudaError_t err = cudaDeviceSynchronize();
    std::printf("launch -> %s\n", cudaGetErrorString(err));
    return 0;
}
