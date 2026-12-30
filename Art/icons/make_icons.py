#!/usr/bin/env python3
"""Icons for Hook, Line & Saturn: writes one white 64 x 64 SVG per icon next to this script.

    python make_icons.py              all icons
    python make_icons.py ore ice      just these
    python make_icons.py --list       names, by group

Needs nothing but numpy. An icon is a function that returns a signed distance field (negative
inside), built from simple shapes in a 64 x 64 square with y pointing down:

    U(a, b)           both                 cut(a, b)        a without b
    I(a, b)           the overlap          over(b, a)       b on top of a, with a gap around it
    grow(a, 2)        2 px fatter          shell(a, 5)      only the outer 5 px

The field is softened a little, so that every corner is rounded like printed ink, then traced and
fitted with curves. The result is a single even-odd path, which any small SVG rasteriser can draw.

House style: strokes W wide, gaps G wide, cut lines C wide, mostly 50 to 57 px tall or wide (larger drawings
are shrunk and every drawing is centred), and now and then a tapered burin cut on the shaded side.
twin() mirrors at the middle of the square, so use it only in icons that are symmetrical as a whole.
"""
import argparse
import os
from contextlib import contextmanager
from math import cos, pi, radians, sin

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
W, G, C = 5.5, 3.2, 3.0          # stroke, gap, cut line
BARE = 6.0                       # stroke of signs that are nothing but a stroke
FULL = 57.0                      # no icon is wider or taller than this
LEAN = {"play": (2.5, 0)}        # a pointed shape looks centred when it sits a little off
SOFT = 0.75                      # how far the ink runs
N = 640                          # samples across the 64 px square
STEP = 64.0 / N

_a = (np.arange(N) + 0.5) * STEP
_Y, _X = np.meshgrid(_a, _a, indexing="ij")
_frames = [(_X, _Y, 1.0)]


# ------------------------------------------------------------------------------------------------
# frames
# ------------------------------------------------------------------------------------------------
@contextmanager
def at(x, y, turn=0.0, scale=1.0, flip=False):
    """Draw around the point (x, y), turned clockwise by some degrees."""
    fx, fy, fs = _frames[-1]
    dx, dy = fx - x, fy - y
    c, s = cos(radians(turn)), sin(radians(turn))
    lx, ly = (dx * c + dy * s) / scale, (dy * c - dx * s) / scale
    _frames.append((-lx if flip else lx, ly, fs * scale))
    try:
        yield
    finally:
        _frames.pop()


@contextmanager
def turned(turn, cx=32, cy=32, scale=1.0, dx=0.0, dy=0.0):
    """The usual 0..64 square, but turned around a point (and shifted by dx, dy)."""
    with at(cx + dx, cy + dy, turn, scale):
        x, y, s = _frames[-1]
        _frames[-1] = (x + cx, y + cy, s)
        yield


# ------------------------------------------------------------------------------------------------
# shapes
# ------------------------------------------------------------------------------------------------
def circle(cx, cy, r):
    x, y, s = _frames[-1]
    return (np.hypot(x - cx, y - cy) - r) * s


def ellipse(cx, cy, rx, ry):
    x, y, s = _frames[-1]
    px, py = (x - cx) / rx, (y - cy) / ry
    a = np.hypot(px, py)
    b = np.hypot(px / rx, py / ry)
    return np.where(a < 1e-3, -min(rx, ry), a * (a - 1) / np.maximum(b, 1e-6)) * s


def box(x0, y0, x1, y1, r=2.0):
    x, y, s = _frames[-1]
    hx, hy = (x1 - x0) / 2, (y1 - y0) / 2
    r = min(r, hx, hy)
    qx, qy = np.abs(x - (x0 + x1) / 2) - hx + r, np.abs(y - (y0 + y1) / 2) - hy + r
    return (np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r) * s


def poly(points, r=0.0):
    """Filled polygon; r rounds the corners that stick out."""
    p = np.asarray(points, float)
    if r:
        area = np.sum(p[:, 0] * np.roll(p[:, 1], -1) - np.roll(p[:, 0], -1) * p[:, 1])
        e = np.roll(p, -1, 0) - p
        nrm = np.stack([-e[:, 1], e[:, 0]], 1) / np.hypot(e[:, 0], e[:, 1])[:, None] * np.sign(area)
        prev = np.roll(nrm, 1, 0)
        p = p + (nrm + prev) * (r / (1 + (nrm * prev).sum(1)))[:, None]
    x, y, s = _frames[-1]
    best = np.full(x.shape, 1e9)
    inside = np.zeros(x.shape, bool)
    for (ax, ay), (bx, by) in zip(p, np.roll(p, -1, 0)):
        ex, ey = bx - ax, by - ay
        px, py = x - ax, y - ay
        t = np.clip((px * ex + py * ey) / max(ex * ex + ey * ey, 1e-9), 0, 1)
        best = np.minimum(best, (px - ex * t) ** 2 + (py - ey * t) ** 2)
        if ay != by:
            inside ^= ((ay > y) != (by > y)) & (px < ex * (y - ay) / ey)
    d = np.sqrt(best)
    return (np.where(inside, -d, d) - r) * s


def path(points, w, w2=None, closed=False):
    """Stroke through points with round ends; from width w to width w2 along the way."""
    p = np.asarray(points, float)
    if closed:
        p = np.vstack([p, p[:1]])
    ln = np.concatenate([[0], np.cumsum(np.hypot(*(p[1:] - p[:-1]).T))])
    ln /= max(ln[-1], 1e-9)
    w2 = w if w2 is None else w2
    x, y, s = _frames[-1]
    best = np.full(x.shape, 1e9)
    for i in range(len(p) - 1):
        (ax, ay), (bx, by) = p[i], p[i + 1]
        ex, ey = bx - ax, by - ay
        px, py = x - ax, y - ay
        t = np.clip((px * ex + py * ey) / max(ex * ex + ey * ey, 1e-9), 0, 1)
        d = np.hypot(px - ex * t, py - ey * t)
        if w != w2:
            d -= (w + (w2 - w) * (ln[i] + (ln[i + 1] - ln[i]) * t)) / 2
        best = np.minimum(best, d)
    return (best if w != w2 else best - w / 2) * s


def line(x0, y0, x1, y1, w=W, w2=None):
    return path([(x0, y0), (x1, y1)], w, w2)


def lines(w, *segments):
    return U(*[path(seg, w) for seg in segments])


def bez(*p, n=16):
    """Points along cubic curves: start, control, control, end, control, control, end ..."""
    out = [p[0]]
    for i in range(0, len(p) - 1, 3):
        a, b, c, d = (np.asarray(q, float) for q in p[i:i + 4])
        for t in np.linspace(0, 1, n + 1)[1:]:
            out.append(tuple(a * (1 - t) ** 3 + 3 * b * t * (1 - t) ** 2 + 3 * c * t * t * (1 - t) + d * t ** 3))
    return out


def smooth(points, closed=True, n=8):
    """Points along a soft curve through the given points."""
    p = [np.asarray(q, float) for q in points]
    m, out = len(p), []
    for i in range(m if closed else m - 1):
        if closed:
            a, b, c, d = p[i - 1], p[i], p[(i + 1) % m], p[(i + 2) % m]
        else:
            a, b, c, d = p[max(i - 1, 0)], p[i], p[i + 1], p[min(i + 2, m - 1)]
        for t in np.arange(n) / n:
            out.append(tuple(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3)))
    return out if closed else out + [tuple(p[-1])]


def ring(cx, cy, r, w=W):
    return shell_mid(circle(cx, cy, r), w)


def shell_mid(a, w):
    """Stroke centred on the outline of a."""
    return np.abs(a) - w / 2


def arc(cx, cy, r, a0, a1, w=W, w2=None):
    """Arc from angle a0 to a1 in degrees: 0 is right, 90 is down."""
    n = max(4, int(abs(a1 - a0) / 6))
    return path([(cx + r * cos(radians(a)), cy + r * sin(radians(a))) for a in np.linspace(a0, a1, n + 1)], w, w2)


def pointed(cx, cy, r, inner, n=5, turn=0.0, soft=1.5):
    p = []
    for i in range(2 * n):
        a = radians(turn - 90 + 180 * i / n)
        q = r if i % 2 == 0 else inner
        p.append((cx + q * cos(a), cy + q * sin(a)))
    return poly(p, soft)


