"""Extra modelling helpers for the home planet art: characters, hats, machines, decor and effects.

Sits on top of kit.py, which stays untouched. Everything here adds ordinary kit Parts to a kit Model.
"""
import time

import kit
from kit import *
from mathutils.bvhtree import BVHTree

UP = (0, 0, 1)

# Half metallic: under a night sky a full metal mirrors the dark and turns black, this keeps brass looking like brass.
METAL = (0.36, 0.42)
POLISHED = (0.18, 0.55)


# ---------------------------------------------------------------- shading
_SPOTS = [(1 / 3, 1 / 3, 1 / 3)] + [tuple(0.70 if j == i else 0.15 for j in range(3)) for i in range(3)] \
    + [tuple(0.08 if j == i else 0.46 for j in range(3)) for i in range(3)]


def _fit(values):
    """Corner values of the plane that lies closest to the samples at _SPOTS. Buried samples hardly count."""
    w = [1.0 if v > 0.25 else 0.05 + 3.8 * v for v in values]
    total = sum(w)
    mean = sum(a * b for a, b in zip(w, values)) / total
    A, r = Matrix(((0, 0, 0), (0, 0, 0), (0, 0, 0))), Vector((0, 0, 0))
    for i in range(3):
        A[i][i] = 0.08 * total  # a little stiffness, against wild slopes on narrow evidence
    for b, a, v in zip(_SPOTS, w, values):
        for i in range(3):
            r[i] += a * b[i] * (v - mean)
            for j in range(3):
                A[i][j] += a * b[i] * b[j]
    x = A.inverted() @ r
    lo, hi = max(0.0, min(values) - 0.10), min(1.0, max(values) + 0.05)
    return [max(lo, min(hi, mean + q)) for q in x]


def bake(self):
    """The kit's bake with a fairer occlusion. The kit looks out from the corners only, so a large face whose corners
    are tucked into a neighbouring part turned dark as a whole. Here every face is also sampled inside, and where that
    disagrees the corners get the values that fit what can be seen of the face."""
    bm = self.bm.copy()
    lcol, lglow = bm.faces.layers.float_vector["col"], bm.faces.layers.float["glow"]
    lrough, lmetal = bm.faces.layers.float["rough"], bm.faces.layers.float["metal"]
    luv = bm.loops.layers.uv["uv"]
    bmesh.ops.triangulate(bm, faces=bm.faces[:], quad_method="BEAUTY", ngon_method="BEAUTY")
    bm.normal_update()
    lo, hi = self.size()
    diag = (hi - lo).length
    reach = diag * self.ao_dist
    tree = BVHTree.FromBMesh(bm) if self.ao > 0 else None
    rays = []
    for i in range(20):  # the same cosine weighted hemisphere as in the kit
        u, ph = (i + 0.5) / 20, i * 2.399963
        rays.append((math.sqrt(u) * math.cos(ph), math.sqrt(u) * math.sin(ph), math.sqrt(1 - u)))
    cache = {}

    def key(co, n):
        return (round(co.x, 4), round(co.y, 4), round(co.z, 4), round(n.x, 2), round(n.y, 2), round(n.z, 2))

    def light(co, n):
        t = n.orthogonal().normalized()
        b = n.cross(t)
        start, lost = co + n * (diag * 0.004), 0.0
        for x, y, z in rays:
            d = t * x + b * y + n * z
            hit = tree.ray_cast(start, d, reach)
            dist = hit[3] if hit[0] is not None else None
            if self.ground is not None and d.z < -1e-4:
                g = (self.ground - start.z) / d.z
                if 0 <= g < reach and (dist is None or g < dist):
                    dist = g
            if dist is not None:
                lost += 1.0 - dist / reach
        return 1.0 - lost / len(rays)

    def corners(f):
        return [(l.vert.co, (l.vert.normal if f.smooth else f.normal) if f.normal.length > 0 else Vector((0, 0, 1))) for l in f.loops]

    def is_team(c):
        return c[0] > 0.995 and c[1] < 0.005 and c[2] > 0.995

    share = {}  # corners at the same place with the same normal share one value, so that flat areas stay even
    if tree is not None:
        for f in bm.faces:
            if f[lglow] >= 0.9 or is_team(f[lcol]):
                continue
            cs = corners(f)
            v = []
            for co, n in cs:
                k = key(co, n)
                if k not in cache:
                    cache[k] = light(co, n)
                v.append(cache[k])

            def inside(b):
                n = sum((q[1] * w for q, w in zip(cs, b)), Vector())
                return light(sum((q[0] * w for q, w in zip(cs, b)), Vector()), n.normalized() if n.length > 1e-6 else f.normal)

            mid = inside(_SPOTS[0])
            if abs(mid - sum(v) / 3) > 0.05:
                v = _fit([mid] + [inside(b) for b in _SPOTS[1:]])
            area = f.calc_area() + 1e-9
            for (co, n), x in zip(cs, v):
                s = share.setdefault(key(co, n), [0.0, 0.0])
                s[0] += x * area
                s[1] += area
    out, self.lit = [], []
    for f in bm.faces:
        c0, glow = tuple(f[lcol]), f[lglow]
        uvm, team, tri, lit = (f[lrough], f[lmetal]), is_team(c0), [], []
        for loop, (co, n) in zip(f.loops, corners(f)):
            c, a = c0, None
            if not team:
                if self.vcol:
                    c = col(self.vcol(co, n, c0))
                if tree is not None and glow < 0.9:
                    s = share[key(co, n)]
                    a = s[0] / s[1]
                    q = 1.0 - (1.0 - a) * self.ao * (1.0 - glow)
                    # creases go darker and a touch cooler, like bounced night light
                    c = (c[0] * q, c[1] * (q ** 0.95), c[2] * (q ** 0.85))
            lit.append(a)
            tri.append((tuple(co), tuple(n), (c[0], c[1], c[2], glow), tuple(loop[luv].uv) if self.real_uv else uvm))
        out.append(tri)
        self.lit.append(lit)
    bm.free()
    self.data = out
    return out


