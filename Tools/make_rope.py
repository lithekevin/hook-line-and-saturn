# Writes the plainest effect meshes: a unit rope segment (along +X, radius 1) and a unit box for the landing marks.
import os, struct, math
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'Art', 'meshes')

def write(name, tris):
    with open(os.path.join(root, name + '.hlsm'), 'wb') as f:
        f.write(b'HLSM' + struct.pack('<II', 1, len(tris)))
        for t in tris:
            a, b, c = (v[0] for v in t)
            u = [b[i] - a[i] for i in range(3)]; w = [c[i] - a[i] for i in range(3)]
            n = [u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]]
            l = math.sqrt(sum(x * x for x in n)) or 1.0
            for p, uv, nn in t:
                nn = nn or [x / l for x in n]
                f.write(struct.pack('<3f3f4B2f', *p, *nn, 255, 255, 255, 0, *uv))

tris = []
S = 7
for i in range(S):
    a0, a1 = 2 * math.pi * i / S, 2 * math.pi * (i + 1) / S
    n0, n1 = (0, math.cos(a0), math.sin(a0)), (0, math.cos(a1), math.sin(a1))
    p = lambda x, n: (x, n[1], n[2])
    A, B, C, D = (p(0, n0), (i / S, 0), n0), (p(1, n0), (i / S, 1), n0), (p(1, n1), ((i + 1) / S, 1), n1), (p(0, n1), ((i + 1) / S, 0), n1)
    tris += [(A, B, C), (A, C, D)]
write('fx_rope', tris)

tris = []
h = 0.5
for axis in range(3):
    for s in (-1, 1):
        u, v = (axis + 1) % 3, (axis + 2) % 3
        def q(a, b):
            c = [0, 0, 0]; c[axis] = s * h; c[u] = a * h; c[v] = b * h
            return (tuple(c), ((a + 1) / 2, (b + 1) / 2), None)
        k = [q(-1, -1), q(1, -1), q(1, 1), q(-1, 1)]
        if s < 0: k.reverse()
        tris += [(k[0], k[1], k[2]), (k[0], k[2], k[3])]
write('fx_box', tris)
print('ok')