def spark(cx, cy, r, waist=0.17, tall=1.0, turn=0.0):
    """The four-pointed star of the old charts."""
    p = []
    for i in range(4):
        a, b = radians(90 * i - 90), radians(90 * i)
        ra, rb = (r * tall, r) if i % 2 == 0 else (r, r * tall)
        p0, p1 = np.array([cos(a), sin(a)]) * ra, np.array([cos(b), sin(b)]) * rb
        c = (np.array([cos(a), sin(a)]) + np.array([cos(b), sin(b)])) * r * waist
        for t in np.linspace(0, 1, 9)[:-1]:
            p.append(tuple(p0 * (1 - t) ** 2 + 2 * c * t * (1 - t) + p1 * t * t))
    with at(cx, cy, turn):
        return poly(p) - 0.35


def gear(cx, cy, r, root, teeth, hole=0.0, turn=0.0, width=0.5, soft=1.2):
    p, d = [], 360.0 / teeth
    for i in range(teeth):
        a = turn - 90 + i * d
        for off, q in ((-width * 0.56, root), (-width * 0.40, r), (width * 0.40, r), (width * 0.56, root)):
            t = radians(a + off * d)
            p.append((cx + q * cos(t), cy + q * sin(t)))
    g = poly(p, soft)
    return cut(g, circle(cx, cy, hole)) if hole else g


def above(y0):
    x, y, s = _frames[-1]
    return (y - y0) * s


def below(y0):
    return -above(y0)


def left(x0):
    x, y, s = _frames[-1]
    return (x - x0) * s


def right(x0):
    return -left(x0)


def burin(*points, w=2.7, n=10):
    """An engraver's cut: thick where it starts, running out to a hair."""
    p = smooth(points, False, n) if len(points) > 2 else points
    return path(p, w, 0.7)


# ------------------------------------------------------------------------------------------------
# putting shapes together
# ------------------------------------------------------------------------------------------------
def U(*a):
    return np.minimum.reduce(a)


def I(*a):
    return np.maximum.reduce(a)


def cut(a, *b):
    return np.maximum(a, -U(*b))


def grow(a, d):
    return a - d


def shell(a, w=W):
    return cut(a, a + w)


def over(top, bottom, gap=G):
    return U(top, cut(bottom, grow(top, gap)))


def melt(a, b, k=6.0):
    """Union with a soft joint."""
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b + (a - b) * h - k * h * (1 - h)


def twin(a):
    """A shape and its mirror image."""
    return np.minimum(a, a[:, ::-1])


ICONS, GROUPS = {}, {}


def icon(group):
    def add(fn):
        ICONS[fn.__name__] = fn
        GROUPS.setdefault(group, []).append(fn.__name__)
        return fn
    return add


# ------------------------------------------------------------------------------------------------
# parts that several icons share
# ------------------------------------------------------------------------------------------------
def helmet(cx, cy, r):
    """An astronaut's helmet with a wide visor."""
    v = box(cx - 0.66 * r, cy - 0.40 * r, cx + 0.66 * r, cy + 0.42 * r, 0.40 * r)
    return cut(circle(cx, cy, r), v)


def shoulders(cx, top, w, bottom):
    return I(box(cx - w / 2, top, cx + w / 2, bottom + w, w * 0.42), above(bottom))


def person(cx, cy, r, bottom, w=None):
    w = w or 2.5 * r
    return U(helmet(cx, cy, r), shoulders(cx, cy + r + G, w, bottom))


def wrench(length=54):
    """Along y, jaw at the top, around the origin."""
    h = length / 2
    head = cut(circle(0, -h + 10, 10.5), box(-3.9, -h - 8, 3.9, -h + 11, 2.5))
    return U(head, cut(U(box(-3.9, -h + 16, 3.9, h - 6, 1), circle(0, h - 6.5, 6.5)), circle(0, h - 6.5, 2.5)))


def hammer(length=54):
    h = length / 2
    head = poly([(-14, -h + 2), (-10, -h), (9, -h), (15, -h + 3), (15, -h + 11), (9, -h + 13), (-10, -h + 13), (-14, -h + 11)], 1.5)
    return U(head, box(-3.9, -h + 10, 3.9, h, 3.5))


def hook(w=W, bend=11.0, shank=24.0, eye=True):
    """A fish hook hanging from the origin."""
    p = [(0, 10 if eye else 0), (0, shank)] + [(-bend + bend * cos(radians(a)), shank + bend * sin(radians(a))) for a in range(10, 181, 10)]
    end = (-2 * bend, shank - 6)
    h = U(path(p + [end], w), poly([(end[0] - w * 0.55, shank + 1), (end[0], shank - 13), (end[0] + w * 1.55, shank - 1), (end[0] + w * 0.4, shank - 2)], 0.6))
    return cut(U(h, circle(0, 6, 7.4)), circle(0, 6, 3)) if eye else h


def head(x, y, turn, ln=13.0, half=10.5):
    """Arrow head with its base at (x, y), pointing along `turn` degrees."""
    with at(x, y, turn):
        return poly([(0, -half), (ln, 0), (0, half)], 1.2)


def treble(x, y, drop, r, w=4.8):
    """Double fish hook hanging from (x, y)."""
    def side(k):
        p = [(x, y), (x, y + drop)] + [(x + k * (r - r * cos(radians(a))), y + drop + r * sin(radians(a))) for a in range(15, 181, 15)] + [(x + 2 * k * r, y + drop - 1.5)]
        tip = [(x + k * (2 * r - w * 0.55), y + drop - 0.5), (x + 2 * k * r + k * 0.5, y + drop - w * 2.0), (x + k * (2 * r + w * 0.75), y + drop - 0.5)]
        return U(path(p, w), poly(tip, 0.4))
    return U(side(1), side(-1))


def house(cx, base, w, h, wall):
    b = poly([(cx - w / 2, base), (cx - w / 2, base - wall), (cx, base - h), (cx + w / 2, base - wall), (cx + w / 2, base)], 2)
    return cut(b, box(cx - w * 0.14, base - wall * 0.66, cx + w * 0.14, base + 4, 1.5))


def plus_at(cx, cy, r, w=W):
    return U(line(cx - r, cy, cx + r, cy, w), line(cx, cy - r, cx, cy + r, w))


# ------------------------------------------------------------------------------------------------
# resources
# ------------------------------------------------------------------------------------------------
@icon("resources")
def ore():
    rock = poly([(4, 46), (8, 28), (24, 16), (43, 20), (57, 34), (59, 50), (48, 59), (14, 58)], 3)
    a, b = (24, 34), (43, 38)
    rock = cut(rock, lines(3, [(22, 13), a, b, (60, 33)], [a, (15, 60)], [b, (46, 62)]))
    return U(rock, spark(50, 11.5, 10.5))


@icon("resources")
def ice():
    a = []
    for k in range(6):
        with at(32, 32, 60 * k):
            a += [line(0, 0, 0, -25, 5), line(0, -13, -8.5, -20.5, 4.4), line(0, -13, 8.5, -20.5, 4.4)]
    return U(*a)


def ingot(x, y, w=27.5, h=19.0):
    b = poly([(x - w / 2, y), (x - w / 2 + 5.5, y - h), (x + w / 2 - 5.5, y - h), (x + w / 2, y)], 2.2)
    return cut(b, line(x - w, y - h + 6.6, x + w, y - h + 6.6, 2.6))


@icon("resources")
def alloy():
    return U(ingot(17, 57), ingot(47, 57), ingot(32, 34.8))


def shard(w, h, ridge=0.18):
    b = poly([(-w / 2, 0), (-w / 2, -h + w * 0.62), (0, -h), (w / 2, -h + w * 0.62), (w / 2, 0)], 1.4)
    x = w * ridge
    return cut(b, path([(x, 2), (x, -h + w * 0.82), (0, -h + 1)], 2.6)) if ridge else b


@icon("resources")
def crystal():
    with at(32, 58):
        mid, solid = shard(21, 54), shard(21, 54, 0)
    with at(19, 59, -27):
        a = shard(14, 36, 0)
    with at(45, 59, 25):
        b = shard(15, 41, 0)
    return I(U(mid, cut(U(a, b), grow(solid, G))), above(58))


@icon("resources")
def life():
    leaf = poly(bez((16, 48), (4, 22), (28, 6), (57, 7), (59, 36), (43, 60), (16, 48)))
    veins = U(line(12, 52, 44, 20, 3.4, 1.6), line(24, 40, 22, 27, 2.6, 1.2), line(24, 40, 37, 42, 2.6, 1.2),
              line(33, 31, 32, 20, 2.6, 1.2), line(33, 31, 44, 32, 2.6, 1.2))
    return U(cut(leaf, veins), path(bez((7, 58), (10, 54), (12, 52), (17, 47)), 5.2))