Model.bake = bake  # for the scripts that import this module; the kit itself stays as it is


# ---------------------------------------------------------------- directions
def aim_x(d, up=UP):
    """Euler degrees that turn +X along d, with Z as close to up as possible."""
    x, u = Vector(d).normalized(), Vector(up).normalized()
    if abs(x.dot(u)) > 0.995:
        u = Vector((0, 1, 0)) if abs(x.y) < 0.9 else Vector((1, 0, 0))
    y = u.cross(x).normalized()
    z = x.cross(y).normalized()
    return tuple(math.degrees(a) for a in Matrix((x, y, z)).transposed().to_euler())


def aim_z(d, front=(1, 0, 0)):
    """Euler degrees that turn +Z along d, with X as close to front as possible."""
    z, u = Vector(d).normalized(), Vector(front).normalized()
    if abs(z.dot(u)) > 0.995:
        u = Vector((0, 1, 0)) if abs(z.y) < 0.9 else Vector((0, 0, 1))
    x = (u - z * u.dot(z)).normalized()
    y = z.cross(x).normalized()
    return tuple(math.degrees(a) for a in Matrix((x, y, z)).transposed().to_euler())


def polar(r, deg, z=0.0):
    a = math.radians(deg)
    return Vector((r * math.cos(a), r * math.sin(a), z))


# ---------------------------------------------------------------- curves
def circle(r, n, z=0.0, a0=0.0):
    return [polar(r, a0 + 360.0 * i / n, z) for i in range(n)]


def catmull(pts, per=6, closed=False):
    """Smooth curve through points."""
    p = [Vector(q) for q in pts]
    n = len(p)
    out = []
    for i in range(n if closed else n - 1):
        if closed:
            a, b, c, d = p[(i - 1) % n], p[i], p[(i + 1) % n], p[(i + 2) % n]
        else:
            b, c = p[i], p[i + 1]
            a = p[i - 1] if i else b * 2 - c
            d = p[i + 2] if i + 2 < n else c * 2 - b
        for k in range(per):
            t = k / per
            out.append(0.5 * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t
                              + (3 * b - a - 3 * c + d) * t * t * t))
    if not closed:
        out.append(p[-1])
    return out


