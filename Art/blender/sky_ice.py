"""Ice class: Hailstone, Dirty Snowball, Lost Iceberg, Frost Moon, Ice Giant. Also the banded planets used by Saturn."""
from sky_common import *


# ---------------------------------------------------------------- things painted on spheres
def decal(m, lat, lon, dlat, dlon, r, c, glow=0.0, n=14, pointy=0.0, mat=SATIN, tilt=0.0, smooth=True, taper=1.0):
    """An oval lying on a sphere, measured in degrees. pointy: 0 oval, 1 lens. taper < 1 makes one end thinner."""
    rings = []
    ct, st = math.cos(math.radians(tilt)), math.sin(math.radians(tilt))
    for k in (1.0, 0.55):
        ring = []
        for i in range(n):
            a = TAU * i / n
            x, y = math.cos(a), math.sin(a)
            y *= (1 - pointy) + pointy * abs(math.sin(a))
            y *= lerp(1.0, taper, 0.5 + 0.5 * x)
            x, y = x * dlon * k, y * dlat * k
            x, y = x * ct - y * st, x * st + y * ct
            la = lat + y
            ring.append(polar(la, lon + x / max(0.2, math.cos(math.radians(la)))) * r)
        rings.append(ring)
    rings.append([polar(lat, lon) * r])
    return m.loft(rings, c, mat, glow, smooth, caps=(False, False))


def banded(m, r, rows, nlon, wave=None, vary=None, mat=SATIN, glow=0.0):
    """A smooth gas planet. rows: [(latitude, colour), ...] from south to north; two rows close together make a crisp edge.
    wave(latitude, longitude) moves a row up or down in degrees, vary(colour, lat, lon) may retouch the colour."""
    wave = wave or (lambda la, lo: 0.0)
    vary = vary or (lambda c, la, lo: c)
    rings, cols = [[Vector((0, 0, -r))]], [[col(rows[0][1])]]
    for la, c in rows:
        ring, cs = [], []
        for i in range(nlon):
            lo = 360.0 * i / nlon
            ring.append(polar(la + wave(la, lo), lo) * r)
            cs.append(col(vary(c, la, lo)))
        rings.append(ring)
        cols.append(cs)
    rings.append([Vector((0, 0, r))])
    cols.append([col(rows[-1][1])])
    p = m.loft(rings, rows[0][1], mat, glow, True, caps=(False, False))
    flat = [c for ring in cols for c in ring]
    for v, c in zip(p.verts, flat):
        v[m.lvc], v[m.lvf] = Vector(c), 1.0
    return p


# ---------------------------------------------------------------- species
@model
def sky_hailstone():
    m = Sky("sky_hailstone")
    r = random.Random(12)
    sites = [rand_dir(r) for _ in range(24)]
    m.ball(0.66, sub=1, c="#2C86C6", glow=0.30)          # closes the hairline gaps between the plates
    deep = [(0.70, "#2C86C6"), (0.80, "#5DBBE4"), (0.90, "#A9E2F5"), (0.97, "#EAF9FF"), (1.02, "#FFFFFF")]
    for s, q in voronoi(sites, 2):
        w = sum(c.angle(s) for c in q) / len(q)
        top = r.uniform(0.92, 1.06)
        lean = (s + rand_dir(r) * 0.10).normalized()
        p = plate(m, s, [(q, 0.72), (inset(s, q, w * 0.13), lerp(0.72, top, 0.60)), (inset(s, q, w * 0.44), top - 0.045)],
                  mat=GLOSS, fan=top)
        p.verts[-1].co = lean * top
        k = len(q)
        for j, f in enumerate(p.faces):
            f[m.lglow] = 0.30 if j < k else (0.10 if j < 2 * k else 0.05)
        m.vpaint(p, lambda co, n: shade(ramp(deep, co.length), r.uniform(0.96, 1.03)))
    m.wrap()


