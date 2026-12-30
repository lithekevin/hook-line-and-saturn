"""Rock class: Pet Rock, Space Potato, Contact Binary, Stray Moon, Rogue Planet."""
from sky_common import *


def leaf(m, pos, d, length, width, c, up=(0, 0, 1), fold=0.25, glow=0.0):
    """A folded leaf growing from pos along d."""
    L, W = length, width
    co = [(0, 0, 0), (W, 0, L * 0.42), (W * 0.62, 0, L * 0.78), (0, 0, L), (-W * 0.62, 0, L * 0.78), (-W, 0, L * 0.42),
          (0, -W * fold, L * 0.45)]
    f = [(0, 1, 6), (1, 2, 6), (2, 3, 6), (3, 4, 6), (4, 5, 6), (5, 0, 6)]
    back = [tuple(reversed(t)) for t in f]
    p = m.raw([Vector(q) for q in co], f, c, SATIN, glow)
    q = m.raw([Vector(q) + Vector((0, 0.004, 0)) for q in co], back, shade(c, 0.8), SATIN, glow)
    j = m.join(p, q)
    p.paint(lambda ce, n: shade(c, 1.12 if ce.x > 0 else 0.92))
    return m.aim(j, pos, d, up)


@model
def sky_petrock():
    m = Sky("sky_petrock")
    o = Orb(11)
    o.base = lambda d: 1 + 0.10 * fbm(d, 0.9, 4.1, 2)
    o.fill(0.40)
    p = o.build(m, 1.0, scale=(0.90, 1.0, 0.76))
    # a pebble sits a little flat and is wider at the bottom
    p.displace(lambda c: Vector((c.x * (1.06 - 0.16 * c.z), c.y * (1.06 - 0.16 * c.z), max(c.z, -0.60))))
    p.paint(patches(["#C9AF94", "#E0C9A8", "#F0DDBC", "#D8C0A8"], 1.1, 5, 0.05), glow=0.04)
    skin = Skin(m)
    for s in (-1, 1):
        at, n = skin.outer(polar(35, 25 * s))
        look = (-0.14, 0.20) if s > 0 else (0.20, 0.06)
        m.eye(at - n * 0.05, unit(1.0, 0.10 * s, 0.38), 0.335, look, size=0.60, bulge=0.72, glow=0.10)
        at, n = skin.outer(polar(-1, 38 * s))
        m.dome(at, n, 0.125, 0.03, c="#EE8E86", sides=10, glow=0.10)
    line = []
    for i in range(9):
        t = i / 4 - 1
        at, n = skin.outer(polar(-13 + 8.5 * t * t, 13.5 * t))
        line.append(at + n * 0.012)
    m.tube(line, [0.018, 0.030, 0.034, 0.036, 0.036, 0.036, 0.034, 0.030, 0.018], c="#5B3A36", n=6)
    # one sprig of optimism
    at, n = skin.outer(polar(80, 200))
    stem = bezier(at - n * 0.04, at + Vector((0, 0, 0.14)), at + Vector((0.02, 0.05, 0.24)), at + Vector((0.05, 0.03, 0.34)), 5)
    m.tube(stem, [0.034, 0.028, 0.024, 0.022, 0.018], c="leaf", n=5)
    leaf(m, stem[-1], unit(0.10, 0.85, 0.62), 0.36, 0.13, "leaf_light", glow=0.08)
    leaf(m, stem[-1], unit(0.20, -0.85, 0.42), 0.30, 0.115, "leaf_light", glow=0.08)
    m.wrap()


