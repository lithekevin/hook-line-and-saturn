"""Builds the sound effects of Hook, Line & Saturn into wav/ (48 kHz, 16-bit, mono).

python make_sfx.py            all of them
python make_sfx.py cast tick  only these
"""
import sys
from concurrent.futures import ProcessPoolExecutor

from synth import *

SFX = {}


def sfx(peak=-4.0, loop=False, lp=10000, hp=28, fin=0.0006, fout=0.012):
    """Register an effect. peak is the final level in dBFS; loops are treated as circular throughout."""
    def deco(fn):
        SFX[fn.__name__] = (fn, dict(peak=peak, loop=loop, lp=lp, hp=hp, fin=fin, fout=fout))
        return fn
    return deco


def finish(x, peak, loop, lp, hp, fin, fout):
    if loop:
        x = filt(x, ("lp4", lp), ("hp", hp, 0.7), circ=True)
        x = zero_start(x - x.mean(), 0.02)
    else:
        x = filt(np.concatenate([np.zeros(24), x, np.zeros(ns(0.02))]), ("lp4", lp), ("hp", hp, 0.7))
        loud = np.nonzero(np.abs(x) > np.abs(x).max() * db(-60))[0]
        x = fade(x[:loud[-1] + ns(0.015)], fin, fout)
        # take out what little offset is left with a bump too slow to hear
        w = np.sin(np.pi * np.arange(len(x)) / len(x)) ** 2
        x = x - w * x.sum() / w.sum()
    return x * db(peak) / np.abs(x).max()


# ------------------------------------------------------------------ materials

def mono(x):
    return x.mean(axis=0) if x.ndim == 2 else x


def note(inst, name, dur=0.5, vel=0.6, var=0, **kw):
    return mono(play(inst, midi(name), dur, vel, var, **kw)).astype(float)


def wood(r, f, t60=0.10, n=None, hard=1.0):
    n = n or ns(t60 * 2 + 0.03)
    j = lambda: r.uniform(0.97, 1.03)
    y = modal(n, [(f, 1, t60), (f * 1.58 * j(), 0.55, t60 * 0.7), (f * 2.43 * j(), 0.32, t60 * 0.5),
                  (f * 3.31 * j(), 0.16, t60 * 0.35), (f * 4.6 * j(), 0.08, t60 * 0.22)], 0.0008, r)
    return y + 0.28 * hard * burst(n, r, 0.0022, 500, 4200)


def metal(r, f, t60=0.35, n=None, hard=1.0):
    n = n or ns(t60 * 1.6 + 0.03)
    j = lambda: r.uniform(0.985, 1.015)
    y = modal(n, [(f, 1, t60), (f * 1.004, 0.4, t60 * 0.9), (f * 1.506 * j(), 0.6, t60 * 0.75),
                  (f * 2.09 * j(), 0.42, t60 * 0.5), (f * 2.83 * j(), 0.24, t60 * 0.33),
                  (f * 3.7 * j(), 0.10, t60 * 0.2)], 0.0006, r)
    return y + 0.22 * hard * burst(n, r, 0.0016, 1200, 6000)


def stone(r, f, t60=0.05, n=None):
    n = n or ns(t60 * 2 + 0.03)
    j = lambda: r.uniform(0.95, 1.05)
    y = modal(n, [(f, 1, t60), (f * 1.36 * j(), 0.7, t60 * 0.8), (f * 1.93 * j(), 0.45, t60 * 0.6),
                  (f * 2.7 * j(), 0.25, t60 * 0.4)], 0.0008, r)
    return y + 0.55 * burst(n, r, 0.004, 400, 4000)


def glass(f, t60=1.0, n=None, a2=0.22):
    """Glassy bell: clear fundamental, a few quick upper partials."""
    n = n or ns(t60 * 1.2 + 0.02)
    return modal(n, [(f, 1, t60), (f * 1.0025, 0.35, t60 * 0.9), (f * 2.0, a2, t60 * 0.45),
                     (f * 2.76, 0.12, t60 * 0.16), (f * 4.07, 0.05, 0.06)], 0.0018)


def bell(f, t60=2.2, n=None):
    """Cast bell, named by its strike note: hum note, minor-third partial and all."""
    n = n or ns(t60 * 1.2)
    return modal(n, [(f * 0.5, 0.42, t60 * 1.1), (f, 1.0, t60 * 0.8), (f * 1.003, 0.5, t60 * 0.75),
                     (f * 1.19, 0.38, t60 * 0.6), (f * 1.5, 0.30, t60 * 0.45), (f * 2.0, 0.62, t60 * 0.42),
                     (f * 2.51, 0.24, t60 * 0.25), (f * 3.01, 0.22, t60 * 0.18), (f * 4.1, 0.12, t60 * 0.10),
                     (f * 5.4, 0.06, t60 * 0.06)], 0.0016)


def bubble(f0, f1, tau, n=None):
    """Water drop: a short tone that rises as it closes."""
    n = n or ns(tau * 7)
    f = f1 + (f0 - f1) * np.exp(-tt(n) / (tau * 0.9))
    return sin1(phase(f)) * perc(n, 0.002, tau)


def pulses(n, rate, r, jitter=0.15, circ=False):
    """Stick and slip: irregular clicks at a moving rate."""
    ph = phase(np.maximum(rate * (1 + jitter * lfn(n, 70, r, circ)), 0.0))
    at = np.nonzero(np.diff(np.floor(ph)) > 0)[0]
    x = np.zeros(n)
    x[at] = r.uniform(0.45, 1.0, len(at))
    return x


ROPE = [(310, 1.0, 0.055), (468, 0.8, 0.05), (742, 0.75, 0.04), (1130, 0.5, 0.03), (1690, 0.28, 0.02), (2300, 0.12, 0.014)]


def creak(n, r, rate, amp, scale=1.0, circ=False, jitter=0.2):
    """Rope or timber under load."""
    ir = modal(ns(0.09), [(f * scale, a, t) for f, a, t in ROPE], 0.0008)
    x = pulses(n, rate, r, jitter, circ) * amp
    y = conv(x, ir, circ=circ)[:n]
    rub = noise(n, r, 400 * scale, 2400 * scale) * amp * 0.05
    return y + rub


def paper(n, r, fc, amp, crackle=0.5):
    """Card stock on card stock."""
    grain = 1 - crackle + crackle * np.abs(lfn(n, 240, r)) * 1.8
    y = sweep(noise(n, r, 500, 7000, -1.5), fc, 0.75) * grain * amp
    pops = pulses(n, np.full(n, 95.0), r, 0.9) * r.uniform(0, 1, n) ** 2 * amp
    return y + 2.2 * filt(pops, ("bp", 2300, 0.7), ("lp", 5200, 0.7)) * crackle * 4


def grains(dur, r, count, maker, spread, fall, t0=0.0):
    """Debris: many small hits, dense at first. maker(r) returns one hit."""
    y = np.zeros(ns(dur))
    for t in np.sort(np.minimum(r.gamma(1.4, spread / 1.4, count), dur * 0.86)):
        add(y, maker(r), t0 + t, r.uniform(0.25, 1.0) * np.exp(-t / fall))
    return y


def bounces(y, r, maker, t, gap, ratio, gain, loss, count):
    """Something hits the floor, again and again, faster and faster."""
    for _ in range(count):
        add(y, maker(r), t, gain)
        t, gap, gain = t + gap, gap * ratio, gain * loss
    return y


# ------------------------------------------------------------------ fishing

@sfx(-4)
def cast():
    r = rng("cast")
    n = ns(0.86)
    y = np.zeros(n)
    add(y, metal(r, 905, 0.10), 0, 0.42)                                        # latch
    add(y, wood(r, 240, 0.08), 0.004, 0.5)
    add(y, thump(ns(0.4), 175, 72, 0.030, 0.055, 0.003, 1.4), 0.016, 0.70)      # the launcher coughs
    add(y, modal(ns(0.4), [(293.7, 1, 0.22), (590, 0.35, 0.14), (888, 0.15, 0.08)], 0.002), 0.018, 0.33)
    add(y, burst(ns(0.3), r, 0.045, 120, 1100, 0.004), 0.016, 0.22)
    t = n
    fc = env(t, [(0, 520), (0.12, 3300), (0.30, 1500), (0.62, 620), (0.86, 480)])
    whip = sweep(noise(n, r, 250, 7500, -2), fc, 1.5) * env(n, [(0, 0), (0.02, 0.05), (0.115, 1), (0.24, 0.42), (0.62, 0.05), (0.8, 0)])
    y += whip * 0.62
    rate = env(n, [(0, 40), (0.08, 120), (0.35, 74), (0.8, 26)])                # line runs off the reel
    ticks = conv(pulses(n, rate, r, 0.08), modal(ns(0.03), [(1480, 1, 0.012), (2260, 0.6, 0.009), (840, 0.7, 0.014)], 0.0004))[:n]
    y += ticks * env(n, [(0, 0), (0.07, 0), (0.14, 0.24), (0.45, 0.13), (0.78, 0)])
    return verb(sat(y, 1.2), "room", 0.16, tail=0.25)


def _hit(r, size=1.0):
    n = ns(0.75)
    y = np.zeros(n)
    add(y, thump(ns(0.3), 235, 104, 0.014, 0.032 * size, 0.0015, 1.6), 0, 0.80)
    add(y, wood(r, 262, 0.095), 0, 0.90)
    add(y, wood(r, 440, 0.055), 0.002, 0.45)
    add(y, metal(r, 1174.7, 0.30 * size, hard=0.8), 0.007, 0.56)
    add(y, metal(r, 1768, 0.18 * size), 0.012, 0.24)
    add(y, burst(ns(0.05), r, 0.003, 900, 5200), 0, 0.30)
    for t, g in ((0.052, 0.13), (0.083, 0.10), (0.127, 0.08), (0.186, 0.05)):   # chain settles
        add(y, metal(r, r.uniform(1650, 2500), 0.055), t, g)
    return y


@sfx(-3)
def hook_hit():
    return verb(sat(_hit(rng("hook_hit")), 1.4), "box", 0.20, tail=0.1)


@sfx(-2)
def hook_crit():
    r = rng("hook_crit")
    y = np.zeros(ns(1.5))
    add(y, _hit(r, 1.35), 0, 1.0)
    add(y, thump(ns(0.4), 130, 55, 0.03, 0.09, 0.002, 1.3), 0, 0.6)
    for k, (nm, t, g) in enumerate((("A5", 0.012, 0.36), ("D6", 0.050, 0.55), ("F#6", 0.082, 0.26), ("A6", 0.112, 0.16))):
        add(y, glass(hz(nm), 1.25 - 0.2 * k), t, g)
    add(y, bell(hz("D5"), 1.3), 0.02, 0.20)
    return verb(sat(y, 1.2), "plate", 0.20, tail=0.3)


@sfx(-6)
def hook_miss():
    r = rng("hook_miss")
    n = ns(0.42)
    fc = env(n, [(0, 900), (0.05, 1900), (0.38, 420)])
    y = sweep(noise(n, r, 200, 5000, -3), fc, 0.9, "lp") * env(n, [(0, 0), (0.035, 1), (0.11, 0.42), (0.36, 0)]) * 0.55
    add(y, bubble(330, 205, 0.032), 0.045, 0.55)
    add(y, bubble(420, 610, 0.014), 0.125, 0.18)
    return verb(y, "box", 0.15, tail=0.05)


@sfx(-13, loop=True)
def reel_loop():
    r = rng("reel")
    n = ns(0.75)
    y = np.zeros(n)
    clicks = 12
    for i in range(clicks):
        t = i * 0.75 / clicks + 0.004
        accent = 1.0 if i % 4 == 0 else 0.80 if i % 2 == 0 else 0.70
        j = r.uniform(0.975, 1.025)
        tock = modal(ns(0.06), [(585 * j, 1, 0.030), (1010 * j, 0.7, 0.022), (1720 * j, 0.42, 0.014), (2550 * j, 0.18, 0.009)], 0.0005)
        tock += 0.30 * burst(ns(0.06), r, 0.0016, 900, 4500)
        add_wrap(y, tock, t, accent * r.uniform(0.92, 1.05))
        add_wrap(y, tock * 0.8, t - 0.017, 0.26)                                 # pawl lifting
    ph = tt(n) * 16                                                             # purr: whole cycles in the loop
    purr = sum(a * sin1(k * ph + 0.13 * k * k) for k, a in ((6, 0.5), (8, 1), (10, 0.5), (12, 0.45), (16, 0.35), (20, 0.18), (24, 0.12)))
    y += 0.085 * purr * (0.8 + 0.2 * sin1(ph))
    y += 0.030 * noise(n, r, 300, 1800) * (0.6 + 0.4 * sin1(ph + 0.4))
    y = y + 0.10 * verb(y, "box", 1.0, 0.0, circ=True)
    return sat(np.tile(y, 3), 1.9)[n:2 * n]                                         # rounder, less spiky clicks


