// switch8.cu：8 路 switch。预期 SASS：跳转表（IMAD.WIDE + BRA）或 ISETP 链，
// 8 路 body 串行执行（每路 active 4 lanes）。
__global__ void switch8(int* y) {
  int tid = threadIdx.x;
  switch (tid % 8) {
    case 0: y[tid] = 1; break;
    case 1: y[tid] = 2; break;
    case 2: y[tid] = 3; break;
    case 3: y[tid] = 4; break;
    case 4: y[tid] = 5; break;
    case 5: y[tid] = 6; break;
    case 6: y[tid] = 7; break;
    default: y[tid] = 8; break;
  }
}