@icon("resources")
def stardust():
    return U(spark(27, 35, 24), spark(50, 14, 11), circle(51, 45, 3.6), circle(42, 57, 2.6), circle(10, 12, 3.2))


@icon("resources")
def pearl():
    lobes = [circle(32 + 20 * cos(radians(a)), 32 + 17 * sin(radians(a)), 7.6) for a in (188, 226, 270, 314, 352)]
    top = U(*lobes, ellipse(32, 32, 20, 18))
    ribs = lines(2.8, *[[(32, 36), (32 + 30 * cos(radians(a)), 32 + 27 * sin(radians(a)))] for a in (207, 248, 292, 333)])
    ball = circle(32, 37, 9.5)
    top = cut(I(top, above(39)), ribs, grow(ball, G))
    bowl = cut(I(ellipse(32, 37, 27, 21), below(42.5)), grow(ball, G))
    return U(top, bowl, cut(ball, arc(32, 37, 5.4, 190, 265, 2.6, 1.6)))


@icon("resources")
def mass():
    body = poly([(7, 58), (17, 26), (47, 26), (57, 58)], 4)
    body = cut(U(body, box(26, 21, 38, 30, 2)), burin((46.5, 53), (41.5, 34), w=3), burin((38.5, 53), (35.5, 40), w=3))
    return U(body, ring(32, 14.5, 8.4, 5.8))


# ------------------------------------------------------------------------------------------------
# catch classes
# ------------------------------------------------------------------------------------------------
@icon("catch classes")
def class_rock():
    rock = poly([(13, 14), (28, 4), (45, 7), (53, 18), (61, 27), (58, 41), (47, 50), (38, 52), (29, 60), (13, 55), (3, 42), (7, 28)], 3.5)
    return cut(rock, circle(25, 25, 7.4), circle(44, 34.5, 5.6), circle(24, 45, 4.4), circle(42.5, 17, 3.2))


@icon("catch classes")
def class_ice():
    hexa = poly([(32 + 28 * cos(radians(a)), 32 + 28 * sin(radians(a))) for a in range(30, 390, 60)], 4)
    a = []
    for k in range(6):
        with at(32, 32, 60 * k):
            a += [line(0, 0, 0, -17, 3.4), line(0, -9, -5, -13.5, 3), line(0, -9, 5, -13.5, 3)]
    return cut(hexa, *a)


@icon("catch classes")
def class_metal():
    with at(32, 32, -45):
        panels = cut(U(box(-29.5, -10, -13, 10, 1.5), box(13, -10, 29.5, 10, 1.5)), line(-34, 0, 34, 0, 3))
        body = box(-9, -10, 9, 10, 3)
        dish = I(circle(0, 15.5, 11.5), below(18.6))
        return U(panels, body, line(-14, 0, 14, 0, 4.6), cut(U(dish, line(0, 26, 0, 32, 3.6)), grow(body, 0)))


@icon("catch classes")
def class_crystal():
    gem = poly([(17, 8), (47, 8), (59, 25), (32, 58), (5, 25)], 2.5)
    return cut(gem, lines(2.9, [(2, 25), (62, 25)], [(21, 25), (32, 60), (43, 25)], [(21, 25), (32, 8), (43, 25)]))


@icon("catch classes")
def class_life():
    dome = I(ellipse(32, 29, 25, 23), above(33))
    dome = U(dome, *[circle(x, 32, 6.2) for x in (13.5, 25.8, 38.2, 50.5)])
    dome = cut(dome, circle(24, 24, 3.0), circle(40, 24, 3.0))
    legs = [path(smooth([(x, 42), (x - 3 * d, 47), (x + 2 * d, 52), (x - d, 57)], False), 4.6, 3.2) for x, d in ((14, 1), (26, 1), (38, -1), (50, -1))]
    return U(dome, *legs)


@icon("catch classes")
def class_weird():
    body = U(ellipse(30, 39, 18.5, 15.5), box(20, 50, 40, 58, 2))
    lid = I(ellipse(30, 26.5, 13, 10), above(24.5))
    spout = path(bez((43, 45), (54, 43), (49, 27), (59, 22)), 9.5, 5)
    handle = cut(ring(12, 37, 8.2, 5), body)
    pot = cut(U(body, spout, handle), I(below(20), above(27.6), box(14, 20, 46, 27.6, 0)))
    return U(pot, lid, circle(30, 14.5, 4))


# ------------------------------------------------------------------------------------------------
# tabs
# ------------------------------------------------------------------------------------------------
@icon("tabs")
def tab_workshop():
    with at(32, 32, 45):
        h = hammer(58)
    with at(32, 32, -45):
        w = wrench(58)
    return over(h, w, 2.8)


@icon("tabs")
def tab_chart():
    a, b, c, d, e = (9, 45), (21, 24), (37, 34), (51, 14), (46, 55)
    return U(circle(*a, 5.8), circle(*b, 6.4), circle(*c, 6.4), circle(*e, 5.8), spark(*d, 13.5), lines(5.4, [a, b, c, d], [c, e]))


@icon("tabs")
def tab_build():
    mast = U(line(20, 13, 20, 53, 6.4), box(6, 51, 34, 59, 2))
    jib = U(line(6, 18, 57, 18, 5.4), path([(20, 6), (53, 17)], 4.4), poly([(7, 18), (20, 4), (22, 18)], 1), box(4, 16, 12.5, 29, 1.5))
    load = cut(box(35, 34, 58, 54, 2.5), line(35, 44, 58, 44, 2.8))
    return U(mast, jib, line(46.5, 18, 46.5, 34, 4.4), load)


@icon("tabs")
def tab_moons():
    a, b = (32 + 22.5 * cos(radians(-38)), 32 + 22.5 * sin(radians(-38))), (32 + 22.5 * cos(radians(148)), 32 + 22.5 * sin(radians(148)))
    moons = U(circle(*a, 7.8), circle(*b, 5.8))
    return U(circle(32, 32, 11), moons, cut(ring(32, 32, 22.5, 4.2), grow(moons, 3)))


@icon("tabs")
def tab_lures():
    with at(24, 22, 33):
        body = poly(smooth([(-22, 0), (-16, -9), (-4, -12), (9, -8.5), (22, 0), (9, 8.5), (-4, 12), (-16, 9)]))
        body = cut(body, circle(-11.5, -1.5, 3.5), burin((-1, -9), (3.5, 0), (-1, 9), w=3.4))
        nose = ring(-24.5, 0, 3.6, 3.2)
    return U(body, nose, cut(treble(46, 32, 17, 6.3, 5), grow(body, 0)))


@icon("tabs")
def tab_almanac():
    cover = box(9, 6, 55, 58, 5)
    pages = line(17, 49.5, 60, 49.5, 2.8)
    return cut(cover, line(17.5, 0, 17.5, 47, 2.8), pages, spark(36, 27, 14.5))


@icon("tabs")
def tab_nebula():
    def arm(turn, end):
        p = []
        for t in np.linspace(0, end, 26):
            a, r = 2 * pi * 1.02 * t + radians(turn), 7 + 20 * t
            p.append((r * cos(a) * 1.02, r * sin(a) * 0.80))
        return path(p, 7.4, 7.4 - 4.8 * end)
    with at(31, 34, -28):
        galaxy = U(arm(0, 0.93), arm(180, 1), ellipse(0, 0, 8.5, 7))
    return over(spark(52, 12, 10), galaxy, 2.6)


@icon("tabs")
def tab_crew():
    front = person(32, 21, 14, 58, 36)
    solid = U(circle(32, 21, 14), shoulders(32, 38, 36, 58))
    back = twin(U(circle(10.5, 27, 8.5), shoulders(11, 38.5, 19, 56)))
    return over(front, cut(back, grow(solid, G)), 0)


@icon("tabs")
def tab_contracts():
    sheet = U(box(14, 8, 48, 50, 1), box(8, 5, 54, 15, 4.8), box(8, 48, 48, 58.5, 5))
    sheet = cut(sheet, line(21, 23, 41, 23, 3.2), line(21, 32, 28, 32, 3.2), line(21, 41, 25.5, 41, 3.2))
    seal = U(gear(46, 41, 12, 10, 10, soft=0.8), poly([(39, 50), (38, 62), (46, 58), (54, 62), (53, 50)], 0.8))
    return U(cut(seal, circle(46, 41, 4.2)), cut(sheet, grow(seal, 2.8)))


