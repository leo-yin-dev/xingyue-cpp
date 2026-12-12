#!/usr/bin/env python3
# inspect_ptx.py — 无 GPU 也能读的 PTX 静态分析器
#
# 用法:
#   python3 inspect_ptx.py sample.ptx            # 总览：行数/声明/指令分类
#   python3 inspect_ptx.py sample.ptx --instrs   # 逐条列出指令
#   python3 inspect_ptx.py sample.ptx --opcodes  # 按操作码统计
#
# 口径（与 Day08 文章一致）:
#   - 总行数 = wc -l
#   - 实体行 = 去掉注释、空行后的行
#   - 指令   = 实体行中不属于声明/括号/标签的行
#   - 声明   = .version/.target/.address_size/.entry/.param/.reg/括号/标签
#
# 依赖: 仅 Python 3 标准库。在 4 vCPU / 无 GPU 的 Ubuntu 24.04 上运行。
import re
import sys
from collections import Counter

COMMENT_RE = re.compile(r'^\s*(//|/\*|\*)')
BLANK_RE = re.compile(r'^\s*$')
# 指令第一段: 可选谓词 @!%p1 / @%p1，后跟助记符
INSN_RE = re.compile(r'^\s*(@!?%\w+\s+)?([a-z][a-z0-9_.]*)')
HEADER_KEYS = ('.version', '.target', '.address_size')


def classify(line: str):
    """返回 'comment' | 'blank' | 'header' | 'entry' | 'param' | 'reg' | 'label' | 'brace' | 'instr'"""
    s = line.strip()
    if not s:
        return 'blank'
    if COMMENT_RE.match(s):
        return 'comment'
    if s.startswith('.version') or s.startswith('.target') or s.startswith('.address_size'):
        return 'header'
    if s.startswith('.entry') or s.startswith('.visible .entry'):
        return 'entry'
    if s.startswith('.param'):
        return 'param'
    if s.startswith('.reg'):
        return 'reg'
    if re.match(r'^\$L__\w+:$', s):
        return 'label'
    if s in ('{', '}', '(', ')'):
        return 'brace'
    return 'instr'


def parse_reg_decl(line: str):
    m = re.match(r'\.reg\s+\.(\S+)\s+%(\w+)<(\d+)>', line.strip())
    if m:
        return m.group(1), m.group(2), int(m.group(3))
    return None


def parse_param(line: str):
    m = re.match(r'\.param\s+\.(\S+)\s+(\S+)', line.strip())
    if m:
        return m.group(1), m.group(2)
    return None


def parse_insn(line: str):
    s = line.strip().rstrip(';')
    m = INSN_RE.match(s)
    if not m:
        return None
    pred, opcode = m.group(1), m.group(2)
    return {
        'text': s,
        'opcode': opcode,
        'predicated': bool(pred),
    }


def main():
    path = sys.argv[1]
    flags = sys.argv[2:]
    with open(path, encoding='utf-8', errors='replace') as f:
        lines = f.read().splitlines()

    counts = Counter(classify(l) for l in lines)
    insns = []
    regs = []
    params = []
    header = {}
    entries = []
    for l in lines:
        c = classify(l)
        if c == 'header':
            key = l.strip().split()[0]
            header[key] = l.strip().split(None, 1)[1] if ' ' in l.strip() else ''
        elif c == 'entry':
            entries.append(l.strip())
        elif c == 'param':
            params.append(parse_param(l))
        elif c == 'reg':
            regs.append(parse_reg_decl(l))
        elif c == 'instr':
            insns.append(parse_insn(l))

    n_instr = sum(1 for i in insns if i)
    decl = counts['header'] + counts['entry'] + counts['param'] + counts['reg'] + counts['label'] + counts['brace']
    substantive = counts['instr'] + decl
    total = sum(counts.values())

    print(f"== {path} ==")
    print(f"总行数 (wc -l)      : {total}")
    print(f"  注释行            : {counts['comment']}")
    print(f"  空行              : {counts['blank']}")
    print(f"  实体行            : {substantive}")
    print(f"    指令            : {n_instr}")
    print(f"    声明/括号/标签  : {decl}")
    print(f"头: {header}")
    print(f"entry: {len(entries)} 个 -> {entries[0] if entries else '-'}")
    print(f"param: {len(params)} 个 -> {[p[1] for p in params]}")
    print(f".reg 声明: {len(regs)} 行")
    virt_total = 0
    for typ, name, n in regs:
        print(f"    .{typ} %{name}<{n}>   (虚拟寄存器 {n} 个)")
        virt_total += n
    print(f"    虚拟寄存器合计: {virt_total} 个（这只是声明，真实分配看 ptxas -v）")

    opcodes = Counter(i['opcode'] for i in insns if i)
    print(f"指令按操作码:")
    for op, n in opcodes.most_common():
        print(f"    {op:<14} {n}")

    pred_n = sum(1 for i in insns if i and i['predicated'])
    if pred_n:
        print(f"谓词化指令 (@%p 开头): {pred_n} 条")

    special = ['%tid.', '%ctaid.', '%ntid.', '%laneid.', '%warpid.', '%smid.']
    used_special = [s for s in special if any(s in (i['text'] if i else '') for i in insns)]
    print(f"特殊寄存器: {used_special if used_special else '无'}")

    spaces = ['ld.global', 'st.global', 'ld.shared', 'st.shared', 'ld.param', 'ld.const', 'st.local', 'ld.local']
    used_spaces = [s for s in spaces if any(i and s in i['text'] for i in insns)]
    print(f"状态空间指令: {used_spaces if used_spaces else '无'}")

    notable = ['cvta', 'mad', 'mul.wide', 'mul.lo', 'bra', 'bar.sync', 'setp', 'cvt']
    used_notable = [s for s in notable if any(i and s in i['text'] for i in insns)]
    print(f"值得注意的操作: {used_notable if used_notable else '无'}")

    if '--instrs' in flags:
        print("\n-- 逐条指令 --")
        for i in insns:
            if i:
                print(f"    {i['text']}")
    if '--opcodes' in flags:
        print("\n-- 操作码表 --")
        for op, n in opcodes.most_common():
            print(f"    {op:<14} {n}")


if __name__ == '__main__':
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    main()
