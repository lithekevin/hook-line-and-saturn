"""Small props shared by the machines and the decor: stones, planks, barrels, crates, gauges, bunting, plants."""
from homekit import *

NAVY, NAVY_L = "#3B4672", "#56639A"
LEATHER, LEATHER_D = "#8A5533", "#5E3822"
WARM = "#FFC861"  # lamp light; paler colours burn out to white once they glow
ROPE, ROPE_D = "#D8B47C", "#A87C48"
BRICKS = ("#B7603F", "#C67350", "#A5523A", "#D08760")
SOIL = "#7A5238"


def wall(az):
    """Rotation for slab() so that its outline stands upright and faces azimuth az."""
    return (90, 0, az + 90)


# ---------------------------------------------------------------- ground works
def disc_profile(r, z, steps=4):
    """Flat top with inner rings, so that the baked shading has points to work with."""
    return [(r * (1 - i / steps), z) for i in range(steps + 1)]


def stones(m, at, r, z0, z1, n, depth=0.34, seed=1, c=("rock", "rock_light", "#8A7D72", "#B0A291"), bevel=0.045, skip=None, wob=0.03):
    """A ring of chunky foundation stones."""
    rr = random.Random(seed)
    at = Vector(at)
    for i in range(n):
        a = 360.0 * (i + rr.uniform(-0.12, 0.12)) / n
        if skip and skip(a):
            continue
        w = TAU * r / n * rr.uniform(0.86, 0.98)
        h = (z1 - z0) + rr.uniform(-wob, wob)
        p = m.box((depth, w, h), at + polar(r - depth / 2 + rr.uniform(-wob, wob), a, z0 + h / 2), (0, 0, a), rr.choice(c), MATTE, 0, bevel)
        vary(p, 0.04, seed * 31 + i)


def deck(m, at, r, z, w=0.2, t=0.07, c="wood", hole=0.0, seed=1, rot=0.0, gap=0.012, limit=None):
    """Round deck of planks along X. limit(y) can shorten them: returns (x0, x1)."""
    rr = random.Random(seed)
    n = int(round(2 * r / w))
    for i in range(n):
        y = -r + (i + 0.5) * 2 * r / n
        far = max(abs(y) - 0.0, 0.0)
        L = math.sqrt(max(0.0, r * r - far * far))
        x0, x1 = (-L, L) if limit is None else limit(y)
        spans = [(x0, x1)]
        if hole and abs(y) < hole:
            q = math.sqrt(hole * hole - y * y)
            spans = [(x0, -q), (q, x1)]
        for a, b in spans:
            if b - a < 0.08:
                continue
            p = m.box((b - a, 2 * r / n - gap, t), (0, 0, 0), (0, 0, 0), tone(c, 0.12, rr), MATTE)
            p.move((a + b) / 2, y, z - t / 2 + rr.uniform(-0.006, 0.006)).rotate(rz=rot).move(*at)


def plank_wall(m, a, b, z0, z1, n, c, t=0.05, seed=1, gap=0.012, amt=0.08):
    """Upright boards between two ground points; z0 and z1 may be functions of the position 0..1."""
    rr = random.Random(seed)
    a, b = Vector(a), Vector(b)
    d = (b - a)
    L = d.length
    ang = math.degrees(math.atan2(d.y, d.x))
    for i in range(n):
        f = (i + 0.5) / n
        lo = z0(f) if callable(z0) else z0
        hi = z1(f) if callable(z1) else z1
        for l, h in (zip(lo, hi) if isinstance(lo, (list, tuple)) else ((lo, hi),)):
            q = a.lerp(b, f)
            m.box((L / n - gap, t + rr.uniform(-0.006, 0.006), h - l), (q.x, q.y, (l + h) / 2), (0, 0, ang), tone(c, amt, rr), MATTE)