@sfx(-9, loop=True)
def strain_loop():
    r = rng("strain")
    n = ns(2.0)
    rate = env(n, [(0, 30), (0.5, 58), (0.62, 40), (1.15, 82), (1.3, 36), (1.8, 60), (2.0, 30)])
    amp = env(n, [(0, 0.25), (0.35, 0.9), (0.6, 0.25), (1.05, 1.0), (1.3, 0.2), (1.7, 0.75), (2.0, 0.25)])
    y = 0.55 * creak(n, r, rate, amp, 1.0, circ=True)
    y += 0.30 * creak(n, r, rate[::-1] * 0.62, amp[::-1] ** 2, 0.62, circ=True)
    # groan that never stops rising: each voice climbs a fifth and hands over to the next one
    ratio, f0, th = 1.5, 32.7, 0.0
    t = tt(n) / 2.0
    tab = table([1, 0.62, 0.42, 0.24, 0.13, 0.07, 0.04])
    g = np.zeros(n)
    for k in range(8):
        fk = f0 * ratio ** (k + t)
        ph = th + f0 * ratio ** k * 2.0 / np.log(ratio) * (ratio ** t - 1)
        g += np.exp(-((np.log2(fk / 150)) / 0.95) ** 2) * read(tab, ph)
        th += f0 * ratio ** k * 2.0 * (ratio - 1) / np.log(ratio)
    y += 0.20 * g * (0.82 + 0.18 * lfn(n, 5, r, True))
    return y + verb(y, "box", 0.16, 0.0, circ=True)


@sfx(-4)
def surge():
    r = rng("surge")
    n = ns(0.72)
    f0 = env(n, [(0, 62), (0.16, 104), (0.34, 116), (0.72, 70)]) * (1 + 0.05 * lfn(n, 45, r))
    rough = 0.62 + 0.38 * sin1(phase(env(n, [(0, 21), (0.3, 31), (0.72, 24)])))
    f1 = env(n, [(0, 260), (0.24, 620), (0.72, 300)])
    f2 = env(n, [(0, 800), (0.24, 1350), (0.72, 850)])
    y = voice(f0, [(f1, 170, 1.0), (f2, 260, 0.5), (2300, 400, 0.10)], 0.75, 5000)
    y = y / np.abs(y).max() * rough
    y += 0.16 * sweep(noise(n, r, 150, 4000, -3), f2, 1.0) * rough
    y += 0.5 * sin1(phase(f0 * 0.5)) * 0.8
    y *= env(n, [(0, 0), (0.05, 0.55), (0.20, 1), (0.38, 0.8), (0.70, 0), (0.72, 0)])
    y = sat(y, 2.2)
    y += 0.22 * creak(n, r, env(n, [(0, 45), (0.3, 120), (0.72, 60)]), env(n, [(0, 0), (0.1, 1), (0.4, 0.4), (0.7, 0)]))
    return verb(y, "room", 0.15, tail=0.2)


@sfx(-3)
def snap():
    r = rng("snap")
    n = ns(0.95)
    y = np.zeros(n)
    add(y, burst(ns(0.06), r, 0.0035, 900, 5600), 0, 0.55)
    add(y, wood(r, 520, 0.05), 0, 0.40)
    t = tt(n)
    f = 147 * (1 + 1.5 * np.exp(-t / 0.024)) * (1 + 0.085 * np.exp(-t / 0.20) * sin1(phase(env(n, [(0, 21), (0.6, 11), (0.95, 9)]))))
    ph = phase(f)
    tw = np.zeros(n)
    for k in range(1, 26):
        tw += abs(np.sin(np.pi * k * 0.13)) / k ** 0.75 * np.exp(-t * (3.6 + 1.25 * k)) * sin1(k * ph)
    y += 0.50 * tw * perc(n, 0.002, 9)
    whip = sweep(noise(n, r, 300, 7000, -2), env(n, [(0, 3400), (0.16, 700), (0.95, 400)]), 1.4)
    y += 0.20 * whip * env(n, [(0, 0), (0.012, 1), (0.20, 0), (0.95, 0)])
    add(y, bubble(260, 520, 0.022), 0.40, 0.16)
    return verb(sat(y, 1.5), "spring", 0.26, tail=0.35)


@sfx(-4, fout=0.15)
def release():
    r = rng("release")
    n = ns(0.72)
    p = env(n, [(0, 62), (0.10, 69), (0.17, 68.6), (0.33, 76), (0.42, 81), (0.72, 80.6)])
    f = mtof(p) * (1 + 0.004 * sin1(6.2 * tt(n)))
    e = env(n, [(0, 0), (0.05, 0.75), (0.15, 0.55), (0.26, 1), (0.44, 0.75), (0.62, 0), (0.72, 0)])
    y = voice(f, [(env(n, [(0, 320), (0.25, 620), (0.5, 760)]), 200, 1.0), (1150, 260, 0.30), (2400, 400, 0.05)], 0.9, 6000)
    y = 0.75 * y / np.abs(y).max() + 0.30 * sin1(phase(f))
    y = y * e
    y += 0.20 * sweep(noise(n, r, 300, 6000, -2), env(n, [(0, 500), (0.35, 2600), (0.72, 1500)]), 1.2) * env(n, [(0, 0), (0.30, 1), (0.6, 0), (0.72, 0)])
    add(y, note("kalimba", "A5", vel=0.8), 0.34, 1.6)
    add(y, note("kalimba", "D6", vel=0.8), 0.41, 1.5)
    return verb(y, "plate", 0.16, tail=0.3)


@sfx(-5, fin=0.01, fout=0.05)
def fall_whistle():
    r = rng("fall")
    n = ns(2.2)
    t = tt(n) / 2.2
    f = 1420 * (345 / 1420) ** (np.clip((t - 0.05) / 0.95, 0, 1) ** 1.30)
    f = f * (1 + 0.012 * (1 - 0.5 * t) * sin1(6.1 * tt(n)))
    ph = phase(f)
    y = sin1(ph) + 0.17 * sin1(2 * ph) + 0.075 * sin1(3 * ph) + 0.03 * sin1(4 * ph) + 0.25 * sin1(ph * 1.0021)
    y = y + 0.55 * sweep(noise(n, r, 200, 5000), f, 5.0)
    y *= env(n, [(0, 0), (0.07, 0.62), (0.7, 0.72), (1.75, 1.0), (2.12, 0.75), (2.2, 0)]) * (1 + 0.06 * sin1(6.1 * tt(n) + 0.2))
    return y + 0.13 * verb(y, "plate", 1.0, 0.0, tail=0.0)


# ------------------------------------------------------------------ impacts

def _pebble(lo, hi):
    return lambda r: stone(r, np.exp(r.uniform(np.log(lo), np.log(hi))), r.uniform(0.02, 0.06))


def _junk(lo, hi):
    return lambda r: (metal if r.random() < 0.35 else wood)(r, np.exp(r.uniform(np.log(lo), np.log(hi))), r.uniform(0.05, 0.14))


def _slam(n, r, sub, tau_sub, knock, tau_knock, crunch, tau_crunch, count):
    """Weight, knock and crunch: the three things every landing needs. Frequencies in Hz, taus in seconds."""
    y = 0.72 * thump(n, sub * 2.8, sub, 0.030, tau_sub, 0.002, 1.8)
    y += 0.80 * thump(n, knock * 2.0, knock, 0.013, tau_knock, 0.0015, 1.6)
    y += 0.42 * thump(n, knock * 3.4, knock * 1.62, 0.010, tau_knock * 0.7, 0.0015)
    grit = filt(noise(n, r, 180, 3200, -3), ("pk", crunch, 0.8, 6)) * (1 + 0.55 * lfn(n, 75, r))
    y += 0.40 * grit * perc(n, 0.0015, tau_crunch)
    y += 0.62 * grains(n / SR, r, count, _pebble(crunch * 0.5, crunch * 2.6), tau_crunch * 0.8, tau_crunch * 1.5)
    return y


@sfx(-6)
def impact_s():
    r = rng("impact_s")
    n = ns(0.75)
    y = _slam(n, r, 74, 0.055, 178, 0.045, 620, 0.036, 16)
    add(y, stone(r, 392, 0.07), 0.0, 0.40)
    y += grains(0.75, r, 11, _pebble(600, 1900), 0.13, 0.16, 0.045) * 0.26
    return verb(sat(y, 1.4), "room", 0.16, tail=0.15)


@sfx(-4)
def impact_m():
    r = rng("impact_m")
    n = ns(1.35)
    y = _slam(n, r, 56, 0.115, 142, 0.080, 480, 0.070, 30)
    add(y, stone(r, 294, 0.12), 0.0, 0.42)
    add(y, wood(r, 196, 0.15), 0.008, 0.40)
    y += grains(1.35, r, 28, _pebble(420, 1700), 0.24, 0.28, 0.05) * 0.30
    y += grains(1.35, r, 5, _junk(420, 1300), 0.30, 0.35, 0.10) * 0.20
    return verb(sat(y, 1.6), "shed", 0.17, tail=0.3)


@sfx(-3, fout=0.1)
def impact_l():
    r = rng("impact_l")
    n = ns(2.3)
    y = _slam(n, r, 43, 0.25, 110, 0.13, 380, 0.115, 54)
    y += 0.42 * sweep(noise(n, r, 60, 6500, -3.5), env(n, [(0, 4200), (0.09, 1300), (0.6, 420), (2.3, 200)]), 1, "lp") * perc(n, 0.002, 0.19)
    add(y, stone(r, 208, 0.20), 0.0, 0.45)
    add(y, wood(r, 139, 0.22), 0.012, 0.42)
    y += 0.26 * noise(n, r, 30, 120, -3) * perc(n, 0.05, 0.45) * (1 + 0.35 * lfn(n, 9, r))
    y += grains(2.3, r, 62, _pebble(300, 1500), 0.42, 0.50, 0.06) * 0.32
    y += grains(2.3, r, 10, _junk(300, 1200), 0.55, 0.6, 0.12) * 0.22
    bounces(y, r, lambda q: metal(q, 690, 0.16, hard=0.5), 0.62, 0.17, 0.80, 0.14, 0.80, 8)      # a hubcap, of course
    return verb(sat(y, 1.7), "shed", 0.22, tail=0.5)


@sfx(-2, hp=22, fout=0.5)
def impact_xl():
    r = rng("impact_xl")
    n = ns(4.0)
    t = tt(n)
    y = _slam(n, r, 34, 0.60, 87, 0.21, 300, 0.19, 90)
    add(y, thump(ns(3.0), 78, 36.7, 0.10, 0.60, 0.05, 1.5), 0.14, 0.42)                           # ground wave
    y += 0.70 * sweep(noise(n, r, 40, 7000, -3.8), env(n, [(0, 5200), (0.10, 1900), (0.7, 560), (2.0, 260), (4.0, 140)]), 1, "lp") \
        * (perc(n, 0.002, 0.33) + 0.30 * env(n, [(0, 0), (0.45, 1), (3.6, 0), (4.0, 0)]))
    add(y, stone(r, 147, 0.34), 0.0, 0.50)
    add(y, stone(r, 233, 0.22), 0.03, 0.40)
    y += 0.34 * noise(n, r, 26, 95, -3) * env(n, [(0, 0), (0.10, 1), (1.2, 0.55), (3.6, 0), (4.0, 0)]) * (1 + 0.4 * lfn(n, 8, r))
    # the planet rings like a very large, very muffled bell
    y += 0.30 * modal(n, [(73.4, 1, 3.0), (110, 0.9, 2.6), (148.5, 0.6, 1.9), (221, 0.4, 1.2), (296, 0.2, 0.8)], 0.03) * (1 + 0.15 * sin1(3.1 * t))
    y += grains(4.0, r, 130, _pebble(230, 1400), 0.75, 0.90, 0.07) * 0.34
    y += grains(4.0, r, 26, _junk(240, 1100), 0.95, 1.0, 0.14) * 0.24
    bounces(y, r, lambda q: metal(q, 523, 0.22, hard=0.5), 1.25, 0.30, 0.84, 0.12, 0.84, 11)
    return verb(sat(y, 1.7), "canyon", 0.26, tail=0.35)[:ns(4.3)]


# ------------------------------------------------------------------ chunks