@model
def sky_snowball():
    m = Sky("sky_snowball")
    r = random.Random(8)
    o = Orb(15)
    o.base = lambda d: 1 + 0.17 * fbm(d, 1.15, 5.0, 2) + 0.05 * fbm(d, 3.0, 1.0, 2)
    vents = [polar(20, -8), polar(-24, -52), polar(46, 74), polar(-20, 48), polar(8, 150), polar(-50, 190), polar(38, -118)]
    for i, d in enumerate(vents):
        o.crater(d, (0.27, 0.22, 0.24, 0.20, 0.27, 0.24, 0.22)[i], depth=0.62, rim=0.30, floor=0.52, n=9, skirt=1.5, tag=1)
    o.fill(0.25)
    p = o.build(m, 1.0, scale=(1.0, 1.04, 0.92))
    snow = patches(["#D5E6F2", "#F4FAFD", "#FFFFFF", "#E4EFF7"], 1.6, 3, 0.03)
    dirt = r.uniform(-50, 50)

    def paint(ce, n):
        d = o.dir_of(ce)
        i, a = o.where(d)
        if i >= 0 and a < 0.52:
            return "#8FF0FF"
        if i >= 0 and a < 1.0:
            return mix("#49B8E8", "#C9F1FC", smooth(0.5, 1.0, a))
        if i >= 0 and a < 1.2:
            return "#FFFFFF"
        g = fbm(d, 1.9, dirt, 3)
        if g > 0.17:
            return shade("#A07A5C", 1.0 + r.uniform(-0.08, 0.12))
        return mix(snow(d, n), "#C9AE95", smooth(0.02, 0.17, g) * 0.75)

    def shine(ce, n):
        i, a = o.where(o.dir_of(ce))
        return 0.03 if i < 0 or a >= 1.0 else (0.95 if a < 0.52 else 0.40)
    p.paint(paint, glow=shine)
    skin = Skin(m)
    n_grit = 0
    while n_grit < 30:
        d = rand_dir(r)
        if o.where(d)[1] < 1.4 or (fbm(d, 1.9, dirt, 3) < 0.02 and r.random() < 0.7):
            continue
        at, n = skin.outer(d)
        s = r.uniform(0.045, 0.115)
        t = ("#8A6248", "#A67A58", "#6F5044", "#BE9470")[n_grit % 4]
        b = m.ball(s, sub=0, c=t, scale=(1, r.uniform(0.8, 1.3), r.uniform(0.7, 1.0)))
        b.jitter(s * 0.2, n_grit + 5).paint(facets(t, 0.88, 1.16, n_grit)).rotate(r.uniform(0, 90), r.uniform(0, 90), 0)
        b.move(*(at + n * s * 0.15))
        n_grit += 1
    m.wrap()


def penguin(m, at, s, yaw):
    """A small penguin that was somewhere else a moment ago."""
    back, belly, feet = "#4C5FA6", "#FFFDF6", "#F5A033"
    parts = []
    body = m.lathe([(0.0, 0.0), (0.20, 0.02), (0.285, 0.16), (0.27, 0.36), (0.20, 0.56), (0.12, 0.66)], c=back, n=14, smooth=True, mat=SATIN)
    m.vpaint(body, lambda c, n: belly if c.x > 0.045 + 0.55 * abs(c.y) else back)
    body.displace(lambda c: Vector((c.x * 0.94 + 0.05 * c.z, c.y, c.z)))
    parts.append(body)
    head = m.ball(0.205, c=back, sub=2, smooth=True, mat=SATIN)
    m.vpaint(head, lambda c, n: belly if (c.x > 0.05 and c.z < 0.10 and abs(abs(c.y) - 0.075) < 0.085) else back)
    hp = [head]
    beak = m.lathe([(0.062, 0.0), (0.045, 0.07), (0.0, 0.155)], c=feet, n=7, mat=SATIN, glow=0.10)
    hp.append(m.aim(beak, (0.175, 0, -0.035), unit(1, 0, -0.12)))
    for y, look in ((-1, (0.30, 0.22)), (1, (-0.10, -0.30))):  # eyes that disagree
        hp.append(m.eye(Vector((0.150, 0.088 * y, 0.058)), unit(1, 0.42 * y, 0.22), 0.076, look, size=0.46, sub=1, glow=0.2, shine=False))
    head = m.join(*hp).rotate(-17, -6, 9).move(0.045, 0, 0.80)
    parts.append(head)
    for y in (-1, 1):
        f = m.ball(0.10, c=feet, sub=1, scale=(1.35, 0.8, 0.35), mat=SATIN, glow=0.10)
        parts.append(f.rotate(0, 0, 18 * y).move(0.08, 0.13 * y, 0.02))

    # one flipper hangs, the other scratches the head
    def flipper(pts, w):
        rings = []
        for i, p in enumerate(pts):
            t = (Vector(pts[min(i + 1, len(pts) - 1)]) - Vector(pts[max(0, i - 1)])).normalized()
            rings.append(oval(p, X, t.cross(X).normalized(), w[i], 0.042, 6))
        return m.loft(rings, back, SATIN, smooth=True, fix=True)
    parts.append(flipper([(0.02, 0.21, 0.54), (0.02, 0.31, 0.40), (0.02, 0.36, 0.24), (0.02, 0.37, 0.14)], [0.055, 0.075, 0.060, 0.015]))
    parts.append(flipper([(0.02, -0.21, 0.54), (0.03, -0.36, 0.60), (0.04, -0.37, 0.78), (0.05, -0.25, 0.92)], [0.060, 0.080, 0.066, 0.024]))
    tail = m.lathe([(0.07, 0.0), (0.0, 0.16)], c=back, n=5)
    parts.append(m.aim(tail, (-0.22, 0, 0.09), unit(-1, 0, 0.25)))
    whole = m.join(*parts)
    whole.scale(s).rotate(0, 0, yaw).move(*at)
    return whole