# ---------------------------------------------------------------- containers
def barrel(m, at, r=0.22, h=0.52, c="wood", rot=(0, 0, 0), lid=True, seed=1, hoop="steel_dark"):
    prof = [(0, 0), (r * 0.84, 0), (r * 0.96, h * 0.25), (r, h * 0.5), (r * 0.96, h * 0.75), (r * 0.84, h), (r * 0.76, h), (r * 0.76, h - 0.035), (0, h - 0.035)]
    p = m.lathe(prof, at, rot, c, MATTE, 0, 12)
    p._alive()
    rr = random.Random(seed)
    tones = [tone(c, 0.13, rr) for _ in range(12)]
    n = len(prof) - 1
    for i, f in enumerate(p.faces):
        ce = f.calc_center_median() - Vector(at)
        k = int((math.degrees(math.atan2(ce.y, ce.x)) % 360) // 30)
        f[m.lcol] = Vector(tones[k])
    if not lid:
        p.paint("#3A2A22", where=lambda ce, nn: nn.z > 0.9 and math.hypot(ce.x - at[0], ce.y - at[1]) < r * 0.7)
    for z in (0.14, 0.86):
        q = r * (0.90 if z in (0.14, 0.86) else 1.0) + 0.012
        b = m.lathe([(q - 0.03, h * z - 0.022), (q, h * z - 0.022), (q + 0.004, h * z + 0.022), (q - 0.03, h * z + 0.022)], (0, 0, 0), (0, 0, 0), hoop, METAL, 0, 12)
        b.rotate(*rot).move(*at)
    return p


def crate(m, at, s=0.44, rz=0.0, c="wood_light", frame="wood", h=None, open_top=False, seed=1):
    """Slatted fish crate standing on at."""
    h = h or s * 0.8
    rr = random.Random(seed)
    at = Vector(at)
    parts = [m.box((s - 0.05, s - 0.05, h - (0.10 if open_top else 0.03)), (0, 0, (h - (0.10 if open_top else 0.03)) / 2 + 0.005), c="wood_dark")]
    k = 3
    for side in range(4):
        for i in range(k):
            z = (i + 0.5) * h / k
            q = m.box((s - 0.104, 0.022, h / k - 0.022), (0, -s / 2 + 0.012, z), c=tone(c, 0.10, rr))  # ends stop at the posts: baked shading lives in the corners
            parts.append(q.rotate(rz=90 * side))
        q = m.box((0.05, 0.034, h), (s / 2 - 0.025, -s / 2 + 0.008, h / 2), c=tone(frame, 0.06, rr))
        parts.append(q.rotate(rz=90 * side))
        q = m.box((0.05, 0.034, h - 0.006), (-s / 2 + 0.025, -s / 2 + 0.008, h / 2 - 0.003), c=tone(frame, 0.06, rr))
        parts.append(q.rotate(rz=90 * side))
    if not open_top:
        for i in range(3):
            parts.append(m.box((s + 0.006, s / 3 - 0.016, 0.024), (0, -s / 2 + (i + 0.5) * s / 3, h), c=tone(c, 0.10, rr)))
    for p in parts:
        p.rotate(rz=rz).move(*at)


def bucket(m, at, r=0.13, h=0.2, c="steel", rim="steel_light", fill=None, glow=0.0):
    p = m.lathe([(0, 0), (r * 0.78, 0), (r, h), (r * 1.06, h), (r * 1.06, h + 0.015), (r * 0.94, h + 0.015), (r * 0.90, h * 0.78), (0, h * 0.78)], at, (0, 0, 0), c, METAL, 0, 12)
    p.paint(rim, where=lambda ce, n: ce.z > at[2] + h - 0.002)
    p.paint(fill or "#2A2F45", glow=glow, where=lambda ce, n: n.z > 0.9 and math.hypot(ce.x - at[0], ce.y - at[1]) < r * 0.8)
    hd = [Vector(at) + Vector((0, math.cos(math.radians(a)) * r * 1.02, h * 0.95 + math.sin(math.radians(a)) * r * 0.95)) for a in range(0, 181, 30)]
    sweep(m, hd, ngon(0.008, 4), (1, 0, 0), c=rim, mat=METAL)
    return p


def coil(m, at, r=0.17, turns=3, t=0.028, c=ROPE, c2=ROPE_D):
    for i in range(turns):
        p = m.torus(r - 0.006 * (i % 2), t, Vector(at) + Vector((0.008 * (-1) ** i, 0.006 * (i % 2), t + i * t * 1.7)), (0, 0, 25 * i), c, MATTE, 0, 12, 5)
        for k, f in enumerate(p.faces):
            f[m.lcol] = Vector(col(c if (k // 5 + k) % 2 else c2))


# ---------------------------------------------------------------- machinery bits
def gear(m, r, teeth, t, at, rot=(0, 0, 0), c="brass", mat=METAL, hub="steel_dark", hole=0.3):
    pts = []
    for i in range(teeth):
        for f, q in ((-0.30, 0.82), (-0.17, 1.0), (0.17, 1.0), (0.30, 0.82)):
            a = TAU * (i + f) / teeth
            pts.append((r * q * math.cos(a), r * q * math.sin(a)))
    m.slab(pts, t, at, rot, c, mat)
    m.cyl(r * hole, r * hole, t * 1.7, at, rot, hub, METAL, 0, 8)


def gauge(m, at, d, r=0.12, needle=35.0, c="paper", rim="brass", glow=0.35, n=14):
    """Round dial facing d."""
    d = Vector(d).normalized()
    at = Vector(at)
    m.lathe([(0, -0.02), (r * 0.98, -0.02), (r * 1.10, 0.0), (r * 1.10, r * 0.26), (r * 0.94, r * 0.32), (r * 0.90, r * 0.20), (0, r * 0.20)], at, aim_z(d, UP), rim, METAL, 0, n).paint(
        c, glow, GLOSS, where=lambda ce, nn: nn.dot(d) > 0.95 and (ce - at - d * (ce - at).dot(d)).length < r * 0.7)
    up = (Vector(UP) - d * d.z).normalized()
    side = up.cross(d).normalized()
    o = at + d * r * 0.235
    for a in range(-120, 121, 40):
        v = up * math.cos(math.radians(a)) + side * math.sin(math.radians(a))
        beam(m, o + v * r * 0.66, o + v * r * 0.82, r * 0.07, 0.006, "ink", SATIN, up=d)
    v = up * math.cos(math.radians(needle)) + side * math.sin(math.radians(needle))
    beam(m, o - v * r * 0.18 + d * 0.006, o + v * r * 0.64 + d * 0.006, r * 0.09, 0.008, "coral", SATIN, up=d)
    m.cyl(r * 0.13, r * 0.13, 0.02, o + d * 0.004, aim_z(d), "ink", SATIN, 0, 6)


def hazard(m, o, u, v, w, h, pitch=0.22, a="mustard", b="ink", lift=0.004, lean=1.0, mat=SATIN):
    """Slanted warning stripes on a rectangle centred on o; u is across, v is up, the stripes face u x v."""
    u, v = Vector(u).normalized(), Vector(v).normalized()
    n = u.cross(v).normalized()
    o = Vector(o) + n * lift

    def cut_line(poly, s0, keep_above):
        out = []
        f = lambda p: (p[0] + lean * p[1] - s0) * (1 if keep_above else -1)
        for i in range(len(poly)):
            p, q = poly[i], poly[(i + 1) % len(poly)]
            fp, fq = f(p), f(q)
            if fp >= 0:
                out.append(p)
            if fp * fq < 0:
                t = fp / (fp - fq)
                out.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
        return out

    full = [(-w / 2, -h / 2), (w / 2, -h / 2), (w / 2, h / 2), (-w / 2, h / 2)]
    span = w / 2 + lean * h / 2
    count = max(2, int(round(2 * span / pitch)))
    step = 2 * span / count
    for i in range(count):
        poly = cut_line(cut_line(full, -span + i * step, True), -span + (i + 1) * step, False)
        poly = [p for k, p in enumerate(poly) if math.dist(p, poly[k - 1]) > 1e-5]
        if len(poly) < 3:
            continue
        bv, bf = m._snap()
        m.bm.faces.new([m.bm.verts.new(o + u * x + v * y) for x, y in poly])
        m._add(bv, bf, a if i % 2 else b, mat, 0, False)


def lantern(m, at, s=0.1, c="brass", light=WARM, glow=0.9, hang=True):
    """Little lamp; at is its centre."""
    at = Vector(at)
    m.lathe([(0, -s * 1.05), (s * 0.72, -s * 1.05), (s * 0.72, -s * 0.8), (s * 0.55, -s * 0.72)], at, (0, 0, 0), c, METAL, 0, 8)
    m.lathe([(s * 0.50, -s * 0.76), (s * 0.60, -s * 0.1), (s * 0.48, s * 0.55)], at, (0, 0, 0), light, SATIN, glow, 8)
    m.lathe([(s * 0.46, s * 0.50), (s * 0.82, s * 0.50), (s * 0.70, s * 0.66), (s * 0.25, s * 0.98), (0, s * 1.02)], at, (0, 0, 0), c, METAL, 0, 8)
    for i in range(4):
        d = polar(s * 0.66, 45 + 90 * i)
        pipe(m, at + d + Vector((0, 0, -s * 0.8)), at + d + Vector((0, 0, s * 0.55)), s * 0.05, None, c, METAL, 0, 4)
    if hang:
        m.torus(s * 0.2, s * 0.05, at + Vector((0, 0, s * 1.2)), (90, 0, 0), c, METAL, 0, 8, 4)


def pennant(m, a, b, drop, c, out=(0, 0, -1), t=0.01):
    """Triangle flag hanging between two points on a line."""
    a, b = Vector(a), Vector(b)
    tip = (a + b) / 2 + Vector(out) * drop
    n = (b - a).cross(Vector(out)).normalized() * (t / 2)
    m.hull([a + n, a - n, b + n, b - n, tip + n, tip - n], c, MATTE)


def bunting(m, a, b, drop, n, cols=("coral", "paper", "mustard", "sea"), size=0.20, r=0.012, start=1, end=1):
    """Rope with little flags."""
    pts = sag(a, b, drop, n * 2)
    sweep(m, pts, ngon(r, 4), c=ROPE)
    for i in range(start, n - end + 0):
        p, q = pts[2 * i], pts[2 * i + 1]
        mid, half = (p + q) / 2, (q - p).normalized() * size * 0.42
        t = (q - p).normalized()
        out = Vector((0, 0, -1)) + t * t.z  # square to the rope, so that flags on a steep rope still show
        pennant(m, mid - half, mid + half, size, cols[i % len(cols)], out.normalized())


def lifebuoy(m, at, d, R=0.19, r=0.055, n=16):
    p = m.torus(R, r, (0, 0, 0), (0, 0, 0), "coral", SATIN, 0, n, 6)
    p.paint("paper", where=lambda ce, nn: int((math.degrees(math.atan2(ce.y, ce.x)) % 360) // 45) % 2 == 0)
    p.rotate(*aim_z(d)).move(*at)


def buoy_float(m, at, r=0.09, h=0.24, c="coral", c2="paper", rot=(0, 0, 0)):
    """Painted wooden float with a rope loop on top."""
    p = m.lathe([(0, -h / 2), (r * 0.55, -h / 2), (r, -h * 0.2), (r, h * 0.12), (r * 0.6, h * 0.42), (r * 0.25, h * 0.5), (0, h * 0.5)], at, rot, c, SATIN, 0, 10)
    o = Vector(at)
    p.paint(c2, where=lambda ce, n: -h * 0.22 < ce.z - o.z < h * 0.14)
    m.torus(r * 0.28, r * 0.09, o + Vector((0, 0, h * 0.58)), (90, 0, 0), ROPE, MATTE, 0, 8, 4)


def porthole(m, at, d, r=0.17, light=WARM, glow=0.75):
    d = Vector(d).normalized()
    m.torus(r, r * 0.22, at, aim_z(d), "brass", METAL, 0, 14, 5)
    m.cyl(r, r, 0.05, Vector(at) - d * 0.005, aim_z(d), light, GLOSS, glow, 14)
    up = (Vector(UP) - d * d.z).normalized()
    beam(m, Vector(at) + d * 0.022 - up * r, Vector(at) + d * 0.022 + up * r, r * 0.16, 0.02, "brass", METAL, up=d)
    s = up.cross(d)
    beam(m, Vector(at) + d * 0.019 - s * r, Vector(at) + d * 0.019 + s * r, r * 0.16, 0.02, "brass", METAL, up=d)


# ---------------------------------------------------------------- plants
def fish(m, at, s, d=(1, 0, 0), up=UP, c="coral", belly="paper", fin="mustard", t=0.38):
    """Chunky fish, nose along d, about 2 s long."""
    p = [m.slab(fish2d(s), s * t, (0, 0, 0), (90, 0, 0), c, GLOSS, 0, s * 0.09)]
    p[0].paint(belly, where=lambda ce, n: ce.z < -s * 0.16)
    p[0].paint(fin, where=lambda ce, n: ce.x < -s * 0.58)
    p.append(m.hull([(s * 0.3, s * 0.03, s * 0.36), (s * 0.3, -s * 0.03, s * 0.36), (-s * 0.25, s * 0.03, s * 0.36), (-s * 0.25, -s * 0.03, s * 0.36), (-s * 0.2, 0, s * 0.66)], fin, SATIN))
    for q in (1, -1):
        p.append(m.cyl(s * 0.12, s * 0.12, s * 0.05, (s * 0.62, q * s * t * 0.5, s * 0.10), (90, 0, 0), "white", GLOSS, 0, 8))
        p.append(m.cyl(s * 0.06, s * 0.06, s * 0.05, (s * 0.64, q * s * (t * 0.5 + 0.02), s * 0.10), (90, 0, 0), "ink", GLOSS, 0, 6))
    rot = aim_x(d, up)
    for q in p:
        q.rotate(*rot).move(*at)


def leaf_blade(m, base, d, length, width, c, bend=0.35, up=UP, tip=0.0):
    """One bent leaf, two triangles thick only at the middle rib: cheap and visible from both sides."""
    base, d = Vector(base), Vector(d).normalized()
    s = d.cross(Vector(up))
    s = s.normalized() if s.length > 1e-4 else Vector((0, 1, 0))
    mid = base + d * length * 0.5 + Vector((0, 0, bend * length * 0.12))
    end = base + d * length + Vector((0, 0, -bend * length))
    k = mid + Vector((0, 0, -width * 0.10))
    bv, bf = m._snap()
    V = [m.bm.verts.new(p) for p in (base, mid + s * width / 2, end, mid - s * width / 2, k)]
    for f in ((0, 4, 1), (1, 4, 2), (2, 4, 3), (3, 4, 0)):
        m.bm.faces.new([V[i] for i in f][::-1])
    W = [m.bm.verts.new(p - Vector((0, 0, 0.004))) for p in (base, mid + s * width / 2, end, mid - s * width / 2, k)]
    for f in ((0, 4, 1), (1, 4, 2), (2, 4, 3), (3, 4, 0)):
        m.bm.faces.new([W[i] for i in f])
    m.bm.normal_update()
    if V[0].link_faces[0].normal.z < 0 and W[0].link_faces[0].normal.z > 0:
        bmesh.ops.reverse_faces(m.bm, faces=[f for f in m.bm.faces if f not in bf])
    return m._add(bv, bf, c, MATTE, 0, False)


def tuft(m, at, r, n, h, cols=("leaf", "leaf_light", "leaf_dark"), seed=1, width=0.12, bend=0.5, lean=0.55):
    """Fountain of leaves."""
    rr = random.Random(seed)
    for i in range(n):
        a = 360 * i / n + rr.uniform(-14, 14)
        d = polar(lean * rr.uniform(0.6, 1.3), a, 1.0)
        leaf_blade(m, Vector(at) + polar(r * 0.12, a), d, h * rr.uniform(0.75, 1.15), width, cols[i % len(cols)], bend * rr.uniform(0.7, 1.2))


def blob(m, at, r, c, seed=1, sub=1, squash=0.82, rough=0.10, amt=0.09, light=1.12, dark=0.84):
    """Round foliage: a noisy ball, lighter on top and darker below."""
    p = m.ball(r, (0, 0, 0), c, MATTE, 0, sub, (1, 1, squash), (0, 0, seed * 37 % 360))
    rr = random.Random(seed)
    p.displace(lambda q: q * (1 + rr.uniform(-rough, rough)))
    base = col(c)
    p.paint(lambda ce, n: shade(base, (dark + (light - dark) * (0.5 + 0.5 * n.z)) + rr.uniform(-amt, amt) * 0.6))
    p.move(*at)
    return p


def daisy(m, at, d=UP, r=0.09, petals=6, c="white", mid="mustard", glow=0.0):
    """Flower head: petals are flat kites, seen from above and below."""
    d = Vector(d).normalized()
    s = d.orthogonal().normalized()
    t = d.cross(s)
    at = Vector(at)
    for i in range(petals):
        a = TAU * i / petals
        q, w = s * math.cos(a) + t * math.sin(a), -s * math.sin(a) + t * math.cos(a)
        hw = r * 1.9 / petals
        m.hull([at + q * r * 0.12 - d * r * 0.05, at + q * r * 0.62 + w * hw + d * r * 0.12, at + q * r * 0.62 - w * hw + d * r * 0.12, at + q * r + d * r * 0.10, at + q * r * 0.62 + d * r * 0.24], c, MATTE, glow)
    m.ball(r * 0.27, at + d * r * 0.10, mid, MATTE, glow, 0)
