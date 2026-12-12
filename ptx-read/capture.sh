#!/bin/bash
# capture.sh — 把全部实验按「一命令一文件」重跑，输出归档到 raw/（供素材站 raw/ 使用）
set -u
OUT="${1:-raw}"
mkdir -p "$OUT"
R() { # R <文件名> <命令...>
  local f="$OUT/$1"; shift
  { echo "\$ $*"; "$@"; echo "exit=$?"; } > "$f" 2>&1
}
R 01-nvcc-ptx.txt sh -c 'nvcc -ptx vecadd.cu -o raw/vecadd.ptx && wc -l raw/vecadd.ptx'
R 02-inspect-ptx.txt python3 inspect_ptx.py raw/vecadd.ptx
R 03-ptxas-cubin.txt sh -c 'ptxas -arch=sm_75 raw/vecadd.ptx -o raw/vecadd-sm75.cubin && ls -l raw/vecadd-sm75.cubin'
R 04-ptxas-v.txt sh -c 'ptxas -v -arch=sm_75 raw/vecadd.ptx -o raw/vecadd-sm75.cubin'
R 05-cuobjdump-sass.txt cuobjdump -sass raw/vecadd-sm75.cubin
R 06-sass-count.txt sh -c 'echo "含尾部BRA: $(cuobjdump -sass raw/vecadd-sm75.cubin | grep -cE "\s+/\*[0-9a-f]{4}\*/")"; echo "不含尾部BRA: $(cuobjdump -sass raw/vecadd-sm75.cubin | grep -E "\s+/\*[0-9a-f]{4}\*/" | grep -cv "0xf0")"'
R 07-nvcc-cubin.txt sh -c 'nvcc -cubin vecadd.cu -o raw/vecadd-fatbin.cubin && ls -l raw/vecadd-fatbin.cubin'
R 08-cuobjdump-ptx-cubin.txt sh -c 'cuobjdump -ptx raw/vecadd-fatbin.cubin; echo "---上面为空=裸 cubin 不含 PTX---"'
R 09-cuobjdump-list-text.txt cuobjdump --list-text raw/vecadd-fatbin.cubin
R 10-nvcc-fatbin.txt sh -c 'nvcc -fatbin vecadd.cu -o raw/vecadd.fatbin && ls -l raw/vecadd.fatbin'
R 11-cuobjdump-ptx-fatbin.txt cuobjdump -ptx raw/vecadd.fatbin
R 12-nvcc-link.txt sh -c 'nvcc -O2 vecadd.cu -o raw/vecadd && ls -l raw/vecadd'
R 13-cuobjdump-ptx-linked.txt cuobjdump -ptx raw/vecadd
R 14-arch-sm52.txt python3 inspect_ptx.py raw/vecadd-sm_52.ptx
R 15-arch-sm90.txt python3 inspect_ptx.py raw/vecadd-sm_90.ptx
R 16-arch-diff.txt sh -c 'diff raw/vecadd-sm_52.ptx raw/vecadd-sm_90.ptx; echo "diff exit=$?"'
R 17-nvcc-G.txt sh -c 'nvcc -ptx -G vecadd.cu -o raw/vecadd-G.ptx && wc -l raw/vecadd-G.ptx'
R 18-ptxas-v-G.txt sh -c 'ptxas -v -arch=sm_75 raw/vecadd-G.ptx -o raw/vecadd-G.cubin'
R 19-variant-else.txt sh -c 'nvcc -ptx variants/vecadd_else.cu -o raw/vecadd_else.ptx && grep -v "^//" raw/vecadd_else.ptx | grep -v "^$"'
R 20-variant-unsigned.txt sh -c 'nvcc -ptx variants/vecadd_unsigned.cu -o raw/vecadd_unsigned.ptx && grep -v "^//" raw/vecadd_unsigned.ptx | grep -v "^$"'
R 21-variant-types.txt sh -c 'nvcc -ptx variants/vecadd_types.cu -o raw/vecadd_types.ptx && grep -v "^//" raw/vecadd_types.ptx | grep -v "^$"'
R 22-variant-i64.txt sh -c 'nvcc -ptx variants/vecadd_i64.cu -o raw/vecadd_i64.ptx && grep -v "^//" raw/vecadd_i64.ptx | grep -v "^$"'
R 23-variant-shared.txt sh -c 'nvcc -ptx variants/shared_demo.cu -o raw/shared_demo.ptx && grep -v "^//" raw/shared_demo.ptx | grep -v "^$"'
R 24-variant-cvta-shared.txt sh -c 'nvcc -ptx variants/cvta_shared.cu -o raw/cvta_shared.ptx && grep -v "^//" raw/cvta_shared.ptx | grep -v "^$"'
R 25-reg-hog.txt sh -c 'nvcc -cubin -arch=sm_75 reg_hog.cu -o raw/reg_hog.cubin -Xptxas -v'
R 26-reg-hog-r32.txt sh -c 'nvcc -cubin -arch=sm_75 reg_hog.cu -o raw/reg_hog-r32.cubin -maxrregcount=32 -Xptxas -v'
R 27-reg-hog-r16.txt sh -c 'nvcc -cubin -arch=sm_75 reg_hog.cu -o raw/reg_hog-r16.cubin -maxrregcount=16 -Xptxas -v'
R 28-reg-hog3.txt sh -c 'nvcc -cubin -arch=sm_75 reg_hog3.cu -o raw/reg_hog3.cubin -Xptxas -v'
R 29-reg-hog3-r32.txt sh -c 'nvcc -cubin -arch=sm_75 reg_hog3.cu -o raw/reg_hog3-r32.cubin -maxrregcount=32 -Xptxas -v'
R 30-reg-hog3-r24.txt sh -c 'nvcc -cubin -arch=sm_75 reg_hog3.cu -o raw/reg_hog3-r24.cubin -maxrregcount=24 -Xptxas -v'
R 31-reg-hog3-r16.txt sh -c 'nvcc -cubin -arch=sm_75 reg_hog3.cu -o raw/reg_hog3-r16.cubin -maxrregcount=16 -Xptxas -v'
R 32-reg-hog3-res-usage.txt sh -c 'for c in reg_hog3.cubin reg_hog3-r32.cubin reg_hog3-r24.cubin reg_hog3-r16.cubin; do echo "---- $c ----"; cuobjdump -res-usage raw/$c; done'
R 33-reg-hog3-ptx-regs.txt sh -c 'nvcc -ptx reg_hog3.cu -o raw/reg_hog3.ptx && grep -E "^[[:space:]]*\.reg" raw/reg_hog3.ptx'
R 34-vecadd-res-usage.txt cuobjdump -res-usage raw/vecadd-sm75.cubin
R 35-reg-hog2.txt sh -c 'nvcc -cubin -arch=sm_75 reg_hog2.cu -o raw/reg_hog2.cubin -Xptxas -v'
echo "CAPTURE DONE"; ls "$OUT" | head -50
