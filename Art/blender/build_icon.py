"""The icon of the game: Saturn on a fish hook. Writes Art/icon/icon_1024.png and Build/Windows/Application.ico.
Usage: blender -b --factory-startup -P Art/blender/build_icon.py"""
import os, struct, sys, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from kit import *
import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "Art", "icon")
os.makedirs(OUT, exist_ok=True)
N = 1024


def put(tris, matrix):
    return [[(tuple(matrix @ Vector(co)), tuple((matrix.to_3x3() @ Vector(n)).normalized()), c, uv) for co, n, c, uv in t] for t in tris]


def hook_mesh():
    """A plain J hook with an eye, thick enough to read at 16 pixels. The shank is on +Y, the bend at the bottom."""
    m = Model("icon_hook", 3)
    R, top = 0.62, 1.55
    pts = [(0, R, top - 0.05 * 0), (0, R, 0.9), (0, R, 0.3)]
    for i in range(1, 15):
        a = math.pi * i / 14
        pts.append((0, R * math.cos(a), -R * math.sin(a)))
    pts += [(0, -R, 0.10), (0, -R, 0.22)]
    m.tube(pts, 0.135, c="#F6ECD8", mat=GLOSS, n=10, smooth=True)
    m.cyl(0.0, 0.21, 0.46, loc=(0, -R, 0.42), rot=(180, 0, 0), c="#F6ECD8", mat=GLOSS, n=10, smooth=True)
    m.tube([(0, R, top + 0.35), (0, R, 4.0)], 0.045, c="#F6ECD8", mat=GLOSS, n=8, smooth=True)
    m.torus(0.23, 0.095, loc=(0, R, top + 0.20), rot=(0, 90, 0), c="#E8533F", mat=GLOSS, n=20, m=8, smooth=True)
    m.cyl(0.18, 0.18, 0.34, loc=(0, R, top - 0.22), c="#E8533F", mat=GLOSS, n=14, smooth=True)
    return m


def tris_of(m):
    name = m.name
    m.finish()
    t = load(name)
    os.remove(os.path.join(MESHES, name + ".hlsm"))
    return t


def view():
    fwd = Vector((-1, 0, 0))
    scene(N, N, transparent=True, bg="#5A6A96", ortho=4.0, cam=(60, 0, 0), look=(0, 0, 0), samples=64)
    planet = Matrix.Rotation(math.radians(24), 4, "X") @ Matrix.Rotation(math.radians(20), 4, "Y")
    ring = load("whopper_saturn_ring")
    far = max(math.hypot(v[0][0], v[0][1]) for t in ring for v in t)
    # the plane of the hook goes through the middle of Saturn: the near half of the ring runs in front of it, the far half behind
    s = 1.66 / far
    base = Matrix.Translation((0, -0.22, -0.34)) @ planet @ Matrix.Scale(s, 4)
    to_object("saturn", put(load("whopper_saturn"), base))
    to_object("ring", put(ring, base))
    # the point comes up between planet and ring, the shank passes outside
    hk = Matrix.Translation((0, 0.955, 0.0)) @ Matrix.Scale(0.72, 4)
    to_object("hook", put(tris_of(hook_mesh()), hk))
    render(os.path.join(OUT, "saturn_raw.png"))


def pixels(path):
    im = bpy.data.images.load(path)
    im.colorspace_settings.name = "Non-Color"
    a = np.empty(len(im.pixels), np.float32)
    im.pixels.foreach_get(a)
    return a.reshape(im.size[1], im.size[0], 4)[::-1].copy()


def shrink(a, n):
    """Area average for any ratio."""
    m = a.shape[0]
    if m == n:
        return a
    edges = np.linspace(0, m, n + 1)
    w = np.zeros((n, m), np.float32)
    for i in range(n):
        lo, hi = edges[i], edges[i + 1]
        for j in range(int(lo), min(m, int(math.ceil(hi)))):
            w[i, j] = min(hi, j + 1) - max(lo, j)
    w /= w.sum(1, keepdims=True)
    return np.einsum("ij,jkc,lk->ilc", w, a, w, optimize=True)


