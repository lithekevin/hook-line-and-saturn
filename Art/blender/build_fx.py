"""Resource chunks and effect meshes.

blender --background --factory-startup --python build_fx.py -- [model names] [sheets | sheet:<name>]

Chunks: about 0.22 m radius, centred on the origin, under 80 triangles.
Effect meshes marked with uv() carry real texture coordinates instead of roughness and metal; they are plain white with
glow 1, so that a material can give them any colour. u runs around (or across), v from the start or the middle outwards.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from homeprops import *

MODELS = {}
BUDGET = 80
PURE = (1.0, 1.0, 1.0)  # the palette white is a little warm; effects are tinted in the game


def model(fn):
    def build():
        m = fn()
        n = len(m.bake())
        if fn.__name__.startswith("chunk_") and n >= BUDGET:
            print("AUDIT %s: %d triangles, budget is under %d" % (fn.__name__, n, BUDGET))
        return m
    MODELS[fn.__name__] = build
    return build


def chunk(name, seed):
    m = Model(name, seed)
    m.ao, m.ao_dist = 0.35, 0.30
    return m


def raw(m, polys, c, mat=MATTE, glow=0.0, smooth=False):
    bv, bf = m._snap()
    for p in polys:
        m.bm.faces.new([m.bm.verts.new(Vector(q)) for q in p])
    return m._add(bv, bf, c, mat, glow, smooth)


def pebble(m, at, r, n, seed, cols, mat=SATIN, glow=0.25, flat=1.0):
    """Angular nugget: hull of points spread over a sphere; faces pick one of cols."""
    rr = random.Random(seed)
    pts = []
    for i in range(n):
        z = 1 - 2 * (i + 0.5) / n
        a = i * 2.399963 + rr.uniform(-0.3, 0.3)
        q = r * rr.uniform(0.86, 1.08)
        s = math.sqrt(1 - z * z)
        pts.append((q * s * math.cos(a), q * s * math.sin(a), q * z * flat))
    p = m.hull(pts, cols[0], mat, glow)
    p.paint(lambda c, nn: shade(col(rr.choice(cols)), rr.uniform(0.92, 1.08) * (0.92 + 0.12 * nn.z)))
    p.move(*at)
    return p


# ---------------------------------------------------------------- chunks
@model
def chunk_ore():
    """Orange nugget with two smaller ones stuck to it."""
    m = chunk("chunk_ore", 1)
    pebble(m, (-0.02, 0.02, 0.01), 0.185, 13, 5, ("ore", "ore", "#FFB667", "#C9602A"))
    pebble(m, (0.13, -0.09, -0.07), 0.095, 8, 8, ("#FFB667", "ore", "#FFD08A"))
    pebble(m, (-0.05, -0.12, 0.11), 0.075, 8, 3, ("#C9602A", "ore", "#A64A22"))
    return m


@model
def chunk_ice():
    """Ice cubes."""
    m = chunk("chunk_ice", 2)
    p = m.box((0.285, 0.285, 0.285), (0, 0, 0), (0, 0, 0), "ice", GLASS, 0.25, 0.042)
    p.paint("#C9F1FC", where=lambda c, n: 0.5 < max(abs(n.x), abs(n.y), abs(n.z)) < 0.95)
    p.paint("#4FB4DE", where=lambda c, n: n.z < -0.9 or n.x < -0.9)
    p.paint("#A9E6F8", where=lambda c, n: n.z > 0.9)
    p.rotate(28, 22, 15)
    q = m.box((0.138, 0.138, 0.138), (0, 0, 0), (0, 0, 0), "ice_pale", GLASS, 0.25)
    q.paint("ice", where=lambda c, n: abs(n.x) > 0.5)
    q.rotate(-20, 35, 50).move(0.120, -0.108, -0.080)
    m.box((0.012, 0.050, 0.130), (0, 0, 0), (0, 0, 0), "white", GLASS, 0.5).move(0.138, 0.075, 0.030).rotate(28, 22, 15)
    return m


@model
def chunk_alloy():
    """Fat bolt with its nut."""
    m = chunk("chunk_alloy", 3)
    shiny = (0.30, 0.45)
    parts = [m.lathe([(0, 0.125), (0.115, 0.125), (0.150, 0.150), (0.150, 0.225), (0, 0.225)], c="#CDD4EE", mat=shiny, glow=0.25, n=6),
             m.lathe([(0, -0.225), (0.062, -0.225), (0.062, 0.13)], c="#97A1CC", mat=shiny, glow=0.25, n=6)]
    nut = m.lathe([(0, -0.130), (0.128, -0.130), (0.128, -0.030), (0, -0.030)], (0, 0, 0), (0, 0, 22), "#F1F4FF", shiny, 0.25, 6)
    parts.append(nut)
    vary(parts[0], 0.06, 2)
    vary(nut, 0.05, 3)
    for p in parts:
        p.rotate(ry=38, rx=-24)
    return m


@model
def chunk_crystal():
    """Pink double-ended crystals."""
    m = chunk("chunk_crystal", 4)
    base = col("crystal")
    rr = random.Random(3)

    def double(r, up, down, at, rot, n):
        g = m.lathe([(0, -down), (r, -down * 0.12), (r * 0.92, up * 0.24), (0, up)], at, rot, "crystal", GLOSS, 0.30, n)
        g.paint(lambda c, nn: mix(shade(base, 0.85), shade(base, 1.5), rr.random()))
    double(0.095, 0.255, 0.215, (0.0, 0.0, 0.0), (0, 12, 0), 6)
    double(0.055, 0.150, 0.110, (0.095, -0.055, -0.035), (-14, 48, 0), 5)
    double(0.050, 0.135, 0.105, (-0.090, 0.045, -0.045), (20, -46, 0), 4)
    return m


@model
def chunk_life():
    """Glowing seed that has already started."""
    m = chunk("chunk_life", 5)
    pod = m.lathe([(0, -0.215), (0.090, -0.180), (0.150, -0.070), (0.118, 0.045), (0.045, 0.100), (0, 0.108)], c="life", mat=SATIN, glow=0.35, n=7)
    lo, hi = col("#4E9E45"), col("#D6F58A")
    pod.paint(lambda c, n: mix(lo, hi, max(0.0, min(1.0, (c.z + 0.17) / 0.24)) if int((math.degrees(math.atan2(c.y, c.x)) % 360) // 51.43) % 2 else 0.35))
    a, b = Vector((0, 0, 0.09)), Vector((0.012, 0, 0.150))
    lo_, hi_ = [a + polar(0.015, 120 * k) for k in range(3)], [b + polar(0.011, 120 * k) for k in range(3)]
    raw(m, [[lo_[k], lo_[(k + 1) % 3], hi_[(k + 1) % 3], hi_[k]] for k in range(3)], "#B9EE6A", MATTE, 0.3)
    for az, L, w in ((-60, 0.150, 0.095), (125, 0.125, 0.080)):
        d, s = polar(0.85, az, 0.55).normalized(), polar(1, az + 90)
        m0, tip = b + d * L * 0.55, b + d * L + Vector((0, 0, -0.012))
        l, r = m0 + s * w / 2 + Vector((0, 0, 0.016)), m0 - s * w / 2 + Vector((0, 0, 0.016))
        k, o = Vector((0, 0, -0.006)), b - Vector((0, 0, 0.014))
        raw(m, [[o, r, tip], [o, tip, l], [o + k, tip + k, r + k], [o + k, l + k, tip + k]], "#C9F573", MATTE, 0.35)
    return m


@model
def chunk_weird():
    """Nobody knows what this is. It has a propeller."""
    m = chunk("chunk_weird", 6)
    b = m.lathe([(0, -0.185), (0.125, -0.150), (0.178, -0.040), (0.130, 0.085), (0, 0.135)], c="#9B6BE8", mat=GLOSS, glow=0.22, n=7)
    vary(b, 0.05, 4)
    b.paint("#5FD9C4", where=lambda c, n: c.z < -0.09 and int((math.degrees(math.atan2(c.y, c.x)) % 360) // 51.43) % 2)
    d = Vector((1, 0, 0.18)).normalized()
    o = Vector((0.142, 0, 0.022))
    m.lathe([(0.088, -0.018), (0.070, 0.030), (0, 0.040)], o, aim_z(d), "white", GLOSS, 0.35, 6)
    look = (d + Vector((0, 0.22, 0.20))).normalized()
    m.lathe([(0.036, 0), (0, 0.018)], o + d * 0.034 + Vector((0, 0.013, 0.012)), aim_z(look), "ink", GLOSS, 0, 5)
    hub = Vector((0, 0, 0.205))
    lo, hi = [Vector((0, 0, 0.125)) + polar(0.012, 120 * k) for k in range(3)], hub + Vector((0, 0, 0.022))
    raw(m, [[lo[k], lo[(k + 1) % 3], hi] for k in range(3)], "brass", METAL, 0.1)
    for az, c in ((25, "coral"), (205, "stardust")):
        q, s = polar(1, az), polar(1, az + 90)
        t = Vector((0, 0, 0.016))
        v = [hub, hub + q * 0.085 + s * 0.042 + t, hub + q * 0.180 + s * 0.012, hub + q * 0.095 - s * 0.036 - t]
        k = Vector((0, 0, -0.005))
        raw(m, [[v[0], v[3], v[2]], [v[0], v[2], v[1]], [v[0] + k, v[2] + k, v[3] + k], [v[0] + k, v[1] + k, v[2] + k]], c, SATIN, 0.3)
    return m


# ---------------------------------------------------------------- effects without texture coordinates
@model
def fx_shard():
    """Splinter, 0.5 long, near white: tint it."""
    m = Model("fx_shard", 10)
    m.ao = 0.2
    p = m.hull([(-0.25, 0.004, 0.0), (-0.09, 0.052, 0.018), (-0.06, -0.058, -0.012), (-0.02, 0.006, -0.040), (0.05, 0.048, -0.022), (0.10, -0.040, 0.026), (0.04, 0.012, 0.046), (0.25, 0.012, 0.004)], "white", SATIN)
    rr = random.Random(2)
    p.paint(lambda c, n: shade((1.0, 1.0, 1.0), rr.uniform(0.80, 1.0)))
    return m


@model
def fx_puff():
    """Lumpy ball of smoke, unit radius, near white: tint it."""
    m = Model("fx_puff", 11)
    m.ao = 0
    p = m.ball(1.0, (0, 0, 0), "white", MATTE, 0, 2, smooth=True)
    off = Vector((3.1, -7.4, 1.9))
    p.displace(lambda q: q.normalized() * (1.0 + 0.16 * noise.noise(q.normalized() * 1.7 + off)))
    k = 1.0 / max(v.co.length for v in m.bm.verts)
    for v in m.bm.verts:
        v.co *= k
    m.bm.normal_update()
    lo = (0.80, 0.82, 0.90)
    m.vcol = lambda co, n, c: mix(lo, (1.0, 1.0, 1.0), 0.5 + 0.5 * n.z)
    return m


@model
def fx_star():
    """Chunky star, unit radius, facing +X."""
    m = Model("fx_star", 12)
    m.ao = 0.2
    pts = star2d(1.0, 0.50, 5, 90)
    k = len(pts)
    rim = lambda s, x: [Vector((x, a * s, b * s)) for a, b in pts]
    f0, f1, b0, b1 = rim(1.0, 0.085), rim(0.80, 0.20), rim(1.0, -0.085), rim(0.80, -0.20)
    polys = [[b0[i], b0[(i + 1) % k], f0[(i + 1) % k], f0[i]] for i in range(k)]
    side = [[f0[i], f0[(i + 1) % k], f1[(i + 1) % k], f1[i]] for i in range(k)] + [[b0[(i + 1) % k], b0[i], b1[i], b1[(i + 1) % k]] for i in range(k)]
    face = [[f1[i], f1[(i + 1) % k], Vector((0.32, 0, 0))] for i in range(k)] + [[b1[(i + 1) % k], b1[i], Vector((-0.32, 0, 0))] for i in range(k)]
    raw(m, polys, "#F0A92C", SATIN, 0.45)
    raw(m, side, "#FFC94A", SATIN, 0.5)
    p = raw(m, face, "stardust", SATIN, 0.55)
    p.paint(lambda c, n: "#FFE389" if n.y > 0 else "#FFD25E")
    return m


# ---------------------------------------------------------------- effects with texture coordinates
def uv(name, seed):
    m = Model(name, seed)
    m.real_uv, m.ao = True, 0
    return m


def grid(m, P, nu, nv, flip=False, centre=False, smooth=False):
    """Skin over P(u, v): u goes round and closes on itself, v goes along. centre: the first ring is a single point."""
    bv, bf = m._snap()
    mid = m.bm.verts.new(P(0, 0)) if centre else None
    V = [[(mid if centre and j == 0 else m.bm.verts.new(P(i / nu, j / nv))) for j in range(nv + 1)] for i in range(nu)]
    coords = []
    for i in range(nu):
        for j in range(nv):
            q = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
            t = [(a / nu, b / nv) for a, b in q]
            if centre and j == 0:
                q, t = [q[0], q[2], q[3]], [((i + 0.5) / nu, 0.0), t[2], t[3]]
            if flip:
                q, t = q[::-1], t[::-1]
            coords.append((m.bm.faces.new([V[a % nu][b] for a, b in q]), t))
    for f, t in coords:
        for loop, w in zip(f.loops, t):
            loop[m.luv].uv = w
    return m._add(bv, bf, PURE, MATTE, 1.0, smooth)


@model
def fx_quad():
    """1 x 1 in the YZ plane, facing +X. u along +Y, v along +Z."""
    m = uv("fx_quad", 20)
    bv, bf = m._snap()
    c = [(0, 0), (1, 0), (1, 1), (0, 1)]
    f = m.bm.faces.new([m.bm.verts.new((0, a - 0.5, b - 0.5)) for a, b in c])
    for loop, w in zip(f.loops, c):
        loop[m.luv].uv = w
    m._add(bv, bf, PURE, MATTE, 1.0, False)
    return m


@model
def fx_ring():
    m = uv("fx_ring", 21)
    P = lambda u, v: polar(0.75 + 0.25 * v, 360 * u)
    grid(m, P, 64, 1, flip=True)
    grid(m, P, 64, 1)
    return m


@model
def fx_disc():
    """Faces up only."""
    m = uv("fx_disc", 22)
    grid(m, lambda u, v: polar(v, 360 * u), 48, 4, flip=True, centre=True)
    return m


@model
def fx_beam():
    m = uv("fx_beam", 23)
    P = lambda u, v: Vector((v, (0.02 + 0.20 * v) * math.cos(TAU * u), (0.02 + 0.20 * v) * math.sin(TAU * u)))
    grid(m, P, 20, 1, smooth=True)
    grid(m, P, 20, 1, flip=True, smooth=True)
    return m


@model
def fx_tail():
    m = uv("fx_tail", 24)

    def P(u, v):
        a = TAU * u
        r = 0.5 + 0.15 * v + 0.055 * v * math.sin(5 * a + 4.0 * v) + 0.030 * v * math.sin(3 * a - 7.0 * v)
        return Vector((-v, r * math.cos(a) + 0.035 * v * math.sin(5.5 * v), r * math.sin(a) + 0.035 * v * math.cos(4.5 * v)))
    grid(m, P, 20, 10, flip=True, smooth=True)
    grid(m, P, 20, 10, smooth=True)
    return m


# ---------------------------------------------------------------- sheets
VIEW, BACK = (1.0, -0.62, 0.55), (-1.0, 0.72, 0.42)
CHUNKS = ["chunk_ore", "chunk_ice", "chunk_alloy", "chunk_crystal", "chunk_life", "chunk_weird"]
FX = ["fx_shard", "fx_puff", "fx_star", "fx_quad", "fx_ring", "fx_disc", "fx_beam", "fx_tail"]
SHEETS = {
    "chunks": lambda: sheet("home_chunks.png", CHUNKS, 6, 380, VIEW),
    "chunks_back": lambda: sheet("home_chunks_back.png", CHUNKS, 6, 380, BACK),
    "chunks_small": lambda: sheet("home_chunks_small.png", CHUNKS, 6, 90, VIEW),
    "fx": lambda: sheet("home_fx.png", FX, 4, 420, VIEW),
}

if __name__ == "__main__":
    run(MODELS, SHEETS, {}, None)
