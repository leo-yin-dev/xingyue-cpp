// shared_demo.cu — cvta 不只 global：shared memory 地址也有自己的空间
// 编译: nvcc -ptx variants/shared_demo.cu -o shared_demo.ptx
// 看点: 指向 __shared__ 的指针要 cvta.to.shared.u64 转换；
//       __syncthreads() 变成 bar.sync 0。
#include <cuda_runtime.h>

__global__ void shared_sum(const float* in, float* out) {
    __shared__ float s[256];
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    s[threadIdx.x] = in[i];
    __syncthreads();
    if (threadIdx.x == 0) {
        float v = 0.0f;
        for (int k = 0; k < 256; k++) v += s[k];
        out[blockIdx.x] = v;
    }
}