@sfx(-13, fout=0.02)
def chunk_pop():
    n = ns(0.20)
    f = hz("D5")
    y = modal(n, [(f, 1, 0.17), (f * 2, 0.20, 0.09), (f * 3, 0.05, 0.05)], 0.0014)
    return y + 0.10 * burst(n, rng("pop"), 0.0018, 700, 3500)


@sfx(-6)
def chunk_big():
    r = rng("chunk_big")
    y = np.zeros(ns(0.75))
    for i, (nm, g) in enumerate((("D5", 0.9), ("A5", 0.8), ("D6", 0.75), ("F#6", 0.42))):
        t = 0.017 * i
        add(y, glass(hz(nm), 0.50 - 0.05 * i, a2=0.30), t, g)
        add(y, modal(ns(0.15), [(hz(nm) * 1.41, 0.25, 0.09), (hz(nm) * 1.87, 0.16, 0.07)], 0.0008), t, g)      # coin edge
    add(y, wood(r, 330, 0.05), 0, 0.45)
    return verb(y, "box", 0.15, tail=0.1)


# ------------------------------------------------------------------ anglers

@sfx(-3)
def squash():
    r = rng("squash")
    n = ns(0.70)
    y = 0.85 * thump(n, 170, 62, 0.020, 0.055, 0.002, 1.8)
    y += 0.55 * sweep(noise(n, r, 80, 6000, -3), env(n, [(0, 3000), (0.08, 600), (0.7, 250)]), 1, "lp") * perc(n, 0.002, 0.040)
    wet = sweep(noise(n, r, 200, 4500, -2), env(n, [(0, 700), (0.06, 1500), (0.16, 520), (0.30, 900), (0.7, 400)]), 4.5)
    y += 1.1 * wet * env(n, [(0, 0), (0.02, 1), (0.12, 0.45), (0.17, 0.6), (0.34, 0), (0.7, 0)]) * (0.7 + 0.3 * lfn(n, 40, r))
    f = env(n, [(0, 700), (0.05, 760), (0.13, 1180), (0.22, 930), (0.36, 520), (0.7, 500)]) * (1 + 0.02 * lfn(n, 50, r))
    ph = phase(f)
    sq = sin1(ph) + 0.42 * sin1(2 * ph) + 0.24 * sin1(3 * ph) + 0.10 * sin1(4 * ph)
    y += 0.34 * sq * env(n, [(0, 0), (0.045, 0), (0.075, 1), (0.20, 0.65), (0.34, 0), (0.7, 0)])
    for t, a, b in ((0.21, 260, 520), (0.29, 330, 610), (0.38, 420, 700)):
        add(y, bubble(a, b, 0.016), t, 0.22)
    return verb(sat(y, 1.6), "box", 0.14, tail=0.1)


@sfx(-4)
def unsquash():
    r = rng("unsquash")
    n = ns(1.0)
    y = np.zeros(n)
    k = ns(0.10)
    pop = sin1(phase(env(k, [(0, 190), (0.030, 760), (0.10, 820)]))) * perc(k, 0.003, 0.018)
    add(y, pop, 0, 0.9)
    add(y, burst(ns(0.04), r, 0.003, 500, 3600), 0.018, 0.25)
    t = tt(n)
    x = np.maximum(t - 0.05, 0)
    f = 147 * 2 ** (0.42 * np.exp(-x / 0.26) * sin1(phase(env(n, [(0, 7.5), (1.0, 11)]))) + 0.30 * (1 - np.exp(-x / 0.25)))
    ph = phase(f)
    bo = sum(k ** -0.9 * np.exp(-x * (3.0 + 0.8 * k)) * sin1(k * ph) for k in range(1, 18))
    y += 0.52 * bo * env(n, [(0, 0), (0.045, 0), (0.06, 1), (1.0, 1)])
    return verb(sat(y, 1.3), "spring", 0.20, tail=0.3)


@sfx(-6)
def jump():
    r = rng("jump")
    n = ns(0.34)
    f = env(n, [(0, 175), (0.05, 215), (0.17, 430), (0.34, 470)])
    ph = phase(f)
    y = (sin1(ph) + 0.28 * sin1(2 * ph) + 0.12 * sin1(3 * ph)) * env(n, [(0, 0), (0.012, 0.8), (0.07, 0.75), (0.21, 0.08), (0.34, 0)])
    y += 0.24 * sweep(noise(n, r, 200, 5000, -3), env(n, [(0, 700), (0.15, 1500), (0.34, 900)]), 0.8) * env(n, [(0, 0), (0.015, 1), (0.12, 0.3), (0.3, 0), (0.34, 0)])
    add(y, thump(ns(0.12), 120, 70, 0.02, 0.022), 0, 0.45)
    return y


@sfx(-6)
def land():
    r = rng("land")
    n = ns(0.36)
    y = 0.95 * thump(n, 125, 58, 0.018, 0.042, 0.003, 1.3)
    y += 0.42 * noise(n, r, 180, 1500, -3) * env(n, [(0, 0), (0.008, 1), (0.05, 0.4), (0.20, 0.08), (0.34, 0), (0.36, 0)])
    y += 0.12 * noise(n, r, 900, 3500) * pulses(n, np.full(n, 160.0), r, 0.8) * 5 * perc(n, 0.01, 0.06)
    y += 0.40 * modal(n, [(165, 1, 0.09), (247, 0.6, 0.06), (392, 0.3, 0.04)], 0.002)
    return sat(y, 1.8)


def _step(i):
    r = rng("step", i)
    n = ns(0.19)
    j = (1.0, 0.93, 1.07)[i]
    dust = noise(n, r, 260 * j, 2300 * j, -2)
    grit = np.zeros(n)
    at = r.integers(ns(0.002), ns(0.10), 34)
    grit[at] = r.uniform(-1, 1, 34)
    grit = filt(grit, ("bp", 1500 * j, 0.8), ("lp", 3800, 0.7)) * 3.2
    e = 0.8 * perc(n, 0.006, 0.020) + np.roll(perc(n, 0.010, 0.026), ns(0.047 + 0.006 * i)) * (tt(n) > 0.04) * 0.55
    y = (dust + grit) * e * 0.55
    return y + 0.60 * thump(n, 112 * j, 74 * j, 0.012, 0.017, 0.003)


@sfx(-14)
def step_1():
    return _step(0)


@sfx(-12.5)
def step_2():
    return _step(1)


@sfx(-15)
def step_3():
    return _step(2)


@sfx(-13, loop=True, lp=8000)
def jet_loop():
    r = rng("jet")
    n = ns(1.5)
    y = noise(n, r, 260, 3600, -3) * (1 + 0.16 * lfn(n, 9, r, True))
    y += 0.55 * filt(noise(n, r), ("bp", 430, 2.2), ("bp", 430, 1.2), circ=True) * 3
    y += 0.55 * noise(n, r, 45, 130, -3) * (1 + 0.25 * lfn(n, 14, r, True))
    y += 0.16 * noise(n, r, 2500, 6200) * (1 + 0.3 * lfn(n, 22, r, True))
    return y


@sfx(-4)
def zip():
    r = rng("zip")
    n = ns(0.70)
    f = env(n, [(0, 118), (0.52, 590), (0.70, 600)], "exp")
    tab = table(saw_amps(600, 3600, 1, 9000))
    e = env(n, [(0, 0), (0.03, 0.55), (0.40, 1), (0.52, 0.85), (0.56, 0), (0.70, 0)])
    y = 0.36 * read(tab, phase(f)) * (0.72 + 0.28 * sin1(phase(f / 8))) * e
    ticks = conv(pulses(n, f / 7, r, 0.03), modal(ns(0.03), [(980, 1, 0.012), (1720, 0.7, 0.010), (2650, 0.3, 0.007)], 0.0004))[:n]
    y += 0.42 * ticks * e
    y += 0.34 * sweep(noise(n, r, 300, 7000, -2), env(n, [(0, 650), (0.5, 3300), (0.7, 2600)]), 1.6) * e
    add(y, wood(r, 310, 0.06), 0.53, 0.65)
    add(y, metal(r, 1175, 0.09), 0.532, 0.22)
    return verb(y, "box", 0.15, tail=0.1)


@sfx(-5)
def splash():
    r = rng("splash")
    n = ns(0.90)
    y = 0.50 * noise(n, r, 350, 4200, -2) * perc(n, 0.002, 0.032)
    y += 0.24 * noise(n, r, 1200, 5600, -1) * env(n, [(0, 0), (0.05, 1), (0.17, 0.5), (0.5, 0), (0.9, 0)]) * (0.6 + 0.4 * lfn(n, 45, r))
    add(y, bubble(270, 540, 0.045), 0.012, 0.85)
    add(y, bubble(200, 330, 0.035), 0.055, 0.45)
    for i in range(11):
        f = np.exp(r.uniform(np.log(520), np.log(1500)))
        add(y, bubble(f, f * r.uniform(1.3, 1.8), r.uniform(0.007, 0.016)), 0.10 + 0.55 * r.random() ** 1.3, r.uniform(0.10, 0.30))
    return verb(y, "box", 0.18, tail=0.1)


# ------------------------------------------------------------------ interface

@sfx(-19, fout=0.008)
def ui_hover():
    n = ns(0.045)
    return modal(n, [(880, 1, 0.030), (1760, 0.16, 0.016), (440, 0.35, 0.02)], 0.0016) + 0.05 * burst(n, rng("hov"), 0.002, 700, 3000)


@sfx(-6)
def ui_click():
    r = rng("click")
    n = ns(0.10)
    y = modal(n, [(494, 1, 0.050), (1085, 0.62, 0.030), (1890, 0.26, 0.018), (247, 0.5, 0.045)], 0.0008)
    add(y, burst(ns(0.03), r, 0.0014, 900, 4800), 0, 0.30)
    add(y, modal(ns(0.04), [(880, 1, 0.02), (1500, 0.5, 0.012)], 0.0006), 0.019, 0.13)
    return y


@sfx(-6, lp=8500)
def ui_open():
    r = rng("open")
    n = ns(0.36)
    y = paper(n, r, env(n, [(0, 1100), (0.20, 2700), (0.36, 2400)]), env(n, [(0, 0), (0.05, 0.5), (0.17, 1), (0.245, 0), (0.36, 0)]))
    add(y, wood(r, 235, 0.045, hard=0.6), 0.232, 0.62)
    add(y, burst(ns(0.05), r, 0.007, 500, 3000), 0.232, 0.30)
    return verb(y, "box", 0.10, tail=0.04)


@sfx(-6, lp=8500)
def ui_close():
    r = rng("close")
    n = ns(0.30)
    y = paper(n, r, env(n, [(0, 2600), (0.15, 1200), (0.30, 900)]), env(n, [(0, 0), (0.03, 0.9), (0.09, 0.8), (0.165, 0), (0.30, 0)]))
    add(y, wood(r, 176, 0.05, hard=0.5), 0.150, 0.80)
    add(y, burst(ns(0.05), r, 0.009, 300, 2000), 0.150, 0.35)
    return verb(y, "box", 0.10, tail=0.04)


@sfx(-6, lp=8500)
def ui_tab():
    r = rng("tab")
    n = ns(0.36)
    e = env(n, [(0, 0), (0.03, 0.55), (0.09, 0.30), (0.17, 1.0), (0.215, 0.35), (0.31, 0), (0.36, 0)])
    y = paper(n, r, env(n, [(0, 1500), (0.10, 2100), (0.18, 3300), (0.36, 1500)]), e, 0.65)
    flap = 0.65 + 0.35 * sin1(phase(env(n, [(0, 30), (0.17, 52), (0.36, 24)])))
    y *= flap
    add(y, burst(ns(0.06), r, 0.010, 250, 2200), 0.205, 0.55)
    add(y, modal(ns(0.06), [(190, 1, 0.05), (330, 0.5, 0.03)], 0.001), 0.205, 0.30)
    return y


@sfx(-5, lp=7000)
def ui_error():
    r = rng("error")
    y = np.zeros(ns(0.45))
    for t, f, g in ((0, hz("D3"), 1.0), (0.135, hz("B2"), 0.95)):
        add(y, thump(ns(0.22), f * 1.35, f, 0.012, 0.042, 0.003, 1.2), t, g)
        add(y, modal(ns(0.15), [(f * 2.0, 0.35, 0.07), (f * 3.1, 0.18, 0.045)], 0.002), t, g)
        add(y, burst(ns(0.08), r, 0.010, 120, 1100), t, 0.30 * g)
    return y