@model
def sky_iceberg():
    m = Sky("sky_iceberg")
    r = random.Random(4)
    n = 11
    bias = [1 + 0.16 * math.sin(TAU * k / n * 2 + 0.7) + r.uniform(-0.07, 0.07) for k in range(n)]
    lev = [(-0.92, 0.06), (-0.76, 0.27), (-0.48, 0.52), (-0.20, 0.70), (0.02, 0.79), (0.115, 0.76), (0.165, 0.60), (0.45, 0.50), (0.76, 0.47),
           (0.775, 0.545), (0.865, 0.535), (0.915, 0.44)]
    rings = []
    for i, (z, q) in enumerate(lev):
        ring = []
        for k in range(n):
            a = TAU * k / n + (0.14 if i % 2 else -0.05) + r.uniform(-0.05, 0.05)
            wob = 1 + r.uniform(-0.085, 0.085) if i < 9 else 1.0
            dz = r.uniform(-0.055, 0.055) if 0 < i < 9 and i not in (4, 5, 6) else 0
            if i == 9:
                dz = r.uniform(-0.09, 0.015)  # the snow hangs over the edge
            ring.append((q * bias[k] * wob * math.cos(a) * 1.03, q * bias[k] * wob * math.sin(a), z + dz))
        rings.append(ring)
    p = m.loft(rings, mat=GLOSS, caps=(True, True))

    def tone(co):
        return ramp([(-0.92, "#1F6FB4"), (-0.48, "#2F93CC"), (-0.10, "#58BFE3"), (0.03, "#8FE0F0"), (0.14, "#D4F8FE"), (0.45, "#C2F0FC"),
                     (0.76, "#A9DFF2")], co.z)
    for j, f in enumerate(p.faces):
        ce = f.calc_center_median()
        if 8 * n <= j < 11 * n or j == len(p.faces) - 1:
            f[m.lcol] = Vector(shade("#FFFFFF", r.uniform(0.95, 1.0)))
            f[m.lrough], f[m.lglow] = 0.9, 0.05
        else:
            f[m.lcol] = Vector(shade(tone(ce), r.uniform(0.86, 1.16)))
            f[m.lglow] = 0.20 if ce.z < 0.02 else 0.15
    # smaller shoulders of ice
    for a, z1, q, w1 in ((222, 0.60, 0.50, 0.15), (292, 0.40, 0.55, 0.14), (62, 0.52, 0.52, 0.16), (128, 0.36, 0.52, 0.17), (-14, 0.30, 0.56, 0.13)):
        d = Vector((math.cos(math.radians(a)), math.sin(math.radians(a)), 0))
        pts = []
        for i in range(14):
            u = TAU * (i % 7) / 7 + a
            w, z = (w1 * r.uniform(0.75, 1.1), z1 + r.uniform(-0.09, 0.03)) if i < 7 else (w1 * r.uniform(1.35, 1.7), 0.06)
            pts.append(d * q + Vector((math.cos(u) * w, math.sin(u) * w, z)))
        h = m.hull(pts, mat=GLOSS)
        h.paint(lambda ce, nn: shade("#FFFFFF" if nn.z > 0.75 else tone(ce), r.uniform(0.88, 1.12)),
                glow=lambda ce, nn: 0.05 if nn.z > 0.75 else 0.16)
    penguin(m, (0.06, -0.04, 0.905), 0.80, -14)
    m.wrap()