@icon("tabs")
def tab_hats():
    with turned(-11):
        crown_ = poly([(14, 8), (50, 8), (46, 47), (18, 47)], 3)
        brim = path(bez((7, 46), (16, 53), (48, 53), (57, 46)), 7.5)
        band = path(bez((12, 36), (24, 39), (40, 39), (52, 36)), 3.2)
        return cut(U(crown_, brim), band, burin((43, 31), (44.5, 14)), burin((37, 32), (38, 20)))


# ------------------------------------------------------------------------------------------------
# interface
# ------------------------------------------------------------------------------------------------
@icon("interface")
def close():
    return lines(BARE, [(12, 12), (52, 52)], [(52, 12), (12, 52)])


@icon("interface")
def check():
    return path([(8, 34), (24, 50), (56, 15)], BARE)


@icon("interface")
def lock():
    body = cut(box(11, 28, 53, 58, 6), circle(32, 41, 4.4), line(32, 41, 32, 49, 3.8))
    shackle = path([(20, 30), (20, 19)] + [(32 + 12 * cos(radians(a)), 19 + 12 * sin(radians(a))) for a in range(190, 351, 10)] + [(44, 19), (44, 30)], 6)
    return U(body, shackle)


@icon("interface")
def warning():
    return cut(poly([(32, 3), (63, 57), (1, 57)], 6), line(32, 23, 32, 36, 5.8, 4.8), circle(32, 46, 3.5))


def arrow(turn):
    with at(32, 32, turn):
        return U(line(-24, 0, 22, 0, BARE), path([(5, -19), (24, 0), (5, 19)], BARE))


@icon("interface")
def arrow_right():
    return arrow(0)


@icon("interface")
def arrow_left():
    return arrow(180)


@icon("interface")
def arrow_up():
    return arrow(-90)


@icon("interface")
def arrow_down():
    return arrow(90)


@icon("interface")
def plus():
    return plus_at(32, 32, 23, BARE)


@icon("interface")
def minus():
    return line(9, 32, 55, 32, BARE)


@icon("interface")
def settings():
    return gear(32, 32, 27.5, 20.5, 8, 8.6)


@icon("interface")
def sound():
    horn = poly([(5, 24), (15, 24), (31, 10), (31, 54), (15, 40), (5, 40)], 2.5)
    return U(horn, arc(32, 32, 11, -48, 48, 5.2), arc(32, 32, 22.5, -48, 48, 5.2))


@icon("interface")
def copy():
    front = box(23, 19, 55, 58, 5)
    back = shell(box(9, 6, 41, 45, 5), 5.2)
    return over(cut(front, line(31, 32, 47, 32, C), line(31, 41, 47, 41, C)), cut(back, grow(front, G)), 0)


@icon("interface")
def invite():
    return U(person(25, 21, 14, 58, 37), plus_at(52, 18, 7.6, 5.2))


@icon("interface")
def exit():
    door = path([(32, 8), (11, 8), (11, 56), (32, 56)], W)
    return U(door, line(25, 32, 53, 32, W), path([(43, 20), (55, 32), (43, 44)], W))


@icon("interface")
def save():
    disk = poly([(7, 7), (46, 7), (57, 18), (57, 57), (7, 57)], 4)
    shutter = cut(box(18, 2, 42, 22, 2), box(31, 9, 36.5, 17.5, 1))
    label = cut(box(16, 33, 48, 62, 2.5), line(23, 42, 41, 42, C), line(23, 50, 41, 50, C))
    return cut(disk, shutter, label)


@icon("interface")
def star():
    return pointed(32, 34, 29, 13.2, 5, 0, 2.2)


@icon("interface")
def star_empty():
    return shell(pointed(32, 34, 29, 13.2, 5, 0, 2.2), 5)


@icon("interface")
def info():
    return cut(circle(32, 32, 26.5), circle(32, 19.5, 3.7), line(32, 30, 32, 45, 6))


@icon("interface")
def help():
    q = path([(23, 25)] + [(32 + 9 * cos(radians(a)), 24 + 9 * sin(radians(a))) for a in range(190, 401, 15)] + [(32.5, 34), (32, 37.5)], 5.4)
    return cut(circle(32, 32, 26.5), q, circle(32, 47, 3.5))


@icon("interface")
def clock():
    return U(ring(32, 32, 24, W), path([(32, 17.5), (32, 32), (42, 38)], 5.2))


@icon("interface")
def refresh():
    def half(turn):
        with at(32, 32, turn):
            a = radians(322)
            return U(arc(0, 0, 20.5, 197, 322, 6), head(20.5 * cos(a), 20.5 * sin(a), 322 + 82, 14, 11))
    return U(half(0), half(180))


@icon("interface")
def home():
    roof = path([(6, 33), (32, 10), (58, 33)], 6.4)
    body = I(poly([(13, 57), (13, 20), (51, 20), (51, 57)], 3), poly([(0, 66), (0, 39.5), (32, 11.5), (64, 39.5), (64, 66)]))
    body = cut(body, box(26, 41, 38, 62, 2))
    chimney = box(44, 9, 51, 24, 1)
    return U(roof, cut(body, grow(roof, 2.4)), chimney)


@icon("interface")
def crown():
    top = poly([(6, 19), (19, 31), (32, 11), (45, 31), (58, 19), (52, 46), (12, 46)], 1.8)
    return U(top, circle(6.8, 16.5, 4.2), circle(32, 8.5, 4.4), circle(57.2, 16.5, 4.2), box(12, 50, 52, 58, 2))


@icon("interface")
def signal():
    return U(*[box(6 + 14 * i, 57 - h, 15.5 + 14 * i, 57, 2.5) for i, h in enumerate((12, 24, 37, 50))])


@icon("interface")
def globe():
    return U(ring(32, 32, 24, 5.2), shell_mid(ellipse(32, 32, 10.5, 24), 4.4), line(9, 32, 55, 32, 4.4))


@icon("interface")
def lan():
    boxes = U(box(21, 6, 43, 23, 3), box(5, 41, 27, 58, 3), box(37, 41, 59, 58, 3))
    return U(boxes, lines(5, [(32, 20), (32, 32)], [(16, 44), (16, 32), (48, 32), (48, 44)]))


@icon("interface")
def play():
    return poly([(12, 1), (65, 32), (12, 63)], 5)


@icon("interface")
def trash():
    can = cut(poly([(12, 23), (52, 23), (48, 58), (16, 58)], 4), line(25.5, 32, 26.5, 49, 3.4), line(38.5, 32, 37.5, 49, 3.4))
    return U(can, line(9, 15.5, 55, 15.5, W), path([(24, 14), (25, 7.5), (39, 7.5), (40, 14)], 4.6))


@icon("interface")
def edit():
    with at(33, 31, 45):
        shaft = cut(box(-7.5, -27, 7.5, 15, 1), line(-10, -18.5, 10, -18.5, 2.8), line(-0.5, -10, -0.5, 12, 2.6, 1.4))
        nib = poly([(-7.5, 18), (7.5, 18), (0, 32)], 1.2)
        top = I(box(-7.5, -33, 7.5, -10, 4), above(-18))
        return U(shaft, top, nib)


def mouse(which):
    body = box(12, 5, 52, 59, 20)
    frame = U(shell(body, 5), I(body, line(12, 30, 52, 30, 4.4)))
    if which == "middle":
        return U(shell(body, 5), box(26, 13, 38, 33, 6))
    split = I(body, line(32, 5, 32, 30, 4.4))
    side = left(32) if which == "left" else right(32)
    return U(frame, split, I(body, side, above(30)))


@icon("interface")
def mouse_left():
    return mouse("left")


@icon("interface")
def mouse_right():
    return mouse("right")


@icon("interface")
def mouse_middle():
    return mouse("middle")


@icon("interface")
def chat():
    bubble = U(box(5, 8, 59, 47, 13), poly([(13, 38), (12, 60), (34, 44)], 1.5))
    return cut(bubble, *[circle(x, 27.5, 3.9) for x in (19.5, 32, 44.5)])


@icon("interface")
def eye():
    lens = I(circle(32, 32 + 12.9, 30.5), circle(32, 32 - 12.9, 30.5))
    return cut(lens, ring(32, 32, 10.2, 4), circle(35, 29, 2.6))


