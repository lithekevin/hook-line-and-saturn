# Prints the bounds of .hlsm files. Usage: python meshinfo.py [prefix ...]
import sys, os, struct, numpy as np
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'Art', 'meshes')
want = sys.argv[1:] or ['']
for f in sorted(os.listdir(root)):
    if not f.endswith('.hlsm') or not any(f.startswith(w) for w in want): continue
    b = open(os.path.join(root, f), 'rb').read()
    n = struct.unpack('<I', b[8:12])[0]
    a = np.frombuffer(b[12:12 + n * 108], dtype=np.dtype([('p', '<f4', 3), ('n', '<f4', 3), ('c', 'u1', 4), ('u', '<f4', 2)]))
    lo, hi = a['p'].min(0), a['p'].max(0)
    print(f"{f[:-5]:28s} {n:6d} tris  x {lo[0]:6.2f}..{hi[0]:5.2f}  y {lo[1]:6.2f}..{hi[1]:5.2f}  z {lo[2]:6.2f}..{hi[2]:5.2f}  uv {a['u'].min(0).round(2)}..{a['u'].max(0).round(2)}")