def resample(pts, step, closed=False):
    """Even spacing along a polyline."""
    p = [Vector(q) for q in pts]
    if closed:
        p = p + [p[0]]
    lens = [0.0]
    for a, b in zip(p, p[1:]):
        lens.append(lens[-1] + (b - a).length)
    n = max(3 if closed else 1, int(round(lens[-1] / step)))
    out, j = [], 0
    for i in range(n if closed else n + 1):
        s = lens[-1] * i / n
        while j < len(p) - 2 and lens[j + 1] < s:
            j += 1
        seg = lens[j + 1] - lens[j]
        out.append(p[j].lerp(p[j + 1], (s - lens[j]) / seg if seg > 1e-9 else 0.0))
    return out


def sag(a, b, drop, n=6):
    """A hanging line between two points."""
    a, b = Vector(a), Vector(b)
    return [a.lerp(b, i / n) - Vector((0, 0, drop * 4 * (i / n) * (1 - i / n))) for i in range(n + 1)]


# ---------------------------------------------------------------- sections for sweep()
def rect(w, h, b=0.0):
    """Rectangle, with cut corners when b > 0. w is across, h along the up direction."""
    x, y = w / 2, h / 2
    if b <= 0:
        return [(-x, -y), (x, -y), (x, y), (-x, y)]
    return [(-x + b, -y), (x - b, -y), (x, -y + b), (x, y - b), (x - b, y), (-x + b, y), (-x, y - b), (-x, -y + b)]


def ngon(r, n, a0=0.0):
    return [(r * math.cos(TAU * i / n + a0), r * math.sin(TAU * i / n + a0)) for i in range(n)]


def sweep(m, pts, section, up=UP, closed=False, size=None, c="rock", mat=MATTE, glow=0.0, smooth=False):
    """Sweep a 2D section [(across, up), ...] along points. up: vector, list, or fn(point). size: scale per point.
    Part.faces keeps the order: for every step along the path, for every side of the section."""
    bv, bf = m._snap()
    pts = [Vector(p) for p in pts]
    n, k, rings = len(pts), len(section), []
    for i, p in enumerate(pts):
        t = (pts[(i + 1) % n] - pts[i - 1]) if closed else (pts[min(i + 1, n - 1)] - pts[max(i - 1, 0)])
        t.normalize()
        u = Vector(up(p)) if callable(up) else Vector(up[i]) if isinstance(up, list) else Vector(up)
        s = t.cross(u)
        s = s.normalized() if s.length > 1e-5 else t.orthogonal().normalized()
        u = s.cross(t).normalized()
        q = size[i] if size else 1.0
        rings.append([m.bm.verts.new(p + s * (a * q) + u * (b * q)) for a, b in section])
    for i in range(n if closed else n - 1):
        a, b = rings[i], rings[(i + 1) % n]
        for j in range(k):
            m.bm.faces.new([a[j], a[(j + 1) % k], b[(j + 1) % k], b[j]])
    if not closed:
        m.bm.faces.new(list(reversed(rings[0])))
        m.bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(m.bm, faces=[f for f in m.bm.faces if f not in bf])
    return m._add(bv, bf, c, mat, glow, smooth)