# ------------------------------------------------------------------------------------------------
# trades
# ------------------------------------------------------------------------------------------------
def fish():
    """Swimming to the left, around the origin, about 50 long."""
    body = poly(smooth([(-25, 1), (-17, -9.5), (-4, -14), (8, -9.5), (16, -2.5), (16, 3.5), (8, 10.5), (-4, 14.5), (-17, 10.5)]))
    tail = poly([(11, 0.5), (26, -14), (21.5, 0.5), (26, 15)], 1.3)
    return cut(melt(body, tail, 3), circle(-14.5, -2.5, 3.4), burin((-3, -9.5), (1, 0.5), (-3, 10), w=3.3))


@icon("trades")
def trade_angler():
    with at(35, 41, 14, 1.12):
        f = fish()
    return U(f, line(8, 4, 8, 34, 5.2))


@icon("trades")
def trade_engineer():
    with at(27, 35, 45):
        w = wrench(62)
    g = gear(47, 47, 13.5, 9.8, 8, 4.4, soft=0.8)
    return over(w, cut(g, circle(47, 47, 4.4)), 2.8)


@icon("trades")
def trade_magpie():
    with at(30, 32, 38):
        body = ellipse(0, 0, 17, 10.5)
    b = melt(body, circle(18, 19, 9.6), 8)
    b = melt(b, line(38, 40, 57, 57, 9, 6.4), 5)
    beak = poly([(11, 13.5), (0.5, 20), (11, 23)], 0.8)
    wing = poly(bez((25, 27), (34, 24), (44, 33), (47, 43), (38, 43), (27, 40), (25, 27)))
    b = cut(U(b, beak), circle(16.5, 17, 2.7), shell_mid(wing, 2.6))
    legs = lines(3.6, [(26, 42), (24, 55)], [(34, 45), (32, 55)])
    return U(b, legs, line(12, 57, 42, 57, 4.6))


@icon("trades")
def trade_stargazer():
    with at(27, 25, -28):
        tube = U(box(-22, -6, -11, 6, 1.5), box(-8, -7.5, 11, 7.5, 1.5), box(14, -9.5, 24, 9.5, 1.5))
    legs = lines(4.8, [(27, 32), (12, 58)], [(27, 32), (42, 58)], [(27, 32), (27, 58)])
    return U(tube, cut(legs, grow(tube, 1.5)), spark(54, 40, 8.5))


# ------------------------------------------------------------------------------------------------
# workshop
# ------------------------------------------------------------------------------------------------
@icon("workshop")
def up_rod():
    rod = line(6.5, 55, 55, 6, 8.4, 3.8)
    reel = cut(circle(28.5, 49.5, 8.4), circle(28.5, 49.5, 3))
    with at(55, 24):
        h = hook(4.8, 6.4, 14, False)
    return U(rod, cut(reel, grow(rod, 2.2)), line(55, 6, 55, 28, 3.4), h)


@icon("workshop")
def up_line():
    flanges = U(box(10, 6, 48, 15, 3), box(10, 49, 48, 58, 3))
    thread = cut(box(15, 18.2, 43, 45.8, 4), line(12, 26.5, 46, 23, 2.7), line(12, 34.5, 46, 31, 2.7), line(12, 42.5, 46, 39, 2.7))
    end = path(bez((41, 42), (54, 42), (57, 34), (55, 24)), 3.6)
    return U(flanges, thread, end)


@icon("workshop")
def up_hook():
    with at(44, 2.5):
        return hook(7.4, 14.5, 36)


@icon("workshop")
def up_magnet():
    outer = U(I(circle(32, 34, 24.5), below(34)), box(7.5, 12, 56.5, 34, 0))
    inner = U(circle(32, 34, 10.5), box(21.5, 0, 42.5, 34, 0))
    m = cut(outer, inner, line(0, 23.5, 64, 23.5, C))
    return U(m, spark(32, 10, 8.5))


@icon("workshop")
def up_boots():
    boot = poly([(13, 6), (37, 6), (36, 27), (43, 33), (54, 36), (58, 44), (58, 47), (13, 47)], 3)
    boot = cut(boot, line(8, 15.5, 42, 15.5, C), line(28, 28, 37, 24.5, 2.6), line(30, 35.5, 40, 30.5, 2.6))
    sole = U(box(11, 50, 59, 58, 2.5))
    return U(boot, cut(sole, box(29, 54.5, 38, 62, 1)))


@icon("workshop")
def up_sack():
    bag = poly(smooth([(32, 20), (42, 22), (53, 34), (58, 48), (52, 57), (32, 59), (12, 57), (6, 48), (11, 34), (22, 22)]))
    top = poly([(21, 5), (28, 9), (32, 5.5), (36, 9), (43, 5), (39, 16), (25, 16)], 1.5)
    bag = cut(bag, burin((49, 49), (49, 40), (43, 31)), burin((42, 51), (42, 42), (38, 34)), line(18, 18.6, 46, 18.6, 2.6))
    return U(bag, top)


@icon("workshop")
def up_ballast():
    fluke = poly([(3.5, 41), (9.5, 29.5), (18, 39)], 1)
    arms = path([(32 + 24 * cos(radians(a)), 33 + 23 * sin(radians(a))) for a in range(8, 173, 8)], 6)
    return U(ring(32, 11, 5.6, 4.6), line(32, 17, 32, 54, 6), line(19, 24, 45, 24, 5.4), arms, twin(fluke))


# ------------------------------------------------------------------------------------------------
# machines
# ------------------------------------------------------------------------------------------------
@icon("machines")
def m_lighthouse():
    tower = poly([(18, 58), (24, 27), (40, 27), (46, 58)], 1.5)
    tower = cut(tower, line(14, 42.5, 50, 33.5, 3.4), line(12, 54, 52, 44, 3.4))
    room = U(box(20, 20.5, 44, 25, 1.5), box(25.5, 11, 38.5, 21, 0.5), poly([(23, 11), (32, 3), (41, 11)], 1.2))
    beam = poly([(21, 14.8), (3, 8), (3, 23.5), (21, 17.4)], 1)
    return U(tower, cut(room, box(29.5, 13.5, 34.5, 18.2, 1)), twin(beam))


@icon("machines")
def m_drill():
    top = U(box(20, 4, 44, 13, 3.5), box(12, 16, 52, 23.5, 2.5))
    bit = poly([(14, 26.7), (50, 26.7), (36, 56), (32, 61), (28, 56)], 1.4)
    bit = cut(bit, path(smooth([(12, 41), (30, 39), (54, 30)], False), 3), path(smooth([(18, 52), (32, 49.5), (48, 42)], False), 3))
    return U(top, bit, twin(line(4.5, 51, 17, 51, 5)))


@icon("machines")
def m_crusher():
    rim = box(5, 27, 53, 34.4, 3.2)
    bowl = I(ellipse(29, 34, 20.5, 20), below(37.4))
    foot = box(16, 52.5, 42, 59.5, 2.8)
    bowl = cut(U(bowl, foot), burin((44, 41), (40, 47), (33, 50.5), w=2.8))
    pestle = U(line(33, 24, 53, 5.5, 7, 9.5))
    pestle = I(pestle, above(24))
    rock = poly([(10, 14), (16, 7), (25, 9), (27, 17), (19, 23), (11, 21)], 1.8)
    return U(rim, bowl, pestle, rock)


@icon("machines")
def m_scrapper():
    u = cut(U(I(circle(32, 27, 24), above(27)), box(8, 26, 56, 40, 0.5)), circle(32, 27, 10), box(22, 27, 42, 44, 0), line(0, 30, 64, 30, C))
    nut = cut(poly([(17 + 8.4 * cos(radians(a)), 52 + 8.4 * sin(radians(a))) for a in range(0, 360, 60)], 1), circle(17, 52, 3.2))
    bolt = U(box(40.5, 44, 54.5, 50.4, 1.5), box(44.6, 49, 50.4, 61, 1.5))
    return U(u, nut, bolt, circle(32, 47, 3.6))


@icon("machines")
def m_condenser():
    drop = poly(bez((32, 3), (36, 13), (44, 18), (44, 27), (44, 34), (38.5, 39), (32, 39), (25.5, 39), (20, 34), (20, 27), (20, 18), (28, 13), (32, 3)))
    drop = cut(drop, arc(32, 27, 6.6, 95, 178, 2.8, 1.8))
    dish = path(bez((6, 33), (10, 50), (54, 50), (58, 33)), W)
    return U(drop, dish, line(32, 47, 32, 57, 5.4), line(20, 58, 44, 58, 4.8))


