"""Crystal class: Geode, Prism Cluster, Diamond in the Rough, Glass Moon, Diamond Planet."""
from sky_common import *


@model
def sky_geode():
    m = Sky("sky_geode")
    r = random.Random(7)
    axis = unit(0.62, -0.10, 0.78)          # the open side looks up and towards the viewer
    cut = 0.22
    # stone shell: a rough ball with a lid broken off
    o = Orb(12)
    o.base = lambda d: 1 + 0.10 * fbm(d, 1.3, 3.0, 2) + 0.04 * fbm(d, 3.5, 8.0, 2)
    o.keep.append(lambda d: d.dot(axis) > cut - 0.10)
    n = 24
    B = frame(axis)
    edge = []
    for k in range(n):
        a = TAU * k / n
        h = cut + 0.05 * math.sin(3 * a + 1) + r.uniform(-0.035, 0.035)
        s = math.sqrt(1 - h * h)
        edge.append((B @ Vector((s * math.cos(a), s * math.sin(a), h))).normalized())
    ids = [o.add(d) for d in edge]
    o.chain(ids, True)
    o.fill(0.27)
    o.triangulate()
    co = [d * o.base(d) for d in o.d]
    tris = [t for t in o.tris if not (all(i in ids for i in t) or sum((o.d[i] for i in t), Vector()).normalized().dot(axis) > cut + 0.05)]
    shell = m.raw(co, tris, mat=MATTE, glow=0.09)
    shell.paint(patches(["#B39A88", "#D6BCA2", "#EFDCC2", "#C6AD9B"], 1.4, 4, 0.06))
    # the outside gives a hint too: violet light in the cracks, crystals that found their own way
    skin = Skin(m, [shell])
    for centre, L0, count, first in ((polar(-8, 140), 0.36, 5, 20), (polar(-52, -48), 0.26, 4, 75), (polar(-30, 60), 0.20, 3, 10)):
        F = frame(centre)
        for k in range(count):                          # cracks spread out from every place where crystals broke through
            t = math.radians(first + 360 / count * k)
            d, go, line = centre, F @ Vector((math.cos(t), math.sin(t), 0)), []
            for step in range(11):
                if d.dot(axis) > cut - 0.10:
                    break
                line.append(skin.outer(d))
                go = (go + d.cross(go) * (0.75 if (step // 2) % 2 else -0.75) * r.uniform(0.4, 1.0)).normalized()
                d = (d + go * 0.062).normalized()
                go = (go - d * go.dot(d)).normalized()
            if len(line) > 3:
                trace(m, line, 0.026, "#D25CFF", 0.70, 0.014, taper=True)
        for k, (q, f) in enumerate(((0.0, 1.0), (0.13, 0.70), (0.15, 0.55), (0.12, 0.45))[:count]):
            t = math.radians(first + 60 + 118 * k)
            hit = skin.outer((centre + F @ Vector((math.cos(t), math.sin(t), 0)) * q).normalized())
            lean = (hit[0].normalized() + F @ Vector((math.cos(t), math.sin(t), 0)) * q * 3.5).normalized()
            m.crystal(hit[0] - lean * 0.06, lean, L0 * f * 0.30, L0 * f + 0.05, ("#D977FF", "#FF7CC8")[k % 2], n=5, tip=0.42, glow=0.30, seed=k)
    # banded rim: stone, chalk, lilac, violet, then the hollow
    lip = [d * o.base(d) for d in edge]
    c0 = axis * (cut * 0.98)
    steps = [(1.0, 0.0, None), (0.92, 0.012, "#A48C7C"), (0.845, 0.022, "#FFF3E4"), (0.79, 0.016, "#E7B9F4"), (0.72, 0.0, "#A94FD6"),
             (0.66, -0.16, "#7A35B4"), (0.50, -0.42, "#6C2CA6"), (0.0, -0.58, "#8A3CC4")]
    rings, tone = [], []
    for f, dz, c in steps:
        if f == 0.0:
            rings.append([c0 + axis * dz])
        else:
            rings.append([c0 + (p - c0) * (f * (1 + (r.uniform(-0.02, 0.02) if 0.5 < f < 0.95 else 0))) + axis * dz for p in lip])
        tone.append(c)
    p = m.loft(rings, "crystal", SATIN, caps=(False, False))
    for j, f in enumerate(p.faces):
        i = j // n
        f[m.lcol] = Vector(shade(tone[i + 1], r.uniform(0.92, 1.10)))
        f[m.lglow] = (0.03, 0.06, 0.12, 0.22)[i] if i < 4 else 0.40
        f[m.lrough] = 0.8 if i < 2 else 0.25
    # big crystals: tall ones in the middle that look over the rim, shorter ones leaning in from the wall
    tones = [("#F0559F", "#FFB0DC"), ("#C653E8", "#E9ACFF"), ("#FF7CC0", "#FFD2EC"), ("#9A4FE6", "#CDA4FF"), ("#E85DB0", "#FFBCE2")]
    spots = [(0.06, 20, 1.02, 0.185), (0.27, 80, 0.82, 0.155), (0.28, 200, 0.88, 0.160), (0.27, 320, 0.74, 0.150), (0.33, 140, 0.66, 0.130), (0.34, 262, 0.68, 0.135)]
    spots += [(0.52, 14 + 32.7 * i, r.uniform(0.38, 0.54), r.uniform(0.095, 0.125)) for i in range(11)]
    for i, (q, a, L, R) in enumerate(spots):
        a = math.radians(a)
        out = B @ Vector((math.cos(a), math.sin(a), 0))
        at = c0 + out * q + axis * (-0.56 + 0.50 * (q / 0.66) ** 3)
        d = (axis + out * (0.42 * q / 0.3 if q < 0.4 else -0.55) + rand_dir(r) * 0.10).normalized()
        base, tip = tones[i % len(tones)]
        c = m.lathe([(R * 0.7, 0.0), (R, L * 0.62), (0.0, L)], c=base, n=6, mat=GLOSS)
        rr = random.Random(i)
        face = [rr.uniform(0.82, 1.22) for _ in range(6)]

        def paint(ce, nn):
            k = int((math.atan2(ce.y, ce.x) % TAU) / TAU * 6) % 6
            return shade(tip if ce.z > L * 0.62 else base, face[k] if ce.z < L * 0.62 else lerp(0.92, 1.3, (face[k] - 0.82) / 0.4))
        c.paint(paint, glow=lambda ce, nn: 0.20 if ce.z > L * 0.62 else 0.36)
        m.aim(c, at - d * 0.03, d, (0.3, 0.2, 1))
    m.ao = 0.5
    m.wrap()


@model
def sky_prism():
    m = Sky("sky_prism")
    r = random.Random(22)
    tones = {"c": ("#4FDDF0", "#A6F6FC"), "p": ("#FF6CC0", "#FFB6E2"), "y": ("#FFCB3D", "#FFEDA2")}
    dirs = relax([rand_dir(r) for _ in range(30)], [], 0.70, 30)
    big = [unit(0.35, -0.55, 0.85), unit(0.45, 0.75, 0.30), unit(0.75, -0.25, -0.60), unit(-0.6, 0.1, 0.7), unit(-0.4, -0.8, -0.2), unit(-0.5, 0.5, -0.7)]
    used = []
    for i, d in enumerate(big):
        shaft(m, d, r.uniform(0.165, 0.195), r.uniform(0.92, 1.05), tones["cpy"[i % 3]], i, r)
        used.append(d)
    k = 0
    for d in dirs:
        if min(d.angle(u) for u in used) < 0.42:
            continue
        shaft(m, d, r.uniform(0.10, 0.14), r.uniform(0.52, 0.82), tones["ycp"[k % 3]], 40 + k, r)
        used.append(d)
        k += 1
    core = m.ball(0.24, sub=1, c="#F6E9FF", glow=0.25)
    core.jitter(0.03, 3).paint(patches(["#BFA8E8", "#E9DBFF", "#FFFFFF"], 2.0, 3))
    m.wrap()


def shaft(m, d, R, L, tone, seed, r, n=6):
    """Long crystal from the middle outwards: narrow foot, wide shoulder, bright point, a darker foot that glows."""
    prof = [(R * 0.55, 0.04), (R, L * 0.62), (R * 0.93, L * 0.74), (0.0, L)]
    p = m.lathe(prof, c=tone[0], mat=GLOSS, glow=0.30, n=n)
    rr = random.Random(seed)
    face = [rr.uniform(0.80, 1.28) for _ in range(n)]
    tip = [rr.uniform(1.0, 1.5) for _ in range(n)]

    def paint(ce, nn):
        k = int((math.atan2(ce.y, ce.x) % TAU) / TAU * n) % n
        if ce.z > L * 0.74:
            return shade(tone[1], tip[k])
        if ce.z > L * 0.62:
            return shade(tone[1], 1.2)
        return shade(tone[0], face[k])
    p.paint(paint)
    p.rotate(0, 0, rr.uniform(0, 60))
    # not perfectly straight points
    off = Vector((rr.uniform(-0.3, 0.3), rr.uniform(-0.3, 0.3), 0)) * R
    p.displace(lambda c: c + off if c.z > L * 0.98 else c)
    return m.aim(p, (0, 0, 0), d, (0.3, 0.2, 1))


@model
def sky_diamond():
    m = Sky("sky_diamond")
    r = random.Random(5)
    # brilliant cut: table, star and bezel facets, girdle, pavilion
    R, table, crown, pav = 0.92, 0.52, 0.30, 0.98
    g = 0.020
    pts = []
    for k in range(8):
        a = TAU * k / 8
        pts.append(Vector((table * math.cos(a), table * math.sin(a), crown)))                       # table corners
        b = a + TAU / 16
        q = lerp(table, R, 0.46)
        pts.append(Vector((q * 1.02 * math.cos(b), q * 1.02 * math.sin(b), crown * 0.60)))            # star / bezel meeting points
        pts.append(Vector((R * 0.52 * math.cos(b), R * 0.52 * math.sin(b), -pav * 0.52)))             # lower halves meeting points
    for k in range(16):
        a = TAU * k / 16
        for z in (g, -g):
            pts.append(Vector((R * math.cos(a), R * math.sin(a), z)))
    pts.append(Vector((0, 0, -pav)))
    d = m.hull(pts, mat=GLASS)
    up = ["#DDF6FF", "#A9E4FB", "#F4FDFF", "#8AD3F5", "#CFE3FF", "#B9F0FF"]
    down = ["#4FB4EA", "#9ADCFA", "#2F8FD6", "#D9F5FF", "#73A6F2", "#5FC9EE", "#B7C6FF"]

    def sector(ce):
        return int((math.atan2(ce.y, ce.x) % TAU) / TAU * 32)

    def cut(ce, n):
        if n.z > 0.95:
            return "#D3F1FD"
        if abs(ce.z) < g:
            return "#FFFFFF"
        k = sector(ce)
        return shade(up[(k * 5 + int(ce.z * 40)) % len(up)] if ce.z > 0 else down[(k * 3 + int(-ce.z * 9)) % len(down)], r.uniform(0.94, 1.06))
    d.paint(cut, glow=lambda ce, n: 0.10 if ce.z > 0 else 0.26)
    for k in range(8):                       # what one sees through the table: a star
        a, b = TAU * k / 8, TAU * (k + 1) / 8
        q, z, c = table * 0.88, crown + 0.004, (a + b) / 2
        m.raw([(0, 0, z), (q * math.cos(a), q * math.sin(a), z), (q * 0.55 * math.cos(c), q * 0.55 * math.sin(c), z)], [(0, 1, 2)], "#FFFFFF", GLASS, 0.18)
        m.raw([(0, 0, z), (q * 0.55 * math.cos(c), q * 0.55 * math.sin(c), z), (q * math.cos(b), q * math.sin(b), z)], [(0, 1, 2)], "#7CC8F2", GLASS, 0.18)
    m.all().rotate(-13, -10, 0)
    # rough rock that did not let go of it
    o = Orb(9)
    o.base = lambda q: 1 + 0.15 * fbm(q, 1.2, 6.0, 2) + 0.05 * fbm(q, 3.0, 2.0, 2)
    o.fill(0.34)
    rock = o.build(m, 0.70, scale=(1.05, 1.05, 0.72), glow=0.10)
    rock.displace(lambda c: Vector((c.x, c.y, min(c.z, 0.24 + 0.10 * noise.noise(c * 4)))))
    rock.paint(patches(["#B09A90", "#D2B8A2", "#EED8BE", "#C0A698"], 1.4, 9, 0.06))
    rock.move(-0.10, 0.10, -0.82)
    skin = Skin(m, [rock])
    for i in range(9):                       # claws of stone around the point
        a = TAU * i / 9 + r.uniform(-0.12, 0.12)
        hit = skin.cast((0.50 * math.cos(a) - 0.10, 0.50 * math.sin(a) + 0.10, 2), (0, 0, -1))
        if hit:
            s = r.uniform(0.15, 0.22)
            t = r.choice(("#C0A698", "#E2CAB0", "#B09A90"))
            b = m.ball(s, sub=0, c=t, glow=0.10, scale=(1, r.uniform(0.8, 1.2), r.uniform(1.0, 1.5)))
            b.jitter(s * 0.18, i + 3).paint(facets(t, 0.88, 1.15, i)).rotate(r.uniform(-20, 20), r.uniform(-20, 20), 0).move(*(hit[0] + Vector((0, 0, s * 0.35))))
    for i, (la, lo) in enumerate(((-8, -62), (-26, 8), (-14, 110), (-10, 200), (-45, -100), (-40, 160))):
        hit = skin.outer(polar(la, lo), (-0.10, 0.10, -0.82))
        m.crystal(hit[0] - hit[1] * 0.04, (hit[1] + rand_dir(r) * 0.3).normalized(), 0.065, 0.22, "#8FE0FF", n=5, tip=0.45, glow=0.30, seed=i)
    m.ao = 0.45
    m.wrap()


@model
def sky_glassmoon():
    m = Sky("sky_glassmoon")
    r = random.Random(31)
    lamp = unit(0.45, -0.35, -0.80)          # light gathers on the far side of a glass ball
    sites = [rand_dir(r) for _ in range(40)]
    for i, (s, q) in enumerate(voronoi(sites, 4)):
        # every cell is one cut facet with smaller facets glimpsed through it
        n = len(q)
        mid = sum(q, Vector()) / n
        w = sum((c - mid).length for c in q) / n
        t = clamp(0.5 + 1.3 * fbm(s, 1.2, 4.0, 2))
        lit = smooth(-0.55, 0.95, s.dot(lamp))
        deep = mix("#4FBFB4", "#9A7FE0", smooth(0.3, 0.7, t))
        pale = mix("#C4FBE9", "#E6D6FF", smooth(0.3, 0.7, t))
        body = mix(deep, pale, 0.30 + 0.60 * lit)
        shift = rand_dir(r)
        heart = mid + (shift - s * shift.dot(s)) * w * 0.25
        inner = [mid + (c - mid) * 0.945 for c in q]
        halves = [(inner[k] + inner[(k + 1) % n]) / 2 for k in range(n)]
        ring = [heart + (h - heart) * 0.50 for h in halves]
        co = list(q) + inner + ring + [heart]
        fs, tone, gl = [], [], []
        for k in range(n):
            j = (k + 1) % n
            fs.append((k, j, n + j, n + k))
            tone.append(mix(pale, "#FFFFFF", 0.55))
            gl.append(0.16)
            fs.append((n + k, n + j, 2 * n + k))
            tone.append(shade(body, r.uniform(0.86, 1.04)))
            gl.append(0.06 + 0.12 * lit)
            fs.append((n + j, 2 * n + j, 2 * n + k))
            tone.append(shade(mix(body, pale, 0.45), r.uniform(0.98, 1.22)))
            gl.append(0.10 + 0.16 * lit)
            fs.append((2 * n + k, 2 * n + j, 3 * n))
            v = r.random()
            tone.append("#FFFFFF" if v > 0.70 else (mix(body, "#FFFFFF", 0.5) if v > 0.35 else shade(deep, 0.95)))
            gl.append((0.40 if v > 0.70 else 0.12) + 0.14 * lit)
        p = m.raw(co, fs, body, GLASS)
        for f, c, g in zip(p.faces, tone, gl):
            f[m.lcol], f[m.lglow] = Vector(col(c)), g
    m.ao = 0.0
    m.wrap()


@model
def sky_gemplanet():
    m = Sky("sky_gemplanet")
    r = random.Random(18)
    m.ball(0.90, sub=2, c="#FFB83D", glow=0.62)
    teal = ["#2FC9BE", "#58E0D0", "#1FAFB4", "#86F0DF"]
    mag = ["#E0479C", "#F56BB6", "#C23A92", "#FF92CC"]
    sites = [rand_dir(r) for _ in range(48)]
    for i, (s, q) in enumerate(voronoi(sites, 3)):
        n = len(q)
        w = sum(c.angle(s) for c in q) / n
        land = fbm(s, 1.15, 2.7, 2) > -0.02
        pal = teal if land else mag
        base = r.choice(pal)
        h = r.uniform(0.98, 1.03) + (0.03 if land else 0.0)
        a, b, c = inset(s, q, 0.020), inset(s, q, 0.020 + w * 0.16), inset(s, q, 0.020 + w * 0.46)
        plane = min(d.dot(s) for d in c)
        top = [d * (h * plane / d.dot(s)) for d in c]            # flat table
        rows = [[d * 0.87 for d in a], [d * (h - 0.075) for d in b], top]
        p = m.loft(rows, base, GLOSS, 0.10, caps=(False, True))
        for j, f in enumerate(p.faces):
            k = j // n
            if k == 0:
                f[m.lcol] = Vector(shade(mix(base, "#FFD9F2", 0.22), r.uniform(0.80, 0.98)))
                f[m.lglow] = 0.22
            elif k == 1:
                f[m.lcol] = Vector(shade(base, r.uniform(0.95, 1.42)))
                f[m.lglow] = 0.14
            else:
                f[m.lcol] = Vector(shade(base, 1.32))
                f[m.lglow] = 0.12
        if r.random() < 0.20:   # mountains, naturally also gems
            for _ in range(r.choice((2, 3))):
                d = (s + rand_dir(r) * w * 0.45).normalized()
                L = r.uniform(0.14, 0.27)
                m.crystal(d * (h - 0.06), (d + rand_dir(r) * 0.18).normalized(), r.uniform(0.045, 0.07), L, r.choice(mag if land else teal), n=5, tip=0.5, glow=0.30, seed=i)
    m.ao = 0.4
    m.wrap()