def _drawer(r, big=1.0):
    n = ns(0.5)
    y = np.zeros(n)
    add(y, metal(r, 620, 0.07, hard=0.8), 0, 0.30)
    add(y, wood(r, 176 / big ** 0.4, 0.10 * big), 0.012, 0.85)
    add(y, thump(ns(0.3), 150, 78 / big ** 0.4, 0.016, 0.045 * big, 0.002, 1.3), 0.012, 0.75)
    e = env(n, [(0, 0), (0.03, 0.8), (0.12, 1), (0.16, 0), (0.5, 0)])
    y += 0.20 * filt(noise(n, r, 120, 1500, -3) * (0.6 + 0.4 * sin1(46 * tt(n))), ("pk", 420, 1.5, 5)) * e
    add(y, wood(r, 262, 0.05), 0.158, 0.40)
    add(y, metal(r, 1480, 0.10), 0.160, 0.12)
    return y


@sfx(-4)
def buy():
    r = rng("buy")
    y = np.zeros(ns(0.95))
    add(y, _drawer(r), 0, 0.85)
    for nm, t, g in (("A5", 0.085, 0.62), ("D6", 0.180, 0.75)):
        add(y, glass(hz(nm), 0.45), t, g)
        add(y, note("kalimba", nm, vel=0.7), t, 1.7)
    return verb(y, "room", 0.13, tail=0.15)


@sfx(-3)
def buy_big():
    r = rng("buy_big")
    y = np.zeros(ns(1.7))
    add(y, _drawer(r, 1.6), 0, 1.0)
    for i, nm in enumerate(("D5", "F#5", "A5", "D6", "F#6")):
        t = 0.09 + 0.062 * i
        g = 0.50 + 0.05 * i if i < 4 else 0.45
        add(y, glass(hz(nm), 0.9), t, g)
        add(y, note("kalimba", nm, vel=0.8), t, 1.7)
    for nm in ("D4", "A4", "F#4"):
        add(y, note("vibes", nm, 0.9, 0.6), 0.275, 1.6)
    for t in (0.30, 0.345, 0.40, 0.47, 0.56, 0.66):                              # coins
        add(y, metal(r, r.uniform(1500, 2300), 0.09, hard=0.5), t, 0.09)
    return verb(y, "plate", 0.18, tail=0.3)


@sfx(-5)
def node_light():
    r = rng("node")
    y = np.zeros(ns(2.0))
    k = ns(0.09)
    add(y, sweep(noise(k, r, 800, 6000), env(k, [(0, 1200), (0.09, 3600)]), 2.0) * env(k, [(0, 0), (0.03, 1), (0.09, 0)]), 0, 0.10)
    for i, (nm, g) in enumerate((("D5", 0.60), ("A5", 0.62), ("B5", 0.55), ("E6", 0.60), ("F#6", 0.70))):
        t = 0.010 + 0.078 * i + 0.012 * (i == 4)
        add(y, glass(hz(nm), 1.0 + 0.12 * i), t, g)
    add(y, glass(hz("D5"), 1.5) * env(ns(1.82), [(0, 0), (0.2, 1), (1.82, 1)]), 0.33, 0.28)
    add(y, glass(hz("A5"), 1.4) * env(ns(1.70), [(0, 0), (0.2, 1), (1.70, 1)]), 0.35, 0.22)
    return verb(y, "plate", 0.36, tail=0.4)


def _fanfare(y, notes, t0, spb, vel=0.75, gain=1.0, kind="trumpet", bells=True):
    """notes: list of (beat, beats, [names], velocity scale)."""
    r = rng("fan", len(notes), t0)
    for b, d, chord, v in notes:
        t = t0 + b * spb
        for i, nm in enumerate(chord):
            kd = kind if i == 0 else ("horn" if midi(nm) > 57 else "trombone")
            add(y, note("brass", nm, d * spb * 0.92, vel * v, i, kind=kd), max(0, t + r.normal(0, 0.004)), gain * (1.0 if i == 0 else 0.72))
        if bells:
            add(y, glass(2 * hz(chord[0]) if midi(chord[0]) < 80 else hz(chord[0]), 0.9, a2=0.15), t, 0.05 * gain)
    return y


@sfx(-4)
def milestone():
    y = np.zeros(ns(1.75))
    s = 0.105
    _fanfare(y, [(0, 0.9, ["A4", "F#4", "D4"], 0.8), (1, 0.9, ["D5", "A4", "F#4"], 0.85), (2, 0.9, ["F#5", "D5", "A4"], 0.9),
                 (3, 6.0, ["A5", "F#5", "D5", "A4", "D4"], 1.0)], 0.0, s, 0.72, 0.85)
    add(y, mono(timpani(midi("D2"), 0.6)), 3 * s, 0.16)
    for i, nm in enumerate(("D6", "F#6", "A6")):
        add(y, glass(hz(nm), 0.8), 3 * s + 0.05 * i, 0.10)
    return verb(y, "plate", 0.22, tail=0.35)


@sfx(-3, fout=0.3)
def rank_up():
    """The title motif as a fanfare: hook, line and Sa-turn."""
    r = rng("rank")
    y = np.zeros(ns(2.7))
    s = 0.30
    _fanfare(y, [(0, 0.70, ["D5", "A4", "F#4", "D3"], 0.85), (0.75, 0.24, ["A4", "F#4", "D4"], 0.75),
                 (1.0, 0.95, ["B4", "G4", "D4", "G3"], 0.85), (2.0, 1.95, ["F#5", "D5", "B4", "G3"], 0.95),
                 (4.0, 0.95, ["E5", "C#5", "A4", "A3"], 0.92), (5.0, 2.6, ["D5", "A4", "F#4", "D4", "D3"], 1.0)], 0.0, s, 0.78, 0.8)
    for b, nm, v in ((0, "D2", 0.6), (2, "G2", 0.6), (4, "A2", 0.6), (4.5, "A2", 0.4), (4.75, "A2", 0.5), (5, "D2", 0.85)):
        add(y, mono(timpani(midi(nm), v)), b * s, 0.13)
    add(y, mono(cymbal(0.5, 1, 0.0, 0.5)), 5 * s, 0.09)
    for i, nm in enumerate(("D5", "F#5", "A5", "D6", "F#6")):
        add(y, glass(hz(nm), 1.0), 5 * s + 0.055 * i, 0.15)
    return verb(y, "plate", 0.24, tail=0.3)[:ns(2.85)]


@sfx(-5, fout=0.4)
def discover():
    y = np.zeros(ns(1.9))
    for i, nm in enumerate(("B4", "E5", "A5", "D6")):                             # stacked fourths: what is that?
        add(y, glass(hz(nm), 1.0), 0.105 * i, 0.42 + 0.05 * i)
        add(y, note("vibes", nm, 0.6, 0.6, i), 0.105 * i, 1.1)
    for nm, t, g in (("F#6", 0.52, 0.42), ("E6", 0.76, 0.50)):
        add(y, glass(hz(nm), 1.2), t, g)
    th = line([(0.42, 0.70, midi("F#5"), 0.8), (0.74, 1.35, midi("E5"), 0.9)], "theremin", 0.05, 0.25)
    add(y, mono(th), 0, 0.17)
    p = mono(pad((midi("G3"), midi("D4"), midi("A4"), midi("C#5")), 1.0, 0.6, 7, 0.35, 0.22, 0.6))
    add(y, p, 0.12, 0.075)
    return verb(y, "hall", 0.30, tail=0.3)[:ns(2.0)]


@sfx(-5)
def contract_new():
    r = rng("contract_new")
    y = np.zeros(ns(1.1))
    n = ns(0.34)
    e = env(n, [(0, 0), (0.04, 0.7), (0.10, 0.45), (0.21, 1), (0.30, 0), (0.34, 0)])
    add(y, paper(n, r, env(n, [(0, 1200), (0.25, 2600), (0.34, 2400)]), e, 0.6), 0, 0.85)
    add(y, wood(r, 262, 0.05), 0.285, 0.50)
    for nm, t, v, d in (("F#5", 0.30, 0.8, 0.25), ("A5", 0.43, 1.2, 0.7)):
        add(y, note("vibes", nm, 0.12 if v < 1 else 0.5, 0.7), t, 1.9 * v)
        add(y, glass(hz(nm), d), t, 0.34 * v)
    return verb(y, "room", 0.16, tail=0.15)


@sfx(-4)
def contract_done():
    r = rng("contract_done")
    y = np.zeros(ns(1.6))
    add(y, thump(ns(0.3), 170, 72, 0.014, 0.05, 0.002, 1.5), 0, 0.85)               # rubber stamp
    add(y, wood(r, 205, 0.08), 0, 0.60)
    add(y, burst(ns(0.1), r, 0.016, 300, 2600), 0, 0.30)
    for i, nm in enumerate(("A4", "D5", "F#5", "A5")):
        add(y, note("vibes", nm, 0.7, 0.75, i), 0.115 + 0.07 * i, 1.7)
        add(y, glass(hz(nm), 0.7), 0.115 + 0.07 * i, 0.25)
    for nm, g in (("D6", 0.60), ("F#5", 0.25), ("D5", 0.28)):
        add(y, glass(hz(nm), 1.1), 0.42, g)
    return verb(y, "plate", 0.20, tail=0.3)


# ------------------------------------------------------------------ home

@sfx(-4)
def place():
    r = rng("place")
    y = np.zeros(ns(0.65))
    add(y, wood(r, 165, 0.15), 0, 0.95)
    add(y, thump(ns(0.3), 150, 70, 0.018, 0.045, 0.002, 1.4), 0, 0.55)
    add(y, metal(r, 494, 0.22, hard=0.6), 0.006, 0.52)
    add(y, burst(ns(0.08), r, 0.007, 300, 3600), 0, 0.28)
    add(y, wood(r, 208, 0.09), 0.085, 0.48)
    add(y, metal(r, 740, 0.12, hard=0.5), 0.088, 0.22)
    add(y, metal(r, 1180, 0.06, hard=0.4), 0.140, 0.07)
    return verb(sat(y, 1.3), "room", 0.14, tail=0.12)


@sfx(-5)
def pickup():
    r = rng("pickup")
    n = ns(0.55)
    y = 0.42 * creak(n, r, env(n, [(0, 50), (0.13, 130), (0.55, 100)]), env(n, [(0, 0), (0.03, 1), (0.13, 0.5), (0.17, 0), (0.55, 0)]), 0.9)
    add(y, wood(r, 233, 0.07), 0.0, 0.45)
    f = env(n, [(0, 160), (0.10, 190), (0.27, 440), (0.55, 450)])
    ph = phase(f)
    y += 0.40 * (sin1(ph) + 0.3 * sin1(2 * ph) + 0.1 * sin1(3 * ph)) * env(n, [(0, 0), (0.09, 0), (0.15, 0.8), (0.22, 0.8), (0.32, 0), (0.55, 0)])
    for t, fr, g in ((0.10, 780, 0.22), (0.155, 1050, 0.16), (0.215, 890, 0.12)):
        add(y, metal(r, fr, 0.10, hard=0.6), t, g)
    y += 0.16 * sweep(noise(n, r, 300, 5000, -2), env(n, [(0, 500), (0.3, 2100), (0.55, 1500)]), 1.2) * env(n, [(0, 0), (0.18, 1), (0.36, 0), (0.55, 0)])
    return verb(y, "room", 0.13, tail=0.1)


@sfx(-12, loop=True, lp=6000)
def hum_loop():
    """Three seconds, every tone a whole number of cycles: a small contented engine."""
    r = rng("hum")
    n = ns(3.0)
    t = tt(n)
    y = np.zeros(n)
    for cyc, a in ((220, 1.0), (221, 0.45), (440, 0.55), (441, 0.25), (330, 0.42), (660, 0.20), (880, 0.12), (1320, 0.05)):
        y += a * sin1(cyc / 3.0 * t + r.random())
    y *= 0.17 * (1 + 0.10 * sin1(t / 3.0 * 2) + 0.05 * sin1(t / 3.0 * 7))
    for i in range(12):                                                          # putt, putt, putt
        v = (1.0, 0.74, 0.88, 0.70)[i % 4] * r.uniform(0.93, 1.06)
        p = thump(ns(0.2), 190, 98, 0.018, 0.030, 0.004)
        p += 0.34 * burst(ns(0.2), r, 0.024, 250, 1500, 0.004) + 0.34 * modal(ns(0.2), [(294, 1, 0.07), (440, 0.6, 0.05), (610, 0.3, 0.04)], 0.002)
        add_wrap(y, p, i * 0.25 + 0.03 + r.uniform(-0.004, 0.004), 0.50 * v)
        add_wrap(y, modal(ns(0.05), [(1050, 1, 0.02), (1630, 0.5, 0.014)], 0.001), i * 0.25 + 0.155, 0.045 * v)      # valve
    y += 0.045 * noise(n, r, 200, 1600, -2) * (1 + 0.5 * sin1(4 * t))
    return y + verb(y, "box", 0.18, 0.0, circ=True)