@icon("machines")
def m_kiln():
    dome = U(I(ellipse(32, 56, 27.5, 35), above(58)), box(25, 9, 39, 27, 1), box(21.5, 5, 42.5, 12, 2.5))
    door = U(circle(32, 45, 12), box(20, 45, 44, 62, 0))
    flame = poly(smooth([(33, 36.5), (37.5, 43), (40, 50), (37.5, 56.5), (32, 58.5), (26.5, 56.5), (24, 50), (26.5, 45), (29.5, 46)]))
    return U(cut(dome, door, line(14, 17.5, 50, 17.5, 2.8)), flame)


@icon("machines")
def m_greenhouse():
    wall = poly([(5, 59), (5, 27), (32, 4), (59, 27), (59, 59)], 3)
    stem = line(32, 38, 32, 55, 5)
    leaf = poly(bez((32, 45), (18, 46), (14, 38), (14, 28), (24, 28), (32, 33), (32, 45)))
    return U(shell(wall, 5), stem, twin(cut(leaf, right(30.6))))


@icon("machines")
def m_press():
    top, base = box(8, 4, 56, 13, 3), box(4, 51, 60, 60, 3)
    posts = twin(box(12, 12, 16.8, 52, 0))
    ram = U(box(27, 12, 37, 25, 0), box(20.5, 22.5, 43.5, 31, 2.2))
    lump = cut(ellipse(32, 41.6, 11.5, 7.2), arc(32, 42, 6.6, 195, 250, 2.4, 1.4))
    return U(top, base, posts, ram, lump)


@icon("machines")
def m_autocaster():
    with at(22, 38, 45):
        barrel = cut(box(-8, -27, 8, 2, 3), line(-12, -18.5, 12, -18.5, 3))
        spear = U(line(0, -28, 0, -36, 5.4), poly([(-10, -32.5), (0, -50), (10, -32.5), (0, -36.5)], 0.9))
    hub = circle(22, 38, 12)
    base = poly([(3, 60), (9, 49), (35, 49), (41, 60)], 2)
    return U(cut(U(barrel, hub), circle(22, 38, 4.8)), spear, cut(base, grow(hub, 2.8)))


# ------------------------------------------------------------------------------------------------
# constellations: an emblem and one bright star
# ------------------------------------------------------------------------------------------------
@icon("constellations")
def con_angler():
    rod = path(bez((8, 58), (9, 34), (20, 8), (47, 8)), 7.6, 4)
    return U(rod, circle(17.5, 43, 6.4), line(47, 8, 47, 32, 3.4), spark(47, 43, 15))


@icon("constellations")
def con_forge():
    anvil = poly([(20, 25), (58, 25), (58, 34), (45, 37), (42, 45), (51, 50), (51, 58), (15, 58), (15, 50), (24, 45), (22, 38), (12, 35), (3, 25.5)], 1.2)
    return U(anvil, spark(37, 11, 10.5), circle(20, 14, 2.8), circle(54, 14, 2.8))


@icon("constellations")
def con_shepherd():
    wool = U(*[circle(x, y, 7) for x, y in ((25, 23.5), (36.5, 20.5), (48, 24), (54, 34.5), (48.5, 45), (37, 47.5), (25.5, 45))], ellipse(38, 34, 15.5, 11.5))
    with at(12.5, 35, 14):
        face = U(ellipse(0, 0, 7.6, 11), poly([(1, -9), (12.5, -11), (6, -3)], 1))
    legs = lines(6, [(30, 48), (30, 58.5)], [(46, 48), (46, 58.5)])
    return U(face, cut(U(wool, legs), grow(face, 3.2)), spark(54, 9.5, 9))


@icon("constellations")
def con_magpie():
    with at(35, 40, -14):
        body = ellipse(0, 0, 15, 8.2)
    body = melt(body, circle(49, 34, 7.6), 5)
    body = melt(body, line(24, 44, 4, 55, 9.5, 6.6), 4)
    beak = poly([(53, 28.5), (63.5, 33.5), (54, 38.5)], 0.8)
    near = poly([(45, 34), (40, 20), (29, 8), (10, 3), (12, 13), (18, 14.5), (14, 20), (21, 23.5), (18.5, 29.5), (27, 33), (28, 42)], 1.2)
    far = poly(bez((47, 27), (43, 20), (47, 9), (57, 4), (60, 14), (57, 24), (47, 27)))
    bird = U(near, body, beak)
    return U(cut(bird, circle(51, 32, 2.2)), cut(far, grow(bird, 2.8)), spark(47, 54, 9))


@icon("constellations")
def con_gardener():
    can = poly([(17, 30), (43, 30), (46, 58), (14, 58)], 3)
    can = cut(can, line(10, 38.5, 50, 38.5, 2.8))
    spout = U(line(42, 50, 55, 32, 6), line(49.5, 28, 60, 35.5, 5))
    handle = U(cut(ring(12.5, 42, 8, 4.6), can), arc(30, 30, 10.5, 180, 360, 4.8))
    return U(can, spout, handle, spark(54, 13, 10.5))


@icon("constellations")
def con_siren():
    horn = path(bez((30, 54), (10, 51), (5, 38), (13, 27), (19, 19), (17, 12), (8, 9)), 6.6, 5.2)
    strings = lines(3.2, [(26.5, 23), (26.5, 47)], [(37.5, 23), (37.5, 47)])
    return U(twin(horn), box(25, 48, 39, 59, 2.5), line(17, 22.5, 47, 22.5, 5), strings, spark(32, 9.5, 10))


# ------------------------------------------------------------------------------------------------
# effects
# ------------------------------------------------------------------------------------------------
@icon("effects")
def fx_pull():
    plates = U(box(11, 12, 23, 52, 3.6), box(5.5, 19, 20, 45, 2.6))
    return U(line(3, 32, 61, 32, 6.4), twin(plates))


@icon("effects")
def fx_range():
    a = U(circle(12, 20, 8), line(25, 20, 53, 20, W), path([(44, 8), (56, 20), (44, 32)], W))
    ruler = cut(box(4, 41, 60, 58, 3), *[line(x, 38, x, 41 + h, 2.8) for x, h in ((14, 6), (23, 9.5), (32, 6), (41, 9.5), (50, 6))])
    return U(a, ruler)


@icon("effects")
def fx_speed():
    dial = arc(32, 40, 24.5, 160, 380, W)
    ticks = lines(4, [(14.5, 27.5), (17, 29.5)], [(32, 20), (32, 23)], [(49.5, 27.5), (47, 29.5)])
    needle = line(32, 41, 45, 26, 7, 2.4)
    return U(dial, needle, circle(32, 41, 6), line(20, 55, 44, 55, 4.6))


@icon("effects")
def fx_luck():
    leaves = []
    for k in range(4):
        with at(31, 28, 45 + 90 * k):
            leaves.append(U(circle(-5.8, -17, 6.9), circle(5.8, -17, 6.9), poly([(-12, -14), (12, -14), (0, -1.5)], 0.6)))
    leaf = cut(U(*leaves), line(31, 2, 31, 54, 2.2), line(4, 28, 58, 28, 2.2))
    return over(path(bez((31, 30), (33, 44), (38, 54), (48, 59)), 4.6), leaf, 1.4)


@icon("effects")
def fx_value():
    front = circle(25, 38, 20.5)
    back = cut(circle(42.5, 22, 17.5), grow(front, G))
    return U(cut(front, spark(25, 38, 14)), back)


@icon("effects")
def fx_moon():
    m = cut(circle(29, 33, 25.5), circle(41, 23, 20))
    return U(cut(m, circle(16, 34, 3.6), circle(27, 48, 4.4)), spark(47, 19, 11))


@icon("effects")
def fx_team():
    p = U(helmet(17, 29, 11.5), shoulders(17, 43.5, 28, 59))
    return U(twin(p), spark(32, 11, 9.5))


@icon("effects")
def fx_streak():
    outer = poly(smooth([(33, 4), (41, 16), (52, 28), (55, 42), (47, 55), (32, 60), (17, 55), (9, 42), (13, 29), (19, 23), (24, 27), (27, 17)]))
    inner = poly(smooth([(33, 30), (41, 41), (41, 50), (33, 55), (25, 50), (24, 42)]))
    return cut(outer, inner)


@icon("effects")
def fx_shower():
    def meteor(x, y, r, ln):
        return U(circle(x, y, r), line(x, y, x + ln, y - ln, 2 * r - 1, 1.6))
    a = cut(meteor(16, 47, 9, 34), circle(14, 48, 3.2))
    return U(a, meteor(41, 51, 5.4, 18), meteor(11, 19, 4.6, 13))


