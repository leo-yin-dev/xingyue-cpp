// divergent_fat.cu：2 路发散，每路 16 次乘加循环（成本太高，编译器放弃谓词化）。
// 预期 SASS：@P0 BRA + BSSY/BSYNC 串行执行两段循环体。
__global__ void divergent_fat(int* y) {
  int tid = threadIdx.x;
  int s = 1;
  if (tid < 16) {
    for (int i = 0; i < 16; ++i) s = s * 2 + tid;
    y[tid] = s;
  } else {
    for (int i = 0; i < 16; ++i) s = s * 3 + tid;
    y[tid] = s;
  }
}