@model
def sky_potato():
    m = Sky("sky_potato")
    o = Orb(4)
    o.base = lambda d: 1 + 0.30 * fbm(d, 0.95, 7.7, 1) + 0.04 * fbm(d, 2.4, 1.2, 2)
    eyes = [polar(24, -22), polar(-22, 30), polar(48, 62), polar(6, -78), polar(-10, 150), polar(40, -150), polar(-48, -60)]
    for i, d in enumerate(eyes):
        o.crater(d, (0.30, 0.25, 0.27, 0.24, 0.30, 0.26, 0.24)[i], depth=0.34, rim=0.10, floor=0.55, n=9, tag=1)
    o.scatter(7, (0.11, 0.16), depth=0.35, rim=0.08, n=7)
    o.fill(0.30)
    p = o.build(m, 1.0, scale=(0.74, 1.18, 0.72), glow=0.04)
    land = patches(["#CF9147", "#EBB765", "#F7D28C", "#E3AB5B"], 1.0, 8, 0.05)

    def skin_c(ce, n):
        d = o.dir_of(ce)
        i, a = o.where(d)
        c = land(d, n)
        if i >= 0:
            c = mix("#8F5730", c, smooth(0.45, 0.95, a)) if a < 0.98 else shade(c, 1.28)
        return c
    p.paint(skin_c)
    # a potato is never straight
    def bend(c):
        k = 1.0 + 0.17 * c.y
        return Vector((c.x * k + 0.10 * c.y * c.y, c.y, c.z * k + 0.30 * c.y * c.y - 0.12 * c.y))
    p.displace(bend)
    skin = Skin(m)
    r = random.Random(3)
    for d, k in ((eyes[0], 3), (eyes[1], 2), (eyes[2], 3), (eyes[3], 2), (eyes[4], 2), (eyes[5], 2)):
        at, n = skin.outer(bend(Vector((d.x * 0.74, d.y * 1.18, d.z * 0.72))))
        t = n.orthogonal().normalized()
        for j in range(k):
            a = TAU * j / k + r.uniform(0, 1)
            side = (t * math.cos(a) + n.cross(t) * math.sin(a))
            L = r.uniform(0.24, 0.40)
            pts = bezier(at - n * 0.02 + side * 0.03, at + n * L * 0.45 + side * 0.09, at + n * L * 0.8 + side * 0.17,
                         at + n * L * 1.05 + side * 0.06, 5)
            pts.append(pts[-1] + (pts[-1] - pts[-2]).normalized() * 0.034)
            w = r.uniform(0.052, 0.066)
            tube = m.tube(pts, [w * 0.95, w, w * 0.95, w * 0.95, w * 1.15, w * 0.5], c="#E4E9A6", n=5, glow=0.12)
            tip = pts[-2]
            tube.paint(lambda ce, nn: "#D98BB4" if (ce - tip).length < w * 1.55 else shade("#E6EDB0", r.uniform(0.94, 1.1)))
    for i in range(26):  # freckles
        d = rand_dir(r)
        if o.where(d)[1] < 1.4:
            continue
        hit = skin.outer(Vector((d.x * 0.74, d.y * 1.18, d.z * 0.72)))
        if hit:
            m.dome(hit[0], hit[1], r.uniform(0.022, 0.036), 0.008, c="#A0673A", sides=5)
    m.wrap()


@model
def sky_snowman():
    m = Sky("sky_snowman")
    land_a = patches(["#BD5C43", "#DA8059", "#EFA67B", "#CC6C4C"], 1.1, 3, 0.05)
    land_b = patches(["#CC6A4B", "#E58F66", "#F6B48A", "#D97C58"], 1.2, 9, 0.05)

    def lobe(orb, land, r, at, scale):
        p = orb.build(m, r, scale=scale)

        def paint(ce, n):
            d = orb.dir_of(ce)
            i, a = orb.where(d)
            c = land(d, n)
            if i >= 0:
                dark = "#5A2730" if orb.craters[i][3] == 2 else "#8E3F38"
                c = mix(dark, c, smooth(0.62, 1.0, a)) if a < 0.98 else shade(c, 1.22)
            return c
        p.paint(paint)
        return p.move(*at)

    big = Orb(21)
    big.base = lambda d: 1 + 0.10 * fbm(d, 1.0, 2.0, 2)
    big.zones.append((Vector((0, 0, 1)), 0.62))
    big.crater(polar(-14, -48), 0.34, depth=0.30, floor=0.6)
    big.crater(polar(2, 62), 0.26)
    big.crater(polar(-30, 150), 0.36)
    big.scatter(9, (0.12, 0.22), n=7)
    big.zones.pop(0)
    big.fill(0.30)
    a = lobe(big, land_a, 0.66, (0, 0, -0.34), (1.0, 1.05, 0.86))

    small = Orb(33)
    small.base = lambda d: 1 + 0.08 * fbm(d, 1.2, 5.0, 2)
    small.zones.append((Vector((0, 0, -1)), 0.6))
    for s in (-1, 1):  # two craters where a face would have its eyes. pure coincidence
        small.crater(polar(26, 25 * s), 0.235, depth=0.42, rim=0.16, floor=0.66, n=9, tag=2)
    small.scatter(6, (0.14, 0.22), n=7, ok=lambda d: d.x < 0.35)
    small.zones.pop(0)
    small.fill(0.34)
    b = lobe(small, land_b, 0.46, (0, 0, 0.56), (1, 1, 0.95))
    # bright collar of loose snow where the two halves lean on each other
    neck = m.lathe([(0.10, 0.09), (0.33, 0.115), (0.375, 0.165), (0.33, 0.225), (0.10, 0.25)], c="snow", n=14, glow=0.10)
    neck.jitter(0.012, 4).paint(facets("snow", 0.92, 1.0, 5))
    # the nose is an ordinary splinter of rock
    nose = m.lathe([(0.0, -0.02), (0.085, 0.0), (0.066, 0.14), (0.036, 0.30), (0.0, 0.40)], c="ore", n=7, glow=0.08)
    nose.paint(facets("ore", 0.86, 1.16, 2))
    nose.displace(lambda c: Vector((c.x - 0.18 * c.z * c.z, c.y, c.z)))
    m.aim(nose, (0.42, 0.0, 0.58), unit(1, 0.05, 0.05))
    skin = Skin(m)
    r = random.Random(6)
    for i in range(5):  # mouth
        t = i / 2 - 1
        at, n = skin.outer(polar(-13 + 9 * t * t, 25 * t), (0, 0, 0.56))
        s = m.ball(0.034, sub=0, c="#4A2226")
        s.jitter(0.006, i + 1).move(*(at + n * 0.008))
    for i in range(3):  # buttons
        at, n = skin.outer(polar(30 - 22 * i, 2 - 2 * i), (0, 0, -0.34))
        s = m.ball(0.056, sub=0, c="#4A2226")
        s.jitter(0.010, i + 7).move(*(at + n * 0.01))
    m.all().rotate(6, 7, 0)
    m.wrap()