def rope(m, pts, r, c="#D8B47C", c2="#A87C48", n=6, closed=False, step=None, up=UP):
    """Twisted rope: a swept hexagon with a diagonal two tone pattern."""
    pts = resample(pts, step or r * 1.9, closed)
    p = sweep(m, pts, ngon(r, n), up, closed, c=c)
    a, b, seam = col(c), col(c2), shade(c2, 0.8)
    for i, f in enumerate(p.faces):
        f[m.lcol] = Vector((a, mix(a, b, 0.45), seam if n == 6 else b)[(i // n + i % n) % 3])
    return p


# ---------------------------------------------------------------- straight pieces
def beam(m, a, b, w, h=None, c="wood", mat=MATTE, glow=0.0, bevel=0.0, up=UP, over=0.0):
    """Rectangular bar from a to b; w across, h along up. over makes both ends longer."""
    a, b = Vector(a), Vector(b)
    return m.box(((b - a).length + over * 2, w, w if h is None else h), (a + b) / 2, aim_x(b - a, up), c, mat, glow, bevel)


def pipe(m, a, b, r, r2=None, c="steel", mat=METAL, glow=0.0, n=8, bevel=0.0, smooth=False, caps=True):
    """Round bar from a to b."""
    a, b = Vector(a), Vector(b)
    return m.cyl(r, r if r2 is None else r2, (b - a).length, (a + b) / 2, aim_z(b - a), c, mat, glow, n, bevel, 1, smooth, caps)


def rivet(m, loc, normal=UP, r=0.02, c="brass", mat=METAL, n=6, h=0.6):
    return m.lathe([(r, 0.0), (r * 0.72, r * h * 0.75), (0.0, r * h)], loc, aim_z(normal), c, mat, 0.0, n)


def vary(part, amt=0.08, seed=1, c=None):
    """Hand painted look: every face gets a slightly different brightness of its own colour."""
    rr = random.Random(seed)
    part._alive()
    lay = part.m.lcol
    for f in part.faces:
        base = col(c) if c is not None else tuple(f[lay])
        if base[0] > 0.995 and base[1] < 0.005 and base[2] > 0.995:
            continue
        f[lay] = Vector(shade(base, 1.0 + rr.uniform(-amt, amt)))
    return part


def tone(c, amt, rr):
    return shade(c, 1.0 + rr.uniform(-amt, amt))


def cut(m, part, where):
    """Delete the faces of a part for which where(centre, normal) is true."""
    part._alive()
    bmesh.ops.delete(m.bm, geom=[f for f in part.faces if where(f.calc_center_median(), f.normal)], context="FACES")
    part._alive()
    return part


def bury(m, part, balls, k=0.93):
    """Delete the faces of a part that lie wholly inside one of balls: (centre, radius) or (centre, (rx, ry, rz)).
    k allows for the other balls being faceted, so that nothing visible is lost."""
    part._alive()
    ell = []
    for c, r in balls:
        r = tuple(r) if isinstance(r, (tuple, list, Vector)) else (r, r, r)
        ell.append((Vector(c), [q * k for q in r]))

    def inside(f):
        return any(all(sum(((v.co[i] - c[i]) / r[i]) ** 2 for i in range(3)) < 1 for v in f.verts) for c, r in ell)
    bmesh.ops.delete(m.bm, geom=[f for f in part.faces if inside(f)], context="FACES")
    part._alive()
    alone = [f for f in part.faces if all(len(e.link_faces) < 2 for e in f.edges)]
    if alone:
        bmesh.ops.delete(m.bm, geom=alone, context="FACES")
        part._alive()
    return part


def touch(part, o, d):
    """Point and normal where a part meets a ray that comes from outside, from direction d, towards o."""
    part._alive()
    at = {v: i for i, v in enumerate(part.verts)}
    tree = BVHTree.FromPolygons([v.co for v in part.verts], [[at[v] for v in f.verts] for f in part.faces])
    d = Vector(d).normalized()
    p, n, _, _ = tree.ray_cast(Vector(o) + d * 3, -d)
    return (p, n) if p else (Vector(o), d)


# ---------------------------------------------------------------- shapes on a sphere around +X (visor, eyes)
def dome_patch(m, R, at, limit, n=32, rings=6, c="ink", mat=GLASS, glow=0.0, smooth=True):
    """Part of a sphere looking along +X. limit(phi) = half opening angle in degrees, phi 0 is +Y and 90 is +Z."""
    bv, bf = m._snap()
    at = Vector(at)

    def pt(phi, k):
        t, p = math.radians(limit(phi) * k), math.radians(phi)
        return at + Vector((math.cos(t), math.sin(t) * math.cos(p), math.sin(t) * math.sin(p))) * R

    mid = m.bm.verts.new(at + Vector((R, 0, 0)))
    rows = [[m.bm.verts.new(pt(360.0 * i / n, (j + 1) / rings)) for i in range(n)] for j in range(rings)]
    for i in range(n):
        k = (i + 1) % n
        m.bm.faces.new([mid, rows[0][i], rows[0][k]])
        for j in range(rings - 1):
            m.bm.faces.new([rows[j][i], rows[j + 1][i], rows[j + 1][k], rows[j][k]])
    return m._add(bv, bf, c, mat, glow, smooth), [pt(360.0 * i / n, 1.0) for i in range(n)]


def arc_patch(m, R, at, limit, phi0, phi1, k0, k1, n=8, c="sky", mat=GLASS, glow=0.0, taper=0.3):
    """A highlight streak that follows the edge of a dome_patch, between k0 and k1 of its opening."""
    bv, bf = m._snap()
    at = Vector(at)
    rows = []
    for i in range(n + 1):
        f = i / n
        phi = phi0 + (phi1 - phi0) * f
        w = min(1.0, math.sqrt(max(0.0, 1 - (2 * f - 1) ** 2)) / max(1e-6, math.sqrt(1 - (1 - 2 * taper) ** 2)))
        mid, half = (k0 + k1) / 2, (k1 - k0) / 2 * max(w, 0.02)
        row = []
        for k in (mid - half, mid + half):
            t, p = math.radians(limit(phi) * k), math.radians(phi)
            row.append(m.bm.verts.new(at + Vector((math.cos(t), math.sin(t) * math.cos(p), math.sin(t) * math.sin(p))) * R))
        rows.append(row)
    for a, b in zip(rows, rows[1:]):
        m.bm.faces.new([a[0], a[1], b[1], b[0]])
    return m._add(bv, bf, c, mat, glow, True)


def sphere_poly(m, R, outline, back=0.01, c="white", mat=SATIN, glow=1.0, x0=None):
    """A flat outline [(y, z), ...], counter-clockwise seen from the front, wrapped on a sphere of radius R.
    The point y = z = 0 lies at x = 0 unless x0 is given. A short skirt closes the gap behind it."""
    bv, bf = m._snap()
    x0 = -R if x0 is None else x0

    def lift(y, z, r):
        return Vector((math.sqrt(max(0.0, r * r - y * y - z * z)) + x0, y, z))

    front = [m.bm.verts.new(lift(y, z, R)) for y, z in outline]
    rear = [m.bm.verts.new(lift(y, z, R - back)) for y, z in outline]
    m.bm.faces.new(front)
    k = len(outline)
    for i in range(k):
        m.bm.faces.new([front[(i + 1) % k], front[i], rear[i], rear[(i + 1) % k]])
    return m._add(bv, bf, c, mat, glow, False)


def stroke(pts, w, cap=4):
    """Outline of a thick 2D line with round ends."""
    p = [Vector((a, b)) for a, b in pts]
    left, right = [], []
    for i in range(len(p)):
        d = (p[min(i + 1, len(p) - 1)] - p[max(i - 1, 0)]).normalized()
        nrm = Vector((-d.y, d.x)) * (w / 2)
        left.append(p[i] + nrm)
        right.append(p[i] - nrm)

    def round_end(at, d):
        a0 = math.atan2(-d.x, d.y)
        return [at + Vector((math.cos(a0 + math.pi * i / cap), math.sin(a0 + math.pi * i / cap))) * (w / 2) for i in range(1, cap)]

    end = round_end(p[-1], (p[-1] - p[-2]).normalized())
    start = round_end(p[0], (p[0] - p[1]).normalized())
    return [tuple(v) for v in right + end + list(reversed(left)) + start]


# ---------------------------------------------------------------- shared props
def star2d(r, r2, n=5, a0=90.0):
    return [((r if i % 2 == 0 else r2) * math.cos(math.radians(a0 + 180.0 * i / n)),
             (r if i % 2 == 0 else r2) * math.sin(math.radians(a0 + 180.0 * i / n))) for i in range(n * 2)]


def fish2d(s=1.0):
    """Side view of a chubby fish, nose at +x, about 2 s long, counter-clockwise."""
    pts = [(1.0, 0.02), (0.82, 0.24), (0.45, 0.42), (0.0, 0.42), (-0.42, 0.2), (-0.62, 0.1), (-1.0, 0.42), (-0.86, 0.0),
           (-1.0, -0.42), (-0.62, -0.1), (-0.42, -0.2), (0.0, -0.42), (0.45, -0.4), (0.82, -0.22)]
    return [(x * s, y * s) for x, y in pts]


# ---------------------------------------------------------------- checks, rig file, previews
def audit(m):
    """Warn about inverted closed shells, loose vertices and faces without area. Returns the number of open shells."""
    bm, seen, bad, opened = m.bm, set(), 0, 0
    bm.normal_update()
    for f in bm.faces:
        if f in seen:
            continue
        stack, shell = [f], []
        seen.add(f)
        while stack:
            g = stack.pop()
            shell.append(g)
            for e in g.edges:
                for h in e.link_faces:
                    if h not in seen:
                        seen.add(h)
                        stack.append(h)
        if all(len(e.link_faces) == 2 for g in shell for e in g.edges):
            o = shell[0].verts[0].co.copy()
            vol = 0.0
            for g in shell:
                v = [w.co - o for w in g.verts]
                for i in range(1, len(v) - 1):
                    vol += v[0].dot(v[i].cross(v[i + 1])) / 6.0
            if vol < -1e-9:
                bad += 1
                ce = sum((g.calc_center_median() for g in shell), Vector()) / len(shell)
                print("AUDIT %s: inverted shell at (%.2f, %.2f, %.2f), %d faces" % (m.name, *ce, len(shell)))
        else:
            opened += 1
    loose = [v for v in bm.verts if not v.link_faces]
    flat = [f for f in bm.faces if f.calc_area() < 1e-10]
    if loose or flat:
        print("AUDIT %s: %d loose vertices, %d faces without area, near %s"
              % (m.name, len(loose), len(flat), [tuple(round(x, 3) for x in f.calc_center_median()) for f in flat[:4]]))
    return opened


def rig(values):
    """Merge values into Art/meshes/rig.json."""
    path = os.path.join(MESHES, "rig.json")
    lock = path + ".lock"
    for _ in range(200):
        try:
            os.close(os.open(lock, os.O_CREAT | os.O_EXCL))
            break
        except FileExistsError:
            time.sleep(0.05)
    try:
        data = json.load(open(path, encoding="utf-8")) if os.path.exists(path) else {}

        def merge(a, b):
            for k, v in b.items():
                if isinstance(v, dict) and isinstance(a.get(k), dict):
                    merge(a[k], v)
                else:
                    a[k] = v

        merge(data, values)
        with open(path, "w", encoding="utf-8") as fh:
            json.dump(data, fh, indent=2)
            fh.write("\n")
    finally:
        os.remove(lock)
    return data


def load_rig():
    return json.load(open(os.path.join(MESHES, "rig.json"), encoding="utf-8"))


def one_sided():
    """Previews show what the game shows: back faces are culled, so holes and flipped faces are visible."""
    mat = kit._mat()
    mat.use_backface_culling = True
    return mat


def run(models, sheets=None, thumbs=None, before=None):
    """Command line entry. No words: build every model. Otherwise model names, "sheets", "sheet:<name>",
    "thumbs" or "thumb:<name>"."""
    words = args()
    names = [w for w in words if w in models]
    if not words:
        names = list(models)
    t0 = time.time()
    for n in names:
        m = models[n]()
        audit(m)
        m.finish()
    if before and (not words or names):
        before()
    one_sided()
    for key, fn in (sheets or {}).items():
        if "sheets" in words or "sheet:" + key in words:
            fn()
    for key, fn in (thumbs or {}).items():
        if "thumbs" in words or "thumb:" + key in words:
            fn()
    unknown = [w for w in words if w not in models and w not in ("sheets", "thumbs") and ":" not in w]
    if unknown:
        print("UNKNOWN", unknown)
    print("TIME %.1f s" % (time.time() - t0))
