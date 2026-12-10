import sys
sys.path.insert(0, "/home/ubuntu/llama.cpp/gguf-py")
import numpy as np, struct
from gguf import GGUFReader
from gguf.quants import dequantize

def raw_tensor(path, name):
    r = GGUFReader(path)
    for t in r.tensors:
        if t.name == name:
            return t.data.reshape(-1).view(np.uint8), t.tensor_type
    raise SystemExit("no tensor")

raw4, _ = raw_tensor("/home/ubuntu/models/qwen-q8to-Q4_0.gguf", "blk.0.ffn_down.weight")
raw8, _ = raw_tensor("/home/ubuntu/models/qwen2.5-0.5b-instruct-q8_0.gguf", "blk.0.ffn_down.weight")
blk = raw4[:18]
d = struct.unpack("<e", blk[:2].tobytes())[0]
qs = blk[2:].view(np.uint8)
vals = []
for b in qs:
    lo = (int(b) & 0xF) - 8
    hi = (int(b) >> 4) - 8
    vals.append(lo)
    vals.append(hi)
ref = dequantize(raw8, 8)[:32]
print("scale d =", d)
print("hex:", " ".join(f"{b:02x}" for b in blk))
print("idx  q8_ref      q4_val  q4_dequant   abs_err")
for i in range(10):
    dv = vals[i] * d
    print(f"{i:>3}  {ref[i]:> .6f}  {vals[i]:>3}     {dv:> .6f}   {abs(ref[i]-dv):.6f}")
import numpy as np
errs = [abs(float(ref[i]) - vals[i]*d) for i in range(32)]
print("block max |x| =", float(np.max(np.abs(ref))), " block max err =", max(errs))
print("q range:", min(vals), max(vals))
