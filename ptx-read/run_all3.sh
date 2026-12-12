#!/bin/bash
# run_all3.sh — 第三轮：真溢出、cvta_shared v2、架构 diff、SASS 精确计数
set -u
OUT="${1:-raw}"
mkdir -p "$OUT"
P() { printf '\n===== %s =====\n' "$1"; }

P "37 reg_hog3：64 累加器，ptxas -v"
nvcc -cubin -arch=sm_75 reg_hog3.cu -o "$OUT/reg_hog3.cubin" -Xptxas -v 2>&1 ; echo "exit=$?"

P "38 reg_hog3：-maxrregcount=32"
nvcc -cubin -arch=sm_75 reg_hog3.cu -o "$OUT/reg_hog3-r32.cubin" -maxrregcount=32 -Xptxas -v 2>&1 ; echo "exit=$?"

P "39 reg_hog3：-maxrregcount=24"
nvcc -cubin -arch=sm_75 reg_hog3.cu -o "$OUT/reg_hog3-r24.cubin" -maxrregcount=24 -Xptxas -v 2>&1 ; echo "exit=$?"

P "40 reg_hog3：-maxrregcount=16"
nvcc -cubin -arch=sm_75 reg_hog3.cu -o "$OUT/reg_hog3-r16.cubin" -maxrregcount=16 -Xptxas -v 2>&1 ; echo "exit=$?"

P "41 reg_hog3：cuobjdump -res-usage 对照"
for c in reg_hog3.cubin reg_hog3-r32.cubin reg_hog3-r24.cubin reg_hog3-r16.cubin; do
  echo "---- $c ----"
  cuobjdump -res-usage "$OUT/$c" 2>&1
done

P "42 reg_hog3 的 PTX .reg 声明（虚拟寄存器）"
nvcc -ptx reg_hog3.cu -o "$OUT/reg_hog3.ptx" 2>&1 ; echo "exit=$?"
grep -E '^[[:space:]]*\.reg' "$OUT/reg_hog3.ptx"

P "43 reg_hog3 溢出后的 PTX 里 st.local 长什么样"
nvcc -ptx -arch=sm_75 -maxrregcount=32 reg_hog3.cu -o "$OUT/reg_hog3-r32.ptx" 2>&1 ; echo "exit=$?"
grep -n "local" "$OUT/reg_hog3-r32.ptx" | head -20

P "44 cvta_shared v2"
nvcc -ptx variants/cvta_shared.cu -o "$OUT/cvta_shared.ptx" 2>&1 ; echo "exit=$?"
grep -v '^//' "$OUT/cvta_shared.ptx" | grep -v '^$'

P "45 sm_52 vs sm_90 PTX diff（Day08 作业的精确答案）"
diff "$OUT/vecadd-sm_52.ptx" "$OUT/vecadd-sm_90.ptx" ; echo "diff exit=$?"

P "46 sm_75 cubin 的 SASS 精确指令数（含/不含尾部 BRA）"
cuobjdump -sass "$OUT/vecadd-sm75.cubin" | grep -cE '^\s+/\*[0-9a-f]{4}\*/'
echo "-- 去掉尾部 BRA(0xf0): --"
cuobjdump -sass "$OUT/vecadd-sm75.cubin" | grep -E '^\s+/\*[0-9a-f]{4}\*/' | grep -v '0xf0' | wc -l

P "47 ptxas 对 -G 调试版 PTX 的寄存器报告"
nvcc -ptx -G vecadd.cu -o "$OUT/vecadd-G.ptx" 2>&1
ptxas -v -arch=sm_75 "$OUT/vecadd-G.ptx" -o "$OUT/vecadd-G.cubin" 2>&1 ; echo "exit=$?"

P "ALL3 DONE"