@sfx(-4, fout=0.3)
def moor():
    r = rng("moor")
    y = np.zeros(ns(3.0))
    n = ns(0.50)
    rate = env(n, [(0, 40), (0.13, 105), (0.18, 50), (0.36, 150), (0.50, 60)])
    amp = env(n, [(0, 0), (0.05, 0.7), (0.15, 0.6), (0.19, 0.1), (0.24, 0.8), (0.36, 1.0), (0.40, 0), (0.50, 0)])
    add(y, creak(n, r, rate, amp, 0.85), 0, 0.55)
    add(y, wood(r, 158, 0.10), 0.385, 0.70)
    add(y, bell(hz("D4"), 2.6), 0.44, 0.52)
    add(y, bell(hz("A3"), 2.2), 0.44, 0.16)
    add(y, thump(ns(0.3), 120, 73.4, 0.02, 0.09), 0.44, 0.35)
    return verb(y, "hall", 0.22, tail=0.2)[:ns(3.1)]


@sfx(-3)
def moon_drop():
    r = rng("moon_drop")
    y = np.zeros(ns(2.0))
    add(y, wood(r, 420, 0.04), 0, 0.35)
    n = ns(0.62)
    f = env(n, [(0, 620), (0.05, 600), (0.58, 150), (0.62, 140)], "exp") * (1 + 0.02 * sin1(9 * tt(n)))
    ph = phase(f)
    add(y, (sin1(ph) + 0.22 * sin1(2 * ph) + 0.1 * sin1(3 * ph)) * env(n, [(0, 0), (0.04, 0.6), (0.45, 0.9), (0.58, 0.3), (0.62, 0)]), 0.02, 0.40)

    def bonk(q, s=1.0):
        m = ns(1.0)
        z = thump(m, 118, 49, 0.03, 0.16, 0.002, 1.8) + 0.45 * modal(m, [(98, 1, 0.6), (147, 0.8, 0.5), (221, 0.45, 0.32), (367, 0.25, 0.18), (550, 0.12, 0.10)], 0.002)
        return z + 0.30 * noise(m, q, 60, 1800, -4) * perc(m, 0.002, 0.06)
    for t, g in ((0.62, 1.0), (0.98, 0.34), (1.20, 0.16), (1.34, 0.07)):
        add(y, bonk(r), t, g)
    y += grains(2.0, r, 14, _pebble(500, 1500), 0.2, 0.25, 0.68) * 0.14
    return verb(sat(y, 1.5), "shed", 0.17, tail=0.2)


@sfx(-5)
def lure_on():
    r = rng("lure")
    n = ns(1.75)
    y = np.zeros(n)
    add(y, wood(r, 330, 0.05), 0, 0.60)                                            # knife switch
    add(y, metal(r, 880, 0.08), 0.004, 0.30)
    add(y, burst(ns(0.05), r, 0.004, 800, 4500), 0, 0.25)
    t = tt(n)
    f = env(n, [(0, 55), (0.06, 60), (0.55, 109), (0.8, 110), (1.75, 110)])
    ph = phase(f)
    glow = sum(a * sin1(k * ph) for k, a in ((1, 0.8), (2, 1.0), (3, 0.35), (4, 0.30), (6, 0.12)))
    y += 0.24 * glow * env(n, [(0, 0), (0.05, 0), (0.16, 0.35), (0.60, 1), (1.0, 0.7), (1.70, 0), (1.75, 0)]) * (1 + 0.08 * sin1(8 * t))
    for nm, d, g in (("A3", 0.18, 0.10), ("D4", 0.24, 0.13), ("F#4", 0.30, 0.13), ("A4", 0.38, 0.10), ("E5", 0.50, 0.045)):
        w = env(n, [(0, 0), (d, 0), (d + 0.40, 1), (1.0, 0.8), (1.70, 0), (1.75, 0)])
        p = phase(hz(nm) * env(n, [(0, 0.94), (d + 0.3, 1.0), (1.75, 1.0)]))
        y += g * w * (sin1(p) + 0.35 * sin1(2 * p) + 0.12 * sin1(3 * p) + 0.5 * sin1(p * 1.003))
    for k in range(4):                                                            # filament flickers
        add(y, burst(ns(0.03), r, 0.003, 700, 3500), 0.05 + 0.035 * k + r.uniform(0, 0.01), 0.09)
    add(y, glass(hz("D6"), 0.8), 0.46, 0.14)
    return verb(y, "room", 0.18, tail=0.15)


# ------------------------------------------------------------------ gold, events, whoppers

def _sparkle(dur, r, count, names, shape, t60=(0.16, 0.42), gain=0.3):
    y = np.zeros(ns(dur) + ns(0.6))
    for t in np.sort(r.random(count)) * dur:
        f = hz(names[r.integers(len(names))])
        add(y, glass(f, r.uniform(*t60), a2=0.12), t, gain * shape(t / dur) * r.uniform(0.35, 1.0))
    return y


@sfx(-6, fout=0.3)
def golden():
    r = rng("golden")
    n = ns(2.1)
    y = np.zeros(n)
    add(y, _sparkle(1.65, r, 44, ("D6", "E6", "F#6", "A6", "B6", "A5", "B5"), lambda x: np.sin(np.pi * (0.12 + 0.86 * x) ** 0.8) ** 0.7))
    t = tt(n)
    e = env(n, [(0, 0), (0.5, 1), (1.2, 0.8), (2.0, 0), (2.1, 0)])
    for nm, g in (("D5", 0.16), ("A5", 0.13), ("E5", 0.10), ("F#5", 0.10)):
        y += g * e * (1 + 0.35 * sin1(r.uniform(5, 8) * t + r.random())) * (sin1(hz(nm) * t) + 0.4 * sin1(hz(nm) * 1.004 * t) + 0.15 * sin1(2 * hz(nm) * t))
    return verb(y, "plate", 0.34, tail=0.25)[:ns(2.25)]


@sfx(-2, fout=0.3)
def golden_catch():
    r = rng("golden_catch")
    y = np.zeros(ns(2.8))
    run = ("D4", "E4", "F#4", "A4", "B4", "D5", "E5", "F#5", "A5", "B5", "D6")
    for i, nm in enumerate(run):
        t = 0.44 * (i / len(run)) ** 0.92
        add(y, note("marimba", nm, 0.4, 0.55 + 0.03 * i, i), t, 1.7)
        add(y, glass(hz(nm), 0.5), t, 0.12 + 0.012 * i)
    hit = 0.47
    _fanfare(y, [(0, 1.15, ["D5", "A4", "F#4", "D4", "A3", "D3"], 1.0)], hit, 1.0, 0.80, 0.80)
    add(y, thump(ns(0.8), 130, 50, 0.03, 0.18, 0.002, 1.6), hit, 0.50)
    add(y, mono(cymbal(0.6, 3, 0.0, 0.6)), hit, 0.16)
    for i, nm in enumerate(("D6", "A5", "F#6", "A6", "D6", "F#6")):
        add(y, glass(hz(nm), 1.4 - 0.1 * i), hit + 0.075 * i, 0.30 - 0.03 * i)
    add(y, _sparkle(1.2, r, 34, ("D6", "E6", "F#6", "A6", "B6"), lambda x: (1 - x) ** 0.8), hit + 0.12, 0.55)
    return verb(sat(y, 1.1), "plate", 0.24, tail=0.2)[:ns(2.9)]


@sfx(-4, fout=0.3)
def shower_warn():
    r = rng("warn")
    n = ns(2.7)
    slide = env(n, [(0, -10), (0.85, 0), (1.35, 0.15), (1.55, 0), (2.55, -9), (2.7, -9.3)])
    e = env(n, [(0, 0), (0.12, 0.5), (0.8, 1), (1.5, 0.95), (2.35, 0.35), (2.62, 0), (2.7, 0)])
    y = np.zeros(n)
    for nm, g in (("D4", 0.8), ("F#4", 0.8), ("A4", 1.0), ("D5", 0.42)):
        tab = table(np.arange(1, 13) ** -0.75 / (1 + (np.arange(1, 13) * hz(nm) / 1900) ** 2), schroeder(12))
        f = mtof(midi(nm) + slide + 0.10 * sin1(5.3 * tt(n)))
        for c, a in ((0, 1), (6, 0.7), (-7, 0.7)):
            y += g * a * read(tab, phase(f * cents(c), ph0=r.random()))
    y = y / np.abs(y).max() * e
    y += 0.05 * noise(n, r, 500, 3500) * e
    return verb(y, "hall", 0.24, tail=0.15)[:ns(2.85)]


@sfx(-2, fin=0.004, fout=0.6)
def whopper_horn():
    r = rng("horn")
    n = ns(4.3)
    t = tt(n)
    y = np.zeros(n)
    e = env(n, [(0, 0), (0.10, 0.45), (0.45, 1), (2.15, 0.95), (2.75, 0), (4.3, 0)])
    sag = env(n, [(0, -1.1), (0.22, 0), (2.1, 0), (2.8, -1.6), (4.3, -1.6)])
    for nm, g, kd in (("B1", 1.0, "tuba"), ("F#2", 0.85, "tuba"), ("B2", 0.50, "trombone"), ("D3", 0.20, "trombone")):
        f0 = hz(nm)
        tabs = brass_tables(round(f0, 3), kd)
        for c in (-5, 4):
            f = f0 * cents(100 * sag + c) * (1 + 0.0012 * lfn(n, 5, r))
            y += g * read_morph(tabs, phase(f, ph0=r.random()), 3.6 * e ** 1.5) * e
    y = filt(y, ("lp", 1500, 0.7), ("pk", 190, 1.0, 3))
    y += 0.10 * np.abs(y).max() * noise(n, r, 80, 700, -3) * e
    d = np.zeros(n)
    add(d, filt(y, ("lp", 700, 0.7)), 1.05, 0.26)                                   # the cliff on the far side answers
    return verb(sat(y / np.abs(y).max(), 1.3) + d / np.abs(y).max(), "canyon", 0.45, tail=0.0)


@sfx(-2, hp=24, fin=0.003, fout=0.4)
def whopper_roar():
    r = rng("roar")
    n = ns(3.2)
    f0 = env(n, [(0, 44), (0.55, 74), (1.2, 66), (2.0, 52), (3.2, 34)]) * (1 + 0.035 * lfn(n, 26, r) + 0.02 * lfn(n, 60, r))
    e = env(n, [(0, 0), (0.18, 0.4), (0.65, 1), (1.5, 0.85), (2.4, 0.4), (3.1, 0), (3.2, 0)])
    f1 = env(n, [(0, 190), (0.65, 520), (1.6, 380), (3.2, 170)])
    f2 = env(n, [(0, 520), (0.65, 1080), (1.6, 760), (3.2, 420)])
    y = voice(f0, [(f1, 150, 1.0), (f2, 220, 0.5), (1900, 500, 0.07)], 0.7, 3600)
    y = y / np.abs(y).max()
    y *= 0.72 + 0.28 * sin1(phase(env(n, [(0, 11), (0.7, 19), (3.2, 8)])) + 0.1 * lfn(n, 8, r))
    y += 0.55 * sin1(phase(f0 * 0.5)) + 0.35 * sin1(phase(f0))
    y += 0.30 * sweep(noise(n, r, 60, 3500, -4), f2, 0.8) * (1 + 0.4 * lfn(n, 22, r))
    y = sat(y * e, 1.9)
    wail = env(n, [(0, 150), (0.8, 236), (1.7, 185), (3.2, 118)])
    y += 0.12 * (sin1(phase(wail)) + 0.4 * sin1(phase(wail * 1.503))) * env(n, [(0, 0), (0.6, 1), (2.6, 0), (3.2, 0)])
    return verb(y, "canyon", 0.32, tail=0.1)