@icon("effects")
def fx_whopper():
    body = melt(ellipse(38, 38.5, 21.5, 19.5), poly([(52, 38), (64, 25), (61, 38), (64, 52)], 1.2), 4)
    apex, up, low = np.array((39.0, 43.0)), np.array((-0.80, -0.60)), np.array((-0.80, 0.60))
    gape = poly([tuple(apex), tuple(apex + up * 60), tuple(apex + low * 60)])

    def tooth(edge, into, s, ln=7.6, high=8.4):
        a, b = apex + edge * s, apex + edge * (s + ln)
        return poly([tuple(a - into), tuple(b - into), tuple((a + b) / 2 + into * high)], 0.3)
    n_up, n_low = np.array((-0.60, 0.80)), np.array((-0.60, -0.80))
    teeth = U(tooth(up, n_up, 8), tooth(up, n_up, 17.5), tooth(low, n_low, 11.5), tooth(low, n_low, 21))
    skin = cut(body, gape, circle(41, 28, 4.4))
    lure = U(path(bez((37, 21), (35, 7), (22, 3), (13, 9)), 4.6), circle(10.5, 12.5, 5.8))
    return U(skin, I(teeth, grow(body, 1)), lure)


@icon("effects")
def fx_golden():
    cup = poly(bez((14, 6), (14, 6), (50, 6), (50, 6), (50, 26), (45, 38), (35, 40), (33, 40), (31, 40), (29, 40), (19, 38), (14, 26), (14, 6)))
    ears = twin(cut(ring(12, 17, 7.6, 4.8), cup))
    foot = U(box(28.5, 38, 35.5, 50, 0), box(17, 49, 47, 58, 2.5))
    return U(cut(cup, pointed(32, 21.5, 11, 5, 5, 0, 0.6)), ears, foot)


@icon("effects")
def fx_supernova():
    p = []
    for i, r in enumerate((31, 23, 29, 25, 30, 24, 31, 23, 29)):
        a, b = radians(-90 + 40 * i), radians(-70 + 40 * i)
        p += [(32 + r * cos(a), 33 + r * sin(a)), (32 + 16 * cos(b), 33 + 16 * sin(b))]
    return cut(poly(p, 0.5), spark(32, 33, 11.5, 0.2))


@icon("effects")
def fx_drone():
    body = cut(box(18, 26, 46, 45, 8), circle(32, 35.5, 5))
    arm = U(line(21, 31, 13, 20, 6), line(5, 15.5, 22, 15.5, 6.2), line(13, 15.5, 13, 20, 6))
    return U(body, twin(arm), twin(path([(23, 43), (17, 55), (10, 55)], 5.8)))


@icon("effects")
def fx_jet():
    tank = U(box(9, 3, 27, 35, 9), poly([(12.5, 38), (23.5, 38), (27.5, 45), (8.5, 45)], 1.2))
    flame = poly(bez((10.5, 48), (9.5, 54), (15, 57), (18, 63.5), (21, 57), (26.5, 54), (25.5, 48)), 0)
    return U(twin(tank), box(25, 12, 39, 18, 0), box(25, 23, 39, 29, 0), twin(flame))


@icon("effects")
def fx_boomerang():
    wing = path([(11, 53), (17, 33), (27, 18), (45, 13), (55, 13)], 11.5, 8.5)
    stripes = lines(3.0, [(9, 40), (23, 45)], [(41, 6), (44, 21)])
    swish = U(arc(32, 34, 25, 20, 75, 4.4), arc(32, 34, 16.5, 25, 70, 4.0))
    return U(cut(wing, stripes), swish)


@icon("effects")
def fx_zip():
    cable = line(3, 9, 61, 25, 5.4)
    arm = line(41.5, 20, 34, 38, 6.2)
    body = U(path([(34, 39), (28, 48), (15, 51)], 10.5, 7), path([(29, 47), (24, 56), (15, 60)], 6.4))
    head_ = circle(23, 31, 8.8)
    dashes = lines(4.8, [(4.5, 27), (9, 28.4)], [(3.5, 40), (8.5, 40.6)])
    return U(cable, circle(41.5, 19.8, 6), arm, cut(body, grow(head_, 1.8)), head_, dashes)


@icon("effects")
def fx_softspot():
    ticks = lines(5, [(32, 4), (32, 14)], [(32, 50), (32, 60)], [(4, 32), (14, 32)], [(50, 32), (60, 32)])
    return U(ring(32, 32, 19.5, 5.2), ticks, circle(32, 32, 8))


@icon("effects")
def fx_offline():
    m = cut(circle(26, 37, 23), circle(38, 27.5, 18.5), arc(15.5, 39, 4.8, 10, 170, 3))
    big = path([(41, 6), (57, 6), (41, 21.5), (57, 21.5)], 5)
    small = path([(29.5, 29.5), (38.5, 29.5), (29.5, 38), (38.5, 38)], 4)
    return U(cut(m, grow(small, 2.6)), big, small)


@icon("effects")
def fx_plot():
    top = poly([(32, 27), (60, 40.5), (32, 54), (4, 40.5)], 1.5)
    return U(top, path([(6, 47.5), (32, 60), (58, 47.5)], 3.6), plus_at(32, 13.5, 9, 5.6))


@icon("effects")
def fx_neighbour():
    a = house(18.5, 58, 27, 38, 22)
    b = house(47.5, 58, 24, 28, 15)
    return U(a, b, spark(47, 15, 9))


@icon("effects")
def fx_double():
    two = path(smooth([(33, 20), (36, 12), (44, 9), (52, 12), (54.5, 20), (50, 29), (42, 39), (33, 52)], False), 6.6)
    return U(two, line(33, 53, 57, 53, 6.6), lines(6.4, [(7, 31), (23, 47)], [(23, 31), (7, 47)]))


@icon("effects")
def fx_sweet():
    with at(32, 32, -32):
        ball = cut(circle(0, 0, 15), burin((-8.5, 8), (-3, -1), (-4, -11), w=3.4), burin((2, 11), (5, 1), (3, -10), w=3.4))
        fan = lambda k: poly([(k * 15, -4), (k * 29, -12.5), (k * 25.5, 0), (k * 29, 12.5), (k * 15, 4)], 1.2)
        return over(ball, U(fan(1), fan(-1)), 2.4)


@icon("effects")
def fx_quality():
    badge = gear(32, 24, 21, 17.6, 12, 0, 15, 0.62, 1.4)
    badge = cut(badge, path([(23, 24.5), (30, 31), (42, 17.5)], 4.8))
    tail = poly([(19, 38), (12, 60), (21, 56.5), (27, 61), (31, 44)], 1)
    return U(badge, cut(twin(tail), grow(circle(32, 24, 20), 2)))


@icon("effects")
def fx_time():
    glass = poly([(13, 12), (51, 12), (50, 20), (37, 32), (50, 44), (51, 52), (13, 52), (14, 44), (27, 32), (14, 20)], 1)
    sand = poly([(23.5, 53), (32, 42.5), (40.5, 53)], 0.8)
    return U(shell(glass, 4.8), sand, poly([(24.5, 22), (39.5, 22), (32, 29.5)], 0.8), box(9, 5, 55, 12, 2.5), box(9, 52, 55, 59, 2.5))


@icon("effects")
def fx_interest():
    a = U(line(11, 54, 51, 12, 5.8), path([(35, 9.5), (54, 9.5), (54, 28.5)], 5.8))
    return U(a, ring(16, 16.5, 7.6, 5.4), ring(47.5, 48, 7.6, 5.4))


@icon("effects")
def fx_critter():
    body = ellipse(32, 40, 17.5, 12.5)
    body = cut(body, arc(32, 38, 6, 25, 155, 2.8))
    eyes = U(line(26, 30, 25, 20, 3.8), circle(25, 18.5, 4))
    arm = path(bez((17, 36), (7, 36), (6, 28), (10, 21)), 5)
    claw = cut(circle(11, 14, 8.8), poly([(12, 14), (9, -2), (24, -2)], 0))
    legs = lines(4.2, [(18, 46), (6, 50)], [(22, 50), (12, 58)])
    return U(body, twin(U(eyes, arm, claw, legs)))


@icon("effects")
def fx_auto():
    head = cut(box(11, 17, 53, 55, 9), circle(22.5, 33, 5), circle(41.5, 33, 5), line(24, 46, 40, 46, 3.4))
    return U(head, line(32, 9, 32, 18, 4.6), circle(32, 7.6, 4.8), twin(box(3, 29, 8.6, 43, 2)))


