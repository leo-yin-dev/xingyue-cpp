// divergent.cu：2 路发散 kernel。tid<16 走 then，其余走 else。
// 预期 SASS：@P0 BRA + SSY（分支栈硬件物证），body 两段串行。
__global__ void divergent(int* y) {
  int tid = threadIdx.x;
  if (tid < 16) {
    y[tid] = tid * 2;
  } else {
    y[tid] = tid * 3;
  }
}