@sfx(-3)
def anchor_break():
    r = rng("anchor")
    y = np.zeros(ns(2.1))
    for t, f, g in ((0, 610, 0.75), (0.042, 455, 0.7), (0.105, 330, 1.0), (0.17, 720, 0.35)):
        add(y, stone(r, f, 0.09), t, 0.75 * g)
        add(y, burst(ns(0.1), r, 0.009, 500, 4600), t, 0.40 * g)
    add(y, thump(ns(0.6), 150, 55, 0.025, 0.12, 0.002, 1.7), 0.105, 0.95)
    n = ns(0.9)
    add(y, 0.32 * noise(n, r, 70, 900, -4) * perc(n, 0.02, 0.20) * (1 + 0.5 * lfn(n, 30, r)), 0.10)
    y += grains(2.1, r, 30, _pebble(350, 1500), 0.28, 0.35, 0.14) * 0.24
    add(y, bell(hz("D5"), 1.7), 0.112, 0.36)
    add(y, bell(hz("A4"), 1.5), 0.112, 0.18)
    return verb(sat(y, 1.4), "shed", 0.22, tail=0.25)


@sfx(-3)
def heave():
    r = rng("heave")
    n = ns(0.85)
    y = np.zeros(n)
    add(y, mono(frame_drum(0.9, 1)), 0, 0.42)
    add(y, mono(stomp(0.8, 1)), 0, 0.26)
    m = ns(0.62)
    x = tt(m)
    for i, base in enumerate((50, 50, 47, 54, 59)):                                 # D3 B2 F#3 B3: the crew, roughly
        lag = r.uniform(0, 0.022)
        p = base + env(m, [(0, -2.5), (0.07 + lag, 1.2), (0.20, 0.3), (0.50, -4.0), (0.62, -5)]) + r.normal(0, 0.15)
        f = mtof(p) * (1 + 0.012 * lfn(m, 35, r))
        fm = [(env(m, [(0, 480), (0.10, 330), (0.30, 320), (0.5, 360)]), 90, 1.0),
              (env(m, [(0, 1500), (0.10, 2050), (0.28, 1900), (0.45, 1000)]), 180, 0.40), (2750, 260, 0.14)]
        v = voice(f, fm, 0.62, 4500)
        e = env(m, [(0, 0), (0.03 + lag, 0), (0.075 + lag, 1), (0.24, 0.85), (0.44 + lag, 0), (0.62, 0)])
        y[:m] += 0.40 * v / np.abs(v).max() * e
    y[:m] += 0.13 * sweep(noise(m, r, 300, 5000), env(m, [(0, 1200), (0.08, 2100), (0.62, 800)]), 1.0) \
        * env(m, [(0, 0), (0.02, 1), (0.07, 0.4), (0.25, 0.12), (0.45, 0.25), (0.52, 0), (0.62, 0)])
    return verb(sat(y, 1.6), "room", 0.18, tail=0.1)


@sfx(-3, hp=24, fin=0.02, fout=0.02)
def nova_charge():
    r = rng("charge")
    n = ns(5.0)
    t = tt(n)
    p = t / 5.0
    y = np.zeros(n)
    rise = 24 * p ** 1.8                                                           # two octaves, faster and faster
    for nm, g, d in (("D2", 0.9, 0.0), ("A2", 0.7, 0.0), ("D3", 0.6, 0.1), ("F#3", 0.45, 0.35), ("A3", 0.35, 0.5)):
        f = mtof(midi(nm) + rise + 0.18 * p * sin1(5.6 * t + r.random()))
        k = np.arange(1, 15)
        dark = table(k ** -1.7, r.uniform(0, TAU, 14))
        bright = table(k ** -0.8, r.uniform(0, TAU, 14))
        for c in (-6, 5):
            ph = phase(f * cents(c), ph0=r.random())
            m = np.clip(p ** 1.5, 0, 1)
            y += g * 0.16 * (read(dark, ph) * (1 - m) + read(bright, ph) * m) * np.clip((p - d) / 0.2, 0, 1)
    pulse = 0.5 + 0.5 * sin1(phase(2.0 * 8.5 ** p) - 0.25)                           # heartbeat that speeds up
    y *= 1 - (0.15 + 0.40 * p) * (1 - pulse)
    y += 0.42 * sweep(noise(n, r, 120, 7000, -2.5), 260 * (4200 / 260) ** (p ** 1.3), 1.1) * p ** 2.0 * (0.65 + 0.35 * pulse)
    y += 0.30 * noise(n, r, 28, 95, -2) * p ** 1.4
    names = ("D5", "E5", "F#5", "A5", "B5", "D6", "E6", "F#6")
    s = 2.4
    k = 0
    while s < 4.86:
        add(y, glass(hz(names[k % 8]), 0.35, a2=0.1), s, 0.05 + 0.13 * ((s - 2.4) / 2.5) ** 1.5)
        s += 0.26 * (0.17 ** ((s - 2.4) / 2.5))
        k += 1
    y *= env(n, [(0, 0), (0.40, 0.42), (2.5, 0.55), (4.90, 1.0), (4.965, 1.0), (5.0, 0)]) * (0.62 + 0.38 * p)
    return sat(y + verb(y, "hall", 0.18, 0.0, tail=0.0), 1.2)


@sfx(-2, hp=22, fout=0.4)
def nova_boom():
    r = rng("boom")
    n = ns(6.4)
    t = tt(n)
    y = 1.10 * thump(n, 125, 29, 0.10, 1.05, 0.003, 2.4)
    y += 0.55 * thump(n, 240, 62, 0.05, 0.22, 0.002, 2.0)
    add(y, thump(ns(4.0), 66, 36.7, 0.2, 0.9, 0.09, 1.6), 0.20, 0.55)
    y += 1.05 * sweep(noise(n, r, 24, 7500, -4.2), env(n, [(0, 5600), (0.15, 2300), (0.9, 700), (2.6, 260), (6.4, 120)], "exp"), 1, "lp") \
        * (0.9 * perc(n, 0.003, 0.42) + 0.42 * env(n, [(0, 0), (0.35, 1), (4.6, 0), (6.4, 0)]))
    y += 0.60 * noise(n, r, 24, 85, -3) * env(n, [(0, 0), (0.12, 1), (1.8, 0.5), (5.2, 0), (6.4, 0)]) * (1 + 0.4 * lfn(n, 7, r))
    y += grains(6.4, r, 60, _pebble(200, 1000), 0.9, 0.9, 0.08) * 0.16
    y = sat(y, 2.1)
    # afterglow: a warm chord and a fall of small bells
    glow = np.zeros(n)
    chord = tuple(midi(x) for x in ("D3", "A3", "D4", "F#4", "A4", "E5"))
    for inst, tones, d, g in (("saw", chord, 3.6, 0.22), ("choir", chord[2:], 3.2, 0.18)):
        pd = mono(pad(tones, d, 0.7, 3, 1.2, 0.75, 0.5, 9, inst))
        add(glow, pd / np.abs(pd).max(), 0.35, g)
    add(glow, _sparkle(4.6, r, 95, ("D5", "E5", "F#5", "A5", "B5", "D6", "E6", "F#6", "A6"),
                       lambda x: np.sin(np.pi * np.clip(x * 1.02 + 0.05, 0, 1)) ** 0.8 * (1 - 0.55 * x), (0.3, 0.9), 0.17), 0.55)
    y += verb(glow, "space", 0.55, 0.8, tail=0.0)
    return verb(y, "canyon", 0.16, tail=0.0)


# ------------------------------------------------------------------ people and streaks

@sfx(-6, fout=0.25)
def ping():
    y = np.zeros(ns(1.2))
    n = ns(0.4)
    f = hz("A5") * (1 + 0.035 * np.exp(-tt(n) / 0.018))
    b = (sin1(phase(f)) + 0.20 * sin1(2 * phase(f)) + 0.35 * sin1(0.5 * phase(f))) * perc(n, 0.006, 0.075, 0.03)
    for k, g in enumerate((1.0, 0.36, 0.14, 0.05)):
        add(y, filt(b, ("lp", 5000 / (1 + 1.2 * k), 0.7)), 0.17 * k, g)
    return verb(y, "hall", 0.26, tail=0.1)[:ns(1.25)]


@sfx(-6)
def emote():
    r = rng("emote")
    n = ns(0.26)
    f = env(n, [(0, 430), (0.045, 640), (0.10, 880), (0.17, 800), (0.26, 740)]) * (1 + 0.006 * lfn(n, 40, r))
    ph = phase(f)
    y = sin1(ph) + 0.34 * sin1(2 * ph) + 0.20 * sin1(3 * ph) + 0.06 * sin1(4 * ph)
    return y * env(n, [(0, 0), (0.012, 0.75), (0.09, 1), (0.15, 0.5), (0.235, 0), (0.26, 0)]) + 0.02 * noise(n, r, 800, 4000) * perc(n, 0.01, 0.05)


def _two(a, b, gap=0.13):
    y = np.zeros(ns(1.0))
    for nm, t, d, v in ((a, 0, gap, 0.8), (b, gap, 0.40, 1.15)):                      # the first note makes way for the second
        add(y, note("epiano", nm, d, 0.75), t, 1.5 * v)
        add(y, note("vibes", nm, d, 0.6), t, 1.0 * v)
        add(y, note("kalimba", nm, vel=0.6), t, 0.6 * v)
    return verb(y, "plate", 0.20, tail=0.2)


@sfx(-5)
def join():
    return _two("A4", "D5")


@sfx(-6)
def leave():
    return _two("D5", "A4", 0.15)


@sfx(-5)
def streak_up():
    r = rng("streak_up")
    n = ns(0.62)
    y = np.zeros(n)
    for i, nm in enumerate(("A5", "B5", "D6", "E6", "F#6")):
        add(y, glass(hz(nm), 0.22 + 0.05 * i + 0.12 * (i == 4)), 0.028 * i, 0.38 + 0.08 * i)
    f = env(n, [(0, 620), (0.15, 1480), (0.62, 1480)], "exp")
    y += 0.16 * (sin1(phase(f)) + 0.25 * sin1(2 * phase(f))) * env(n, [(0, 0), (0.10, 1), (0.22, 0.25), (0.45, 0), (0.62, 0)])
    y += 0.16 * sweep(noise(n, r, 500, 7000, -1), env(n, [(0, 900), (0.15, 3800), (0.62, 3000)]), 2.0) * env(n, [(0, 0), (0.12, 1), (0.28, 0), (0.62, 0)])
    return verb(y, "plate", 0.18, tail=0.15)


@sfx(-5)
def streak_lost():
    r = rng("streak_lost")
    n = ns(0.98)
    t = tt(n)
    p = env(n, [(0, 56.4), (0.05, 57), (0.23, 57), (0.265, 54.0), (0.55, 53.9), (0.92, 52.6), (0.98, 52.5)])
    p = p + 0.28 * np.clip((t - 0.42) / 0.15, 0, 1) * sin1(5.6 * t)
    wah = env(n, [(0, 380), (0.07, 980), (0.20, 420), (0.27, 380), (0.40, 1050), (0.92, 380), (0.98, 380)])
    y = voice(mtof(p), [(wah, 260, 1.0), (wah * 2.1, 420, 0.30), (230, 160, 0.5)], 0.55, 4800)
    e = env(n, [(0, 0), (0.04, 1), (0.17, 0.8), (0.225, 0.08), (0.30, 1), (0.60, 0.7), (0.93, 0), (0.98, 0)])
    return verb(sat(y / np.abs(y).max() * e, 1.3), "room", 0.18, tail=0.12)


@sfx(-6)
def tick():
    return mono(woodblock(hz("A5"), 0.8, 1))


# ------------------------------------------------------------------ creatures

@sfx(-4, fin=0.01, fout=0.55)
def whale():
    r = rng("whale")
    n = ns(3.7)
    t = tt(n)
    p = env(n, [(0, 50), (0.55, 57), (0.95, 56.6), (1.25, 62), (1.75, 66.2), (2.05, 64), (2.65, 57), (3.3, 50.5), (3.7, 50)])
    p = p + 0.22 * np.clip((t - 0.4) / 0.6, 0, 1) * sin1(phase(4.3 + 0.9 * lfn(n, 1.2, r)))
    f = mtof(p) * (1 + 0.004 * lfn(n, 20, r))
    f1 = env(n, [(0, 260), (0.8, 480), (1.7, 760), (2.4, 520), (3.7, 240)])
    y = voice(f, [(f1, 170, 1.0), (f1 * 2.3, 300, 0.22), (180, 120, 0.4)], 1.0, 4200)
    y = y / np.abs(y).max() + 0.22 * sin1(phase(f)) + 0.05 * sweep(noise(n, r, 150, 3000), f1 * 1.5, 1.5)
    e = env(n, [(0, 0), (0.35, 0.8), (0.95, 0.55), (1.5, 1.0), (2.2, 0.8), (2.9, 0.45), (3.55, 0), (3.7, 0)])
    y = y * e
    d = np.zeros(n)
    add(d, filt(y, ("lp", 900, 0.7)), 0.46, 0.30)
    add(d, filt(y, ("lp", 600, 0.7)), 0.92, 0.14)
    return verb(y + d, "space", 0.36, tail=0.05)[:ns(3.8)]