# ------------------------------------------------------------------------------------------------
# tracing
# ------------------------------------------------------------------------------------------------
def _ink(field):
    """Coverage after the ink has run a little."""
    m = np.clip(0.5 - field / STEP, 0, 1)
    k = np.exp(-0.5 * ((np.arange(N)[:, None] - np.arange(N)[None]) * STEP / SOFT) ** 2)
    k /= k.sum(1).max()
    return k @ m @ k.T


def _loops(f):
    """Closed outlines at the 0.5 level, by marching squares."""
    f = np.pad(f, 1)
    n = f.shape[0]
    b = f > 0.5
    code = b[:-1, :-1] * 1 + b[:-1, 1:] * 2 + b[1:, 1:] * 4 + b[1:, :-1] * 8
    # edges of a cell: 0 top, 1 right, 2 bottom, 3 left; walk with the inside on the right hand
    table = {1: [(3, 0)], 2: [(0, 1)], 3: [(3, 1)], 4: [(1, 2)], 6: [(0, 2)], 7: [(3, 2)], 8: [(2, 3)], 9: [(2, 0)],
             11: [(2, 1)], 12: [(1, 3)], 13: [(1, 0)], 14: [(0, 3)], 5: [(3, 0), (1, 2)], 10: [(0, 1), (2, 3)]}

    def key(r, c, e):
        return (0, r, c) if e == 0 else (1, r, c + 1) if e == 1 else (0, r + 1, c) if e == 2 else (1, r, c)

    def point(k):
        kind, r, c = k
        a, d = f[r, c], f[r, c + 1] if kind == 0 else f[r + 1, c]
        t = (0.5 - a) / (d - a)
        x, y = (c + t, r) if kind == 0 else (c, r + t)
        return (x - 0.5) * STEP, (y - 0.5) * STEP

    nxt = {}
    for r, c in zip(*np.nonzero((code > 0) & (code < 15))):
        for a, d in table[code[r, c]]:
            nxt[key(r, c, a)] = key(r, c, d)
    out = []
    while nxt:
        start, k = nxt.popitem()
        pts = [point(start)]
        while k != start:
            pts.append(point(k))
            k = nxt.pop(k)
        p = np.array(pts)
        if abs(np.sum(p[:, 0] * np.roll(p[:, 1], -1) - np.roll(p[:, 0], -1) * p[:, 1])) > 1.2:
            out.append(p)
    return out


def _fit(p, t0, t1, tol, out, depth=0):
    """Cubic curves through a run of points (Schneider's method)."""
    if len(p) < 3:
        d = np.hypot(*(p[-1] - p[0])) / 3
        out.append((p[0] + t0 * d, p[-1] + t1 * d, p[-1]))
        return
    u = np.concatenate([[0], np.cumsum(np.hypot(*(p[1:] - p[:-1]).T))])
    u /= u[-1]
    for _ in range(5):
        b0, b1, b2, b3 = (1 - u) ** 3, 3 * u * (1 - u) ** 2, 3 * u * u * (1 - u), u ** 3
        a1, a2 = t0 * b1[:, None], t1 * b2[:, None]
        rest = p - p[0] * (b0 + b1)[:, None] - p[-1] * (b2 + b3)[:, None]
        c00, c01, c11 = (a1 * a1).sum(), (a1 * a2).sum(), (a2 * a2).sum()
        x0, x1 = (a1 * rest).sum(), (a2 * rest).sum()
        det = c00 * c11 - c01 * c01
        ln = np.hypot(*(p[-1] - p[0]))
        l0, l1 = ((x0 * c11 - x1 * c01) / det, (c00 * x1 - c01 * x0) / det) if abs(det) > 1e-12 else (0, 0)
        if l0 < 1e-3 * ln or l1 < 1e-3 * ln:
            l0 = l1 = ln / 3
        c = np.array([p[0], p[0] + t0 * l0, p[-1] + t1 * l1, p[-1]])
        q = c[0] * b0[:, None] + c[1] * b1[:, None] + c[2] * b2[:, None] + c[3] * b3[:, None]
        err = ((q - p) ** 2).sum(1)
        k = int(err.argmax())
        if err[k] < tol * tol:
            out.append((c[1], c[2], c[3]))
            return
        if err[k] > (tol * 6) ** 2:
            break
        d1 = 3 * ((c[1] - c[0]) * ((1 - u) ** 2)[:, None] + 2 * (c[2] - c[1]) * (u * (1 - u))[:, None] + (c[3] - c[2]) * (u * u)[:, None])
        d2 = 6 * ((c[2] - 2 * c[1] + c[0]) * (1 - u)[:, None] + (c[3] - 2 * c[2] + c[1]) * u[:, None])
        num, den = ((q - p) * d1).sum(1), (d1 * d1).sum(1) + ((q - p) * d2).sum(1)
        u = np.clip(np.where(np.abs(den) > 1e-9, u - num / np.where(den == 0, 1, den), u), 0, 1)
        u[0], u[-1] = 0, 1
        if (np.diff(u) < 0).any():
            u = np.sort(u)
    k = min(max(k, 1), len(p) - 2)
    a, b = max(k - 3, 0), min(k + 3, len(p) - 1)
    t = p[a] - p[b]
    t = t / max(np.hypot(*t), 1e-9)
    _fit(p[:k + 1], t0, t, tol, out, depth + 1)
    _fit(p[k:], -t, t1, tol, out, depth + 1)


def _curves(p, tol=0.045):
    """A closed run of points as a list of cubic curves, starting at its sharpest bend."""
    n = len(p)
    s = min(6, n // 6)
    a, b = np.roll(p, s, 0) - p, np.roll(p, -s, 0) - p
    bend = (a * b).sum(1) / np.maximum(np.hypot(*a.T) * np.hypot(*b.T), 1e-9)
    i = int(bend.argmax())
    p = np.vstack([np.roll(p, -i, 0), p[i]])
    s = min(3, n // 8)
    t = p[s] - p[-1 - s]
    t = t / max(np.hypot(*t), 1e-9)
    out = []
    _fit(p, t, -t, tol, out)
    return p[0], out


def drawn(name):
    """The field of an icon, shrunk to FULL if it is larger, and moved to the middle."""
    a = np.arange(-8, 72, 0.25) + 0.125
    y, x = np.meshgrid(a, a, indexing="ij")
    keep, _frames[0] = _frames[0], (x, y, 1.0)
    try:
        ink = ICONS[name]() < 0
    finally:
        _frames[0] = keep
    span = [(q.min(), q.max()) for q in (x[ink], y[ink])]
    scale = min(1.0, FULL / max(hi - lo for lo, hi in span))
    move = []
    for (lo, hi), want in zip(span, LEAN.get(name, (0, 0))):
        off = ((lo + hi) / 2 - 32) * scale - want
        move.append(-off if abs(off) > 0.8 else 0.0)
    with turned(0, scale=scale, dx=move[0], dy=move[1]):
        return ICONS[name]()


def svg(field):
    num = lambda v: ("%.2f" % v).rstrip("0").rstrip(".")
    pair = lambda q: num(q[0]) + " " + num(q[1])
    d = []
    for p in sorted(_loops(_ink(field)), key=lambda q: (q[:, 0].min(), q[:, 1].min())):
        start, curves = _curves(p)
        d.append("M" + pair(start) + "".join("C%s %s %s" % tuple(pair(q) for q in c) for c in curves) + "Z")
    return ('<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="0 0 64 64">'
            '<path fill="#FFFFFF" fill-rule="evenodd" d="%s"/></svg>\n') % "".join(d)


def _make(name):
    text = svg(drawn(name))
    with open(os.path.join(HERE, name + ".svg"), "w", newline="\n") as f:
        f.write(text)
    return name, len(text)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("names", nargs="*")
    ap.add_argument("--list", action="store_true")
    args = ap.parse_args()
    if args.list:
        for g, names in GROUPS.items():
            print("%s (%d): %s" % (g, len(names), ", ".join(names)))
        return
    names = args.names or list(ICONS)
    if len(names) > 8:
        from multiprocessing import Pool
        with Pool(4) as pool:
            sizes = pool.map(_make, names, 4)
    else:
        sizes = [_make(n) for n in names]
    print("%d icons, %.1f kB on average, largest %s" % (len(sizes), sum(s for _, s in sizes) / len(sizes) / 1000, max(sizes, key=lambda t: t[1])))


if __name__ == "__main__":
    main()