@model
def sky_frostmoon():
    m = Sky("sky_frostmoon")
    r = random.Random(3)
    p = m.ball(1.0, sub=3, c="ice_pale", mat=SATIN, smooth=True, glow=0.04)
    m.vpaint(p, lambda c, n: ramp([(0.0, "#A9D3E6"), (0.35, "#D8EEF4"), (0.55, "#F7F8F2"), (0.8, "#F3E6D6"), (1.0, "#E3C4AE")],
                                 clamp(0.5 + 0.85 * fbm(c, 1.25, 8.0, 3))))
    lines = [((28, -75), (-6, 62), 0.10, 0.040), ((-38, -62), (52, 38), -0.12, 0.034), ((62, -40), (-34, 24), 0.08, 0.022),
             ((8, -100), (-52, 20), 0.14, 0.030), ((12, 60), (-24, 170), 0.10, 0.036), ((48, 110), (-46, 88), -0.10, 0.024),
             ((40, 190), (-20, 250), 0.12, 0.034), ((-10, 130), (30, 262), -0.14, 0.024), ((74, 60), (20, 160), 0.05, 0.022),
             ((-60, -80), (-34, 140), 0.18, 0.030), ((50, -80), (22, 24), -0.10, 0.018), ((-8, -48), (-30, 44), 0.06, 0.018),
             ((-14, 178), (-50, 262), 0.08, 0.020)]
    more = [((60, 160), (12, 226), 0.08, 0.020), ((-20, 10), (18, 78), -0.10, 0.014), ((20, -52), (44, 10), 0.10, 0.013), ((2, -78), (22, -18), -0.06, 0.013),
            ((-44, -30), (-18, 20), 0.06, 0.013), ((-62, 150), (-8, 214), 0.06, 0.018), ((-66, 10), (-20, 66), -0.08, 0.015)]
    for i, (a, b, bow, w) in enumerate(lines + more):
        k = 15 if w > 0.021 else 11
        d = arc(polar(*a), polar(*b), k, bow)
        d = [(q + q.cross(d[min(j + 1, k - 1)] - d[max(0, j - 1)]).normalized() * 0.016 * math.sin(j * 1.25 + i)).normalized() for j, q in enumerate(d)]
        ws = [w * math.sin(math.pi * j / (k - 1)) ** 0.45 * r.uniform(0.86, 1.14) for j in range(k)]
        up = 0.0012 * (i % 5)
        stripe(m, d, ws, 1.004 + up, ("#EBA27C", "#F0B08A", "#E39070")[i % 3], glow=0.04)
        if w > 0.016:  # a darker seam runs down the middle
            stripe(m, d, [v * 0.46 for v in ws], 1.0085 + up, ("#BF4B30", "#C9583A", "#B2432F")[i % 3], glow=0.04)
    m.ao = 0.0
    m.wrap()


@model
def sky_icegiant():
    m = Sky("sky_icegiant")
    bands = [(-90, "#2F7FBE"), (-62, "#3F9CCB"), (-44, "#63C3DA"), (-30, "#3E9FCF"), (-16, "#8CE3E4"), (-3, "#5FC4DD"), (8, "#B5F3EE"),
             (17, "#58BBDA"), (32, "#3A97CB"), (45, "#74D3DF"), (60, "#4AA9D2"), (74, "#A6ECEA"), (90, "")]
    rows = []
    for (a, c), (b, _) in zip(bands, bands[1:]):
        e = 1.3
        rows += [(max(-84, a + e), c), (min(84, b - e), c)]

    def wave(la, lo):
        return math.cos(math.radians(la)) * (1.5 * math.sin(math.radians(lo * 3 + la * 5)) + 0.8 * math.sin(math.radians(lo * 7 - la * 9)))
    parts = [banded(m, 1.0, rows, 30, wave, lambda c, la, lo: shade(c, 1 + 0.05 * math.sin(math.radians(lo * 2 + la * 7))), SATIN, 0.06)]
    parts.append(decal(m, -22, -12, 8.5, 15, 1.006, "#2B6FB4", n=16))
    parts.append(decal(m, -22, -12, 5.0, 9.5, 1.011, "#1F57A0", n=14))
    for la, lo, dla, dlo in ((-31, -8, 1.8, 17), (-12.5, -20, 1.3, 12), (24, 34, 1.7, 20), (39, -52, 1.6, 16), (12, 96, 1.6, 22), (-38, 150, 1.8, 20),
                             (27, 200, 1.7, 18), (-10, 250, 1.6, 18), (52, 130, 1.5, 17)):
        parts.append(decal(m, la, lo, dla, dlo, 1.008, "#F4FFFF", 0.16, n=12, pointy=0.8))
    # a thin ring in three strips
    prof = [(1.34, 0.0), (1.42, -0.012), (1.53, -0.010), (1.66, 0.0), (1.53, 0.010), (1.42, 0.012), (1.34, 0.0)]
    ring = m.lathe(prof, n=44, c="#E8FBFF", mat=SATIN, glow=0.10)

    def strip(ce, n):
        q = math.hypot(ce.x, ce.y)
        return "#C9F2F6" if q < 1.42 else ("#6FBFDD" if q < 1.53 else "#F2FEFF")
    ring.paint(strip)
    parts.append(ring)
    m.join(*parts).rotate(-31, 10, 0)
    m.ao = 0.25
    m.wrap()