def back(n=N):
    """A dark tile with round corners, a glow behind the planet and a few stars."""
    y, x = np.mgrid[0:n, 0:n].astype(np.float32) / n + 0.5 / n
    t = y[..., None]
    c = (1 - t) * np.array([0x2A, 0x78, 0x84]) + t * np.array([0x10, 0x22, 0x3A])
    g = np.exp(-(((x - 0.5) ** 2 + (y - 0.56) ** 2) / 0.075))[..., None]
    c = c * (1 - 0.45 * g) + np.array([0x52, 0xA8, 0xA6]) * 0.45 * g
    for sx, sy, r in ((0.24, 0.17, 0.022), (0.52, 0.12, 0.011), (0.12, 0.80, 0.014), (0.86, 0.86, 0.013), (0.62, 0.30, 0.009), (0.09, 0.42, 0.010)):
        dx, dy = np.abs(x - sx), np.abs(y - sy)
        star = np.clip(1.4 - (np.sqrt(dx) + np.sqrt(dy)) / math.sqrt(r) * 0.9, 0, 1)[..., None]
        c = c * (1 - star) + np.array([0xF6, 0xEC, 0xD8]) * star
    rad = 0.21
    qx, qy = np.abs(x - 0.5) - (0.5 - rad), np.abs(y - 0.5) - (0.5 - rad)
    d = np.sqrt(np.maximum(qx, 0) ** 2 + np.maximum(qy, 0) ** 2) + np.minimum(np.maximum(qx, qy), 0) - rad
    a = np.clip(0.5 - d * n, 0, 1)[..., None]
    return np.concatenate([c / 255.0, a], 2)


def over(top, under):
    a = top[..., 3:4]
    rgb = top[..., :3] * a + under[..., :3] * (1 - a)
    return np.concatenate([rgb, np.maximum(under[..., 3:4], 0) * 1.0], 2)


def png(a):
    b = (np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)
    h, w = b.shape[:2]
    raw = b"".join(b"\0" + b[i].tobytes() for i in range(h))
    chunk = lambda k, d: struct.pack(">I", len(d)) + k + d + struct.pack(">I", zlib.crc32(k + d))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")


def bmp(a):
    """32 bit bitmap with an empty mask, upside down, the way icons want it."""
    b = (np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)
    n = b.shape[0]
    bgra = b[::-1][..., [2, 1, 0, 3]]
    return struct.pack("<IiiHHIIiiII", 40, n, n * 2, 1, 32, 0, n * n * 4, 0, 0, 0, 0) + bgra.tobytes() + b"\0" * (((n + 31) // 32) * 4 * n)


def ico(path, images):
    blobs = [(n, png(a) if n >= 256 else bmp(a)) for n, a in images]
    at = 6 + 16 * len(blobs)
    head = struct.pack("<HHH", 0, 1, len(blobs))
    for n, b in blobs:
        head += struct.pack("<BBBBHHII", n % 256, n % 256, 0, 0, 1, 32, len(b), at)
        at += len(b)
    with open(path, "wb") as fh:
        fh.write(head + b"".join(b for _, b in blobs))


view()
raw = pixels(os.path.join(OUT, "saturn_raw.png"))
if raw[..., 3].max() > 0:
    full = over(raw, back())
sizes = [256, 128, 64, 48, 32, 24, 16]
made = []
for n in sizes:
    # average with the alpha multiplied in, or the corners turn dark
    p = full.copy()
    p[..., :3] *= p[..., 3:4]
    s = shrink(p, n)
    s[..., :3] = np.where(s[..., 3:4] > 1e-4, s[..., :3] / np.maximum(s[..., 3:4], 1e-4), 0)
    made.append((n, s))
open(os.path.join(OUT, "icon_1024.png"), "wb").write(png(full))
strip = np.zeros((256, sum(sizes) + 10 * len(sizes), 4), np.float32) + np.array([0.86, 0.86, 0.88, 1.0], np.float32)
x = 0
for n, s in made:
    a = s[..., 3:4]
    strip[:n, x:x + n, :3] = s[..., :3] * a + strip[:n, x:x + n, :3] * (1 - a)
    x += n + 10
open(os.path.join(OUT, "sizes.png"), "wb").write(png(strip))
os.makedirs(os.path.join(ROOT, "Build", "Windows"), exist_ok=True)
ico(os.path.join(ROOT, "Build", "Windows", "Application.ico"), made)
print("ICON done", os.path.getsize(os.path.join(ROOT, "Build", "Windows", "Application.ico")))
