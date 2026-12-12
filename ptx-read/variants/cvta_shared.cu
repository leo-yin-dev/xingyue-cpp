// cvta_shared.cu — 通用指针指向 shared memory 时，cvta.to.shared 会不会出现
// 编译: nvcc -ptx variants/cvta_shared.cu -o cvta_shared.ptx
// 看点: __syncthreads() 逼编译器真的读写 shared（v1 被常量折叠掉了）；
//       p 是通用指针，看 PTX 里到底用 st.shared 还是 cvta.to.shared。
#include <cuda_runtime.h>

__global__ void cvta_shared(float* out, const float* in) {
    __shared__ float s[32];
    float* p = &s[threadIdx.x];
    *p = in[threadIdx.x];
    __syncthreads();
    out[threadIdx.x] = p[(threadIdx.x + 1) % 32];  // 读邻居，无法常量折叠
}