@model
def sky_moonlet():
    m = Sky("sky_moonlet")
    o = Orb(8)
    o.base = lambda d: 1 + 0.035 * fbm(d, 1.4, 3.0, 3)
    o.crater(polar(16, 12), 0.40, depth=0.24, rim=0.13, floor=0.68, peak=0.20, n=14)
    o.crater(polar(-34, -44), 0.30, depth=0.28, n=11)
    o.crater(polar(38, -62), 0.26, depth=0.28, n=10)
    o.crater(polar(-26, 58), 0.27, depth=0.28, n=10)
    o.scatter(12, (0.17, 0.32), depth=0.28)
    o.scatter(18, (0.075, 0.13), depth=0.34, n=6)
    o.fill(0.235)
    p = o.build(m, glow=0.08)
    land = patches(["#A7A6B8", "#CBC7C6", "#E9E2D2", "#DAD3C8"], 1.05, 12, 0.035)

    def paint(ce, n):
        d = ce.normalized()
        i, a = o.where(d)
        c = land(d, n)
        if i >= 0:
            s = o.craters[i][1]
            if a < 0.95:
                c = mix("#7D7C96", c, smooth(0.72, 1.1, a))
                if s > 0.35 and a < 0.33:
                    c = col("#EFE8DA")
            else:
                c = mix(c, "#FFF8E8", 0.75)
        return c
    p.paint(paint)
    m.wrap()


@model
def sky_rogue():
    m = Sky("sky_rogue")
    r = random.Random(17)
    core = m.ball(0.885, c="lava", sub=2, glow=0.95)
    core.paint(lambda ce, n: ramp([(0, "#FF8A24"), (0.5, "#FFB338"), (1, "#FFE070")], clamp(0.5 + 1.2 * fbm(ce, 2.2, 6.0, 2))))
    sites = [rand_dir(r) for _ in range(44)]
    cells = voronoi(sites, 2)
    for i, (s, q) in enumerate(cells):
        lift = 1.0 + 0.055 * fbm(s, 1.5, 9.0, 2) + r.uniform(-0.012, 0.022)
        gap = r.uniform(0.042, 0.072)
        foot, top, crown = inset(s, q, gap), inset(s, q, gap + 0.014), inset(s, q, gap + 0.062)
        t = clamp(0.5 + fbm(s, 1.3, 2.0, 2))
        base = mix("#74485A", "#A8695A", t)
        hill = r.random() < 0.22
        rings = [(foot, 0.87), (top, lift - 0.022), (crown, lift + 0.012)]
        k = len(q)
        if hill:            # a small volcano
            w = sum(c.angle(s) for c in q) / k
            rings += [([s.lerp(c, 0.105 / w).normalized() for c in q], lift + 0.115), ([s.lerp(c, 0.066 / w).normalized() for c in q], lift + 0.085)]
        p = plate(m, s, rings, base, fan=None if hill else lift + 0.022)
        for j, f in enumerate(p.faces):
            if hill and j >= 3 * k:
                f[m.lcol] = Vector(col("#FFB03A" if j < 4 * k else "#FFD24A"))
                f[m.lglow] = 0.95
            elif j < k:     # walls lit by the lava below
                f[m.lcol] = Vector(col(shade("#FF7426", r.uniform(0.88, 1.08))))
                f[m.lglow] = 0.55
            elif j < 2 * k:  # light rim
                f[m.lcol] = Vector(shade(mix(base, "#F2AE78", 0.70), r.uniform(0.94, 1.08)))
            else:
                f[m.lcol] = Vector(shade(base, r.uniform(0.90, 1.12)))
    parts = []
    a = 0.0
    while a < 352:
        big = len(parts) % 3 == 0
        s = r.uniform(0.125, 0.175) if big else r.uniform(0.050, 0.095)
        q = 1.34 + r.uniform(-0.05, 0.05) if big else r.choice((1.24, 1.36, 1.47)) + r.uniform(-0.03, 0.03)
        a += math.degrees(s / q) * 1.05
        t = ("#F0D0A0", "#DDB48A", "#FBE2BC", "#CDA07C")[len(parts) % 4]
        b = m.ball(s, sub=0, c=t, glow=0.07, scale=(r.uniform(0.75, 1.0), r.uniform(1.0, 1.45), r.uniform(0.6, 0.85)))
        b.jitter(s * 0.17, len(parts) + 60).paint(facets(t, 0.88, 1.16, len(parts)))
        b.rotate(r.uniform(-25, 25), r.uniform(-25, 25), r.uniform(-20, 20)).move(q, 0, r.uniform(-0.035, 0.035)).rotate(0, 0, a)
        parts.append(b)
        a += math.degrees(s / q) * 1.05 + r.uniform(0.5, 4)
    m.join(*parts).rotate(16, -17, 0)
    m.ao = 0.15
    m.wrap()