@sfx(-4)
def duck():
    r = rng("duck")
    n = ns(0.42)
    f = env(n, [(0, 560), (0.05, 960), (0.12, 1010), (0.165, 880), (0.20, 640), (0.255, 780), (0.36, 560), (0.42, 520)]) * (1 + 0.012 * lfn(n, 60, r))
    ph = phase(f)
    y = sum(a * sin1(k * ph + 0.1 * k) for k, a in ((1, 0.75), (2, 1.0), (3, 0.62), (4, 0.30), (5, 0.16), (6, 0.07)))
    e = env(n, [(0, 0), (0.018, 0.9), (0.12, 1), (0.175, 0.25), (0.205, 0.3), (0.245, 0.75), (0.31, 0.35), (0.38, 0), (0.42, 0)])
    y = y * e + 0.45 * sweep(noise(n, r, 500, 5000), f * 2, 2.5) * e
    return verb(filt(y, ("lp", 4600, 0.7)), "box", 0.14, tail=0.06)


@sfx(-6, fin=0.01)
def teapot():
    r = rng("teapot")
    n = ns(1.3)
    t = tt(n)
    f = env(n, [(0, 780), (0.30, 1480), (0.55, 1700), (0.95, 1740), (1.3, 1250)]) * (1 + 0.006 * sin1(11.5 * t) + 0.003 * lfn(n, 30, r))
    e = env(n, [(0, 0), (0.25, 0.45), (0.55, 1), (0.92, 0.9), (1.22, 0), (1.3, 0)])
    y = (sin1(phase(f)) + 0.12 * sin1(phase(f * 2)) + 0.50 * sin1(phase(f * 0.7937) + 0.2)) * (0.86 + 0.14 * sin1(11.5 * t + 0.3))
    y = y * e * 0.7 + 0.95 * sweep(noise(n, r, 400, 6000), f, 3.0) * e ** 0.7 * 0.6
    y += 0.16 * noise(n, r, 1500, 5500) * env(n, [(0, 0), (0.15, 0.7), (0.6, 1), (1.2, 0), (1.3, 0)])
    add(y, metal(r, 740, 0.12, hard=0.4), 0.02, 0.10)                               # lid
    add(y, metal(r, 760, 0.10, hard=0.4), 0.105, 0.07)
    return verb(y, "room", 0.15, tail=0.1)


@sfx(-5)
def jelly():
    n = ns(0.66)
    t = tt(n)
    f = 294 * 2 ** (0.50 * np.exp(-t / 0.20) * sin1(9.5 * t - 0.08) + 0.22 * t / 0.66)
    ph = phase(f)
    y = (sin1(ph) + 0.36 * sin1(2 * ph) + 0.16 * sin1(3 * ph) + 0.05 * sin1(4 * ph)) * perc(n, 0.010, 0.15)
    y *= 1 - 0.28 * (0.5 + 0.5 * sin1(19 * t)) * np.exp(-t / 0.3)
    add(y, bubble(420, 900, 0.018), 0.0, 0.35)
    add(y, bubble(520, 980, 0.014), 0.30, 0.16)
    return verb(y, "plate", 0.16, tail=0.15)


@sfx(-5)
def sheep():
    r = rng("sheep")
    n = ns(0.92)
    t = tt(n)
    trem = sin1(phase(env(n, [(0, 7.6), (0.9, 9.0)])))
    p = env(n, [(0, 60), (0.09, 64.4), (0.55, 63.6), (0.92, 60.5)]) + 0.55 * np.clip((t - 0.10) / 0.1, 0, 1) * trem + 0.18 * lfn(n, 30, r)
    f = mtof(p)
    fm = [(env(n, [(0, 300), (0.10, 640), (0.7, 600), (0.92, 420)]), 130, 1.0), (env(n, [(0, 1100), (0.10, 1720), (0.92, 1500)]), 200, 0.55), (2550, 300, 0.25)]
    y = voice(f, fm, 0.62, 5500)
    e = env(n, [(0, 0), (0.05, 0.55), (0.12, 1), (0.55, 0.8), (0.82, 0), (0.92, 0)]) * (1 - 0.34 * np.clip((t - 0.10) / 0.1, 0, 1) * (0.5 - 0.5 * trem))
    y = y / np.abs(y).max() * e + 0.07 * sweep(noise(n, r, 400, 5000), np.full(n, 1800.0), 0.9) * e
    return verb(sat(y, 1.3), "room", 0.14, tail=0.1)


# ------------------------------------------------------------------ the swinging haul

@sfx(-5)
def knock_rock():
    r = rng("knock_rock")
    n = ns(0.36)
    y = 0.80 * thump(n, 215, 92, 0.012, 0.032, 0.0012, 1.7)
    add(y, stone(r, 415, 0.065), 0, 0.85)
    add(y, stone(r, 670, 0.038), 0.003, 0.42)
    add(y, burst(ns(0.05), r, 0.0030, 600, 4000), 0, 0.30)
    y += grains(0.36, r, 10, _pebble(700, 2200), 0.05, 0.07, 0.02) * 0.22
    return verb(sat(y, 1.6), "box", 0.12, tail=0.06)


@sfx(-6)
def knock_ice():
    r = rng("knock_ice")
    n = ns(0.60)
    y = np.zeros(n)
    add(y, burst(ns(0.06), r, 0.0028, 1400, 8000), 0, 0.50)
    add(y, thump(ns(0.2), 255, 125, 0.010, 0.024, 0.001, 1.5), 0, 0.55)
    for f, g, t in ((1567, 0.40, 0.0), (2349, 0.28, 0.004), (3136, 0.18, 0.009)):
        add(y, glass(f, 0.15, a2=0.35), t, g)
    y += grains(0.60, r, 28, lambda q: glass(np.exp(q.uniform(np.log(1800), np.log(5000))), q.uniform(0.03, 0.10), a2=0.3), 0.11, 0.17, 0.012) * 0.18
    return verb(sat(y, 1.2), "plate", 0.13, tail=0.12)


@sfx(-5)
def knock_metal():
    r = rng("knock_metal")
    n = ns(0.62)
    y = np.zeros(n)
    add(y, thump(ns(0.25), 195, 88, 0.012, 0.034, 0.0012, 1.7), 0, 0.75)
    add(y, metal(r, 392, 0.24), 0, 0.72)
    add(y, metal(r, 933, 0.15), 0.002, 0.38)
    add(y, burst(ns(0.05), r, 0.0022, 1100, 6200), 0, 0.30)
    for t, g in ((0.060, 0.10), (0.112, 0.06)):
        add(y, metal(r, r.uniform(1500, 2300), 0.06), t, g)
    return verb(sat(y, 1.6), "box", 0.14, tail=0.08)


@sfx(-5, fout=0.05)
def knock_crystal():
    r = rng("knock_crystal")
    n = ns(1.15)
    y = np.zeros(n)
    add(y, burst(ns(0.05), r, 0.0025, 1600, 9000), 0, 0.50)
    add(y, thump(ns(0.2), 260, 130, 0.010, 0.022, 0.001, 1.4), 0, 0.42)
    for i, nm in enumerate(("D5", "A5", "D6", "F#6", "A6")):
        add(y, glass(hz(nm), 0.75 - 0.06 * i, a2=0.28), 0.018 * i, 0.44 - 0.04 * i)
    y += grains(1.15, r, 30, lambda q: glass(hz(("D6", "E6", "F#6", "A6", "B6")[q.integers(5)]) * q.choice((1, 2)), q.uniform(0.05, 0.16), a2=0.2), 0.22, 0.24, 0.02) * 0.16
    return verb(sat(y, 1.1), "plate", 0.20, tail=0.2)


@sfx(-6)
def knock_life():
    r = rng("knock_life")
    n = ns(0.38)
    y = 0.90 * thump(n, 235, 112, 0.020, 0.036, 0.002, 1.3)
    wet = sweep(noise(n, r, 200, 4200, -2), env(n, [(0, 1500), (0.05, 700), (0.12, 1300), (0.38, 500)]), 3.2)
    y += 0.55 * wet * env(n, [(0, 0), (0.008, 1), (0.09, 0.25), (0.13, 0.4), (0.22, 0), (0.38, 0)])
    add(y, bubble(290, 520, 0.018), 0.012, 0.42)
    add(y, bubble(430, 760, 0.012), 0.062, 0.24)
    return verb(sat(y, 1.4), "box", 0.12, tail=0.06)


@sfx(-5)
def knock_odd():
    r = rng("knock_odd")
    n = ns(0.80)
    t = tt(n)
    y = np.zeros(n)
    add(y, thump(ns(0.25), 205, 98, 0.012, 0.032, 0.0012, 1.6), 0, 0.75)
    add(y, wood(r, 311, 0.10), 0, 0.60)
    add(y, metal(r, 622, 0.30, hard=0.5), 0.003, 0.40)
    f = 233 * (1 + 0.10 * np.exp(-t / 0.16) * sin1(phase(env(n, [(0, 16), (0.8, 9)]))))
    y += 0.24 * (sin1(phase(f)) + 0.5 * sin1(2 * phase(f)) + 0.2 * sin1(3 * phase(f))) * perc(n, 0.004, 0.13)
    return verb(sat(y, 1.4), "spring", 0.16, tail=0.2)


@sfx(-8, fout=0.05)
def pluck():
    """Something came loose. Played faster and faster up the scale, so it has to stay clean at four times the speed."""
    y = np.zeros(ns(0.50))
    add(y, note("kalimba", "D4", vel=0.85), 0, 1.7)
    add(y, note("marimba", "D4", 0.3, 0.75, 2), 0, 1.1)
    add(y, glass(hz("D5"), 0.24, a2=0.12), 0.001, 0.15)
    return y


@sfx(-4)
def full_line():
    r = rng("full_line")
    y = np.zeros(ns(0.95))
    add(y, thump(ns(0.3), 135, 58, 0.018, 0.055, 0.002, 1.6), 0, 0.70)           # the rope goes taut
    add(y, wood(r, 247, 0.07), 0.0, 0.42)
    add(y, metal(r, 1175, 0.10, hard=0.4), 0.004, 0.18)
    for nm, t, g in (("A4", 0.0, 0.7), ("D5", 0.050, 0.85), ("A5", 0.100, 1.1)):
        add(y, note("vibes", nm, 0.35, 0.8), t, 1.5 * g)
        add(y, glass(hz(nm), 0.5), t, 0.26 * g)
    return verb(sat(y, 1.2), "plate", 0.18, tail=0.2)


@sfx(-4)
def strain_save():
    r = rng("strain_save")
    n = ns(1.1)
    y = 0.55 * creak(n, r, env(n, [(0, 70), (0.22, 170), (0.30, 60), (1.1, 40)]), env(n, [(0, 0.4), (0.18, 1), (0.27, 0.1), (0.4, 0), (1.1, 0)]))
    add(y, thump(ns(0.4), 160, 64, 0.018, 0.07, 0.002, 1.6), 0.27, 0.85)
    add(y, wood(r, 208, 0.10), 0.27, 0.55)
    for i, nm in enumerate(("D4", "A4", "D5")):
        add(y, note("vibes", nm, 0.5, 0.7, i), 0.33 + 0.035 * i, 1.5)
    return verb(sat(y, 1.3), "room", 0.16, tail=0.2)


@sfx(-11, loop=True, lp=5200)
def swing_loop():
    """Something heavy going round on a rope: air, and nothing but air."""
    r = rng("swing")
    n = ns(2.0)
    y = noise(n, r, 85, 640, -3) * (1 + 0.30 * lfn(n, 5, r, True))
    y += 0.95 * filt(noise(n, r), ("bp", 470, 1.7), circ=True) * (1 + 0.35 * lfn(n, 7, r, True))
    y += 0.10 * noise(n, r, 1400, 4000) * (1 + 0.45 * lfn(n, 9, r, True))
    return y


@sfx(-6)
def boomerang():
    r = rng("boomerang")
    n = ns(1.64)
    spin = 0.5 + 0.5 * sin1(phase(env(n, [(0, 17), (0.8, 13), (1.64, 17)])))
    e = env(n, [(0, 0), (0.03, 1), (0.25, 0.55), (0.8, 0.26), (1.3, 0.6), (1.5, 0.9), (1.58, 0), (1.64, 0)])
    fc = env(n, [(0, 1700), (0.25, 1250), (0.8, 640), (1.5, 1550), (1.64, 1500)])
    y = 1.5 * sweep(noise(n, r, 180, 6500, -2), fc * (0.75 + 0.5 * spin), 1.6) * e * (0.22 + 0.78 * spin ** 2)
    add(y, wood(r, 330, 0.06), 0.0, 0.30)
    add(y, thump(ns(0.1), 170, 90, 0.012, 0.022, 0.0015), 1.53, 0.45)                 # back in the hand
    add(y, wood(r, 262, 0.08), 1.53, 0.55)
    return verb(y, "room", 0.14, tail=0.1)


@sfx(-4)
def lightning():
    r = rng("lightning")
    n = ns(0.75)
    y = 0.8 * burst(n, r, 0.010, 900, 8500)
    buzz = np.tanh(4 * sin1(phase(env(n, [(0, 121), (0.75, 90)])))) * (1 + 0.8 * lfn(n, 60, r))
    y += 0.22 * filt(buzz * perc(n, 0.001, 0.085), ("hp", 260, 0.7))
    y += 0.75 * sweep(noise(n, r, 500, 8000, -1.5), env(n, [(0, 5600), (0.09, 2300), (0.75, 800)]), 1.0) * perc(n, 0.001, 0.055) * np.clip(1 + 0.9 * lfn(n, 85, r), 0, 3)
    y += 0.70 * thump(n, 150, 56, 0.02, 0.07, 0.002, 1.6)
    y += grains(0.75, r, 22, lambda q: burst(ns(0.02), q, 0.0012, 1500, 7000), 0.16, 0.2, 0.03) * 0.30
    return verb(sat(y, 1.6), "shed", 0.20, tail=0.3)


@sfx(-2, hp=24, fout=0.2)
def explosion():
    r = rng("explosion")
    n = ns(1.9)
    y = _slam(n, r, 45, 0.21, 116, 0.10, 500, 0.10, 40)
    y += 1.05 * sweep(noise(n, r, 50, 8000, -3), env(n, [(0, 6200), (0.07, 2300), (0.5, 600), (1.9, 230)]), 1, "lp") * perc(n, 0.0015, 0.17)
    y += 0.32 * noise(n, r, 28, 110, -3) * perc(n, 0.03, 0.42) * (1 + 0.35 * lfn(n, 10, r))
    y += grains(1.9, r, 34, _junk(420, 1700), 0.35, 0.40, 0.06) * 0.28
    return verb(sat(y, 2.0), "canyon", 0.18, tail=0.3)


@sfx(-2, hp=24, fout=0.3)
def conkers():
    """Two hauls run into each other in mid-air."""
    r = rng("conkers")
    n = ns(2.2)
    y = 0.95 * thump(n, 140, 38, 0.035, 0.24, 0.002, 1.9)
    add(y, wood(r, 196, 0.20), 0, 0.95)
    add(y, wood(r, 294, 0.14), 0.002, 0.70)
    add(y, stone(r, 415, 0.10), 0, 0.55)
    add(y, burst(ns(0.05), r, 0.0025, 900, 7000), 0, 0.45)
    y += 0.55 * sweep(noise(n, r, 60, 7000, -3), env(n, [(0, 5400), (0.08, 1700), (0.6, 480), (2.2, 240)]), 1, "lp") * perc(n, 0.002, 0.16)
    for i, nm in enumerate(("D4", "A4", "D5", "F#5", "A5")):
        add(y, bell(hz(nm), 1.6), 0.02 + 0.012 * i, 0.16)
    y += grains(2.2, r, 40, _junk(350, 1500), 0.45, 0.5, 0.08) * 0.24
    return verb(sat(y, 1.7), "canyon", 0.20, tail=0.35)


@sfx(-4, hp=22, fout=0.25)
def quake():
    r = rng("quake")
    n = ns(1.6)
    y = 0.9 * thump(n, 88, 34, 0.06, 0.26, 0.004, 1.7)
    y += 0.60 * noise(n, r, 28, 170, -3) * env(n, [(0, 0), (0.05, 1), (0.6, 0.45), (1.5, 0), (1.6, 0)]) * (1 + 0.5 * lfn(n, 14, r))
    y += grains(1.6, r, 60, _pebble(260, 1300), 0.40, 0.45, 0.04) * 0.36
    return verb(sat(y, 1.6), "shed", 0.18, tail=0.3)


@sfx(-5, fin=0.004, fout=0.1)
def geyser():
    r = rng("geyser")
    n = ns(1.25)
    y = sweep(noise(n, r, 150, 7500, -2), env(n, [(0, 500), (0.12, 2600), (0.5, 3400), (1.25, 1200)]), 0.9) * env(n, [(0, 0), (0.05, 0.8), (0.22, 1), (0.6, 0.5), (1.15, 0), (1.25, 0)]) * (1 + 0.25 * lfn(n, 26, r))
    y += 0.65 * thump(n, 130, 60, 0.03, 0.09, 0.003, 1.4)
    for _ in range(12):
        f = r.uniform(240, 620)
        add(y, bubble(f, f * r.uniform(1.5, 2.1), r.uniform(0.012, 0.026)), r.uniform(0.02, 0.8), r.uniform(0.10, 0.26))
    return verb(y, "room", 0.16, tail=0.15)


@sfx(-3, hp=24, fout=0.1)
def slam_whip():
    """On top of the landing when it was thrown down instead of dropped."""
    r = rng("slam_whip")
    n = ns(1.3)
    y = 1.0 * thump(n, 155, 39, 0.036, 0.19, 0.002, 2.0)
    y += 0.60 * sweep(noise(n, r, 80, 7000, -3), env(n, [(0, 5400), (0.06, 1400), (0.4, 420), (1.3, 240)]), 1, "lp") * perc(n, 0.001, 0.10)
    add(y, burst(ns(0.05), r, 0.0020, 1500, 8500), 0, 0.42)
    y += grains(1.3, r, 40, _pebble(350, 1900), 0.28, 0.32, 0.03) * 0.34
    return verb(sat(y, 1.9), "shed", 0.18, tail=0.3)


@sfx(-3)
def crunch():
    """The Crusher Bowl gets something to do."""
    r = rng("crunch")
    n = ns(1.15)
    y = np.zeros(n)
    for i, (t, g) in enumerate(((0.0, 1.0), (0.13, 0.8), (0.25, 0.9), (0.38, 0.6), (0.52, 0.5), (0.68, 0.3))):
        k = ns(0.3)
        c = 0.55 * filt(noise(k, r, 200, 4200, -3), ("pk", r.uniform(420, 760), 1.0, 8)) * perc(k, 0.002, 0.035) * (1 + 0.6 * lfn(k, 90, r))
        c += 0.55 * thump(k, 170, 74, 0.014, 0.040, 0.0015, 1.6)
        add(y, c, t, g)
        add(y, metal(r, r.uniform(280, 460), 0.14), t + 0.004, 0.26 * g)
    y += grains(1.15, r, 46, _pebble(420, 2000), 0.4, 0.4, 0.02) * 0.30
    return verb(sat(y, 1.8), "shed", 0.16, tail=0.2)


@sfx(-7, fout=0.1)
def slam_full():
    y = np.zeros(ns(1.0))
    for i, nm in enumerate(("D4", "A4", "D5", "F#5")):
        add(y, note("vibes", nm, 0.45, 0.85, i), 0.012 * i, 1.5)
        add(y, note("marimba", nm, 0.3, 0.8, i), 0.012 * i, 1.1)
        add(y, glass(hz(nm) * 2, 0.45), 0.012 * i, 0.11)
    return verb(y, "plate", 0.20, tail=0.2)


@sfx(-5, fout=0.15)
def slam_over():
    y = np.zeros(ns(1.3))
    _fanfare(y, [(0, 0.55, ["A4", "F#4", "D4", "D3"], 0.85), (0.16, 1.0, ["D5", "A4", "F#4", "D3"], 1.0)], 0.0, 0.62, 0.78, 0.80)
    for i, nm in enumerate(("D5", "F#5", "A5", "D6")):
        add(y, note("vibes", nm, 0.4, 0.8, i), 0.10 + 0.02 * i, 1.0)
        add(y, glass(hz(nm), 0.7), 0.10 + 0.02 * i, 0.15)
    add(y, mono(timpani(midi("D2"), 0.7)), 0.0, 0.14)
    return verb(y, "plate", 0.22, tail=0.25)


@sfx(-3, fout=0.25)
def slam_mad():
    r = rng("slam_mad")
    y = np.zeros(ns(2.0))
    s = 0.085
    _fanfare(y, [(0, 0.8, ["D5", "A4", "D4"], 0.8), (1, 0.8, ["F#5", "D5", "A4"], 0.86), (2, 0.8, ["A5", "F#5", "D5"], 0.92),
                 (3, 9.0, ["D6", "A5", "F#5", "D5", "A4", "D3"], 1.0)], 0.0, s, 0.82, 0.85)
    add(y, mono(timpani(midi("D2"), 0.9)), 3 * s, 0.20)
    add(y, mono(cymbal(0.7, 5, 0.0, 0.7)), 3 * s, 0.17)
    for i, nm in enumerate(("D5", "F#5", "A5", "D6", "F#6", "A6")):
        add(y, glass(hz(nm), 1.1 - 0.06 * i), 3 * s + 0.035 * i, 0.20)
    add(y, _sparkle(0.9, r, 26, ("D6", "E6", "F#6", "A6", "B6"), lambda x: (1 - x) ** 0.8), 3 * s + 0.1, 0.42)
    return verb(sat(y, 1.1), "plate", 0.24, tail=0.25)


@sfx(-3, fout=0.3)
def frenzy():
    r = rng("frenzy")
    y = np.zeros(ns(2.7))
    n = ns(0.62)
    y[:n] += 0.55 * sweep(noise(n, r, 150, 7500, -2), env(n, [(0, 300), (0.55, 4200), (0.62, 4600)], "exp"), 1.6) * env(n, [(0, 0), (0.5, 1), (0.58, 0.9), (0.62, 0)])
    for i in range(9):                                                              # drums that cannot wait
        t = 0.60 * (1 - (1 - i / 9) ** 1.45)
        add(y, mono(timpani(midi("D2") + (5 if i % 3 == 2 else 0), 0.45 + 0.05 * i, i)), t, 0.11 + 0.010 * i)
    s = 0.115
    _fanfare(y, [(0, 0.9, ["D5", "A4", "F#4", "D3"], 0.95), (1.5, 0.45, ["D5", "A4", "F#4"], 0.85), (2, 0.9, ["E5", "B4", "G4", "G3"], 0.95),
                 (3, 0.9, ["F#5", "D5", "A4", "A3"], 1.0), (4, 7.0, ["A5", "F#5", "D5", "A4", "D3"], 1.0)], 0.62, s, 0.84, 0.9)
    add(y, mono(cymbal(0.7, 7, 0.0, 0.8)), 0.62, 0.15)
    add(y, thump(ns(0.9), 130, 44, 0.03, 0.20, 0.002, 1.7), 0.62, 0.55)
    add(y, mono(timpani(midi("D2"), 0.95)), 0.62 + 4 * s, 0.20)
    add(y, _sparkle(1.0, r, 30, ("D6", "E6", "F#6", "A6", "B6"), lambda x: (1 - x) ** 0.7), 0.62 + 4 * s, 0.40)
    return verb(sat(y, 1.15), "plate", 0.20, tail=0.3)


@sfx(-7, fout=0.2)
def frenzy_end():
    r = rng("frenzy_end")
    y = np.zeros(ns(1.3))
    for i, nm in enumerate(("A5", "F#5", "E5", "D5", "A4")):
        add(y, note("vibes", nm, 0.30, 0.65, i), 0.075 * i, 1.4)
        add(y, glass(hz(nm), 0.4), 0.075 * i, 0.12)
    add(y, thump(ns(0.4), 110, 52, 0.03, 0.08, 0.004, 1.3), 0.32, 0.45)
    return verb(y, "plate", 0.24, tail=0.25)


# ------------------------------------------------------------------ build

def build(name):
    fn, opt = SFX[name]
    x = finish(np.asarray(fn(), float), **opt)
    write_wav(os.path.join(OUT, name + ".wav"), x)
    return "%-15s %5.2f s  %5.1f dB peak  %6.1f dB rms%s" % (name, len(x) / SR, opt["peak"], 20 * np.log10(rms(x)), "  loop" if opt["loop"] else "")


if __name__ == "__main__":
    names = sys.argv[1:] or list(SFX)
    bad = [n for n in names if n not in SFX]
    if bad:
        sys.exit("unknown effect: " + ", ".join(bad))
    with ProcessPoolExecutor(min(4, len(names))) as ex:
        for text in ex.map(build, names):
            print(text)
