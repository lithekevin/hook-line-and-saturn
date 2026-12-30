"""Composes and renders the music of Hook, Line & Saturn into wav/ (48 kHz, 16-bit, stereo).

python make_music.py                 all tracks
python make_music.py title_theme     only these
python make_music.py --lint          only read the scores and report harsh clashes
python make_music.py --balance ...   also print how loud every part is in every eight bars

Everything is in D major / B minor, so tracks can be cross-faded. Every loop is rendered as a circle: notes, reverb
and echo that run past the last bar come back in at the first one.
"""
import sys
import time
from concurrent.futures import ProcessPoolExecutor

from synth import *

TRACKS = {}


def track(bpm, bars, beats):
    """Register a composition; the numbers are what check.py reports."""
    def deco(fn):
        TRACKS[fn.__name__] = (fn, bars, bpm, beats)
        return fn
    return deco


# ------------------------------------------------------------------ notation

def seq(text, beats, unit=1.0):
    """'D5:1.5 A4:.5 B4:1 | -:2 _:1' -> [(beat, length, midi, accent)]. '-' rests, '_' holds the last note,
    '!' accents, ',' is softer. Lengths are in units. Bars are checked, so a slip of the pen cannot shift the tune."""
    out, pos = [], 0.0
    for b, bar in enumerate(text.split("|")):
        for tok in bar.split():
            nm, d = tok.split(":")
            acc = 1.18 if nm.endswith("!") else 0.78 if nm.endswith(",") else 1.0
            nm = nm.rstrip("!,")
            d = float(d) * unit
            if nm == "_":
                out[-1][1] += d
            elif nm != "-":
                out.append([pos, d, midi(nm), acc])
            pos += d
        if bar.strip() and abs(pos - (b + 1) * beats) > 1e-3:
            raise ValueError("bar %d does not add up (%.3f): %s" % (b + 1, pos - b * beats, bar))
    return [tuple(e) for e in out]


def notes(text):
    return tuple(midi(x) for x in text.split())


class Song:
    def __init__(self, name, bpm, beats, bars, loop=True, tempo=None, tail=0.0):
        self.name, self.beats, self.bars, self.loop = name, beats, bars, loop
        tempo = tempo or [(0, bpm)]                                              # [(beat, bpm)], straight lines between
        b = np.arange(0, bars * beats + 64 + 1 / 32, 1 / 32)
        v = np.interp(b, [p[0] for p in tempo], [p[1] for p in tempo])
        self._b = b
        self._t = np.concatenate([[0], np.cumsum(60 / 32 * 2 / (v[1:] + v[:-1]))])
        self.n = ns(self.t(bars * beats) + (0 if loop else tail))
        self.bus, self.log, self.r = {}, [], rng("song", name)
        self.dry_run = False
        self.balance = None

    def t(self, beat):
        return float(np.interp(beat, self._b, self._t))

    def beat_at(self, t):
        return float(np.interp(t, self._t, self._b))

    def b(self, bar, beat=0.0):
        """Beat number of a 1-based bar."""
        return (bar - 1) * self.beats + beat

    def put(self, part, x, t, gain=1.0, pan=0.0):
        bus = self.bus.get(part)
        if bus is None:
            bus = self.bus[part] = np.zeros((2, self.n), np.float32)
        if pan:
            x = x * np.array([[np.cos((pan + 1) * np.pi / 4)], [np.sin((pan + 1) * np.pi / 4)]], np.float32) * 1.41421
        if self.loop:
            add_wrap(bus, x, t, gain)
        else:
            add(bus, x, max(t, 0.0), gain)

    def _jit(self, beat, jit):
        j = float(np.clip(self.r.normal(0, jit), -2.2 * jit, 2.2 * jit))
        return abs(j) if beat <= 0 else j

    def note(self, part, inst, beat, dur, m, vel=0.6, pan=0.0, jit=0.006, gain=0.0, leg=0.97, **kw):
        self.log.append((part, beat, beat + dur, m))
        j, v = self._jit(beat, jit), vel * (1 + 0.06 * self.r.normal())
        var = int(self.r.integers(3))
        if self.dry_run:
            return
        t0 = self.t(beat)
        x = play(inst, m, max((self.t(beat + dur) - t0) * leg, 0.04), round(np.clip(v, 0.08, 1.0) / 0.05) * 0.05, var, **kw)
        self.put(part, x, t0 + j, db(gain), pan)

    def tune(self, part, inst, bar, text, vel=0.6, unit=1.0, shape=0.10, shift=0, swing=0.0, **kw):
        """Play a written line from a bar. shape swells towards the middle of every four bars."""
        for p, d, m, acc in seq(text, self.beats, unit):
            ph = (p / (4 * self.beats)) % 1.0
            v = vel * acc * (1 - shape + 2 * shape * np.sin(np.pi * ph))
            if (p % self.beats) < 1e-6:
                v *= 1.05
            q = p
            if swing:                                                            # late off-beat sixteenths
                f = (p * 4) % 2
                q = p + (swing if abs(f - 1) < 1e-3 else 0.0) * 0.25
            self.note(part, inst, self.b(bar) + q, d, m + shift, v, **kw)

    def chord(self, part, inst, beat, dur, ms, vel=0.6, strum=0.010, up=True, **kw):
        ms = notes(ms) if isinstance(ms, str) else ms
        order = ms if up else ms[::-1]
        for i, m in enumerate(order):
            t = strum * i / max(1e-9, self.t(beat + 1) - self.t(beat))
            self.note(part, inst, beat + t, dur - t, m, vel * (0.92 if 0 < i < len(ms) - 1 else 1.0), jit=0.003, **kw)

    def pad(self, part, beat, dur, ms, vel=0.6, attack=0.8, release=0.7, bright=0.4, kind="saw", gain=0.0, **kw):
        ms = notes(ms) if isinstance(ms, str) else ms
        for m in ms:
            self.log.append((part, beat, beat + dur, m))
        var = int(self.r.integers(1000))
        if self.dry_run:
            return
        t0 = self.t(beat)
        x = pad(ms, self.t(beat + dur) - t0, vel, var, attack, release, bright, kind=kind, **kw)
        lead = min(attack * 0.35, 0.3) if beat > 0 or self.loop else 0
        self.put(part, x.astype(np.float32), t0 - lead, db(gain) * _pad_gain(kind, round(bright, 2)))

    def solo(self, part, kind, bar, text, vel=0.6, unit=1.0, shift=0, gain=0.0, pan=0.0, port=0.07, vib=0.28, leg=0.98):
        ev = seq(text, self.beats, unit)
        t0 = self.t(self.b(bar))
        out = []
        for i, (p, d, m, acc) in enumerate(ev):
            self.log.append((part, self.b(bar) + p, self.b(bar) + p + d, m + shift))
            a = self.t(self.b(bar) + p) + self._jit(1, 0.010)
            out.append((a - t0 + 0.05, max(a - t0 + 0.12, self.t(self.b(bar) + p + d * leg) - t0 + 0.05), m + shift, vel * acc))
        if self.dry_run:
            return
        x = line(out, kind, port, vib, seed=bar) * _line_gain(kind)
        self.put(part, x.astype(np.float32), t0 - 0.05, db(gain), pan)

    def hit(self, part, fn, beat, vel=0.6, gain=0.0, pan=0.0, jit=0.004, **kw):
        """A drum at matched loudness."""
        j, v = self._jit(beat, jit), vel * (1 + 0.08 * self.r.normal())
        var = int(self.r.integers(4))
        if self.dry_run:
            return
        x = _drum(fn, round(np.clip(v, 0.08, 1.0) / 0.05) * 0.05, var, tuple(sorted(kw.items())))
        self.put(part, x, self.t(beat) + j, db(gain), pan)

    def beatbox(self, part, fn, bars, text, vel=0.6, gain=0.0, step=0.5, swing=0.0, **kw):
        """Drum pattern as text, one character a step: 'x' normal, 'X' loud, 'o' soft, '.' rest. Repeats over the bars."""
        text = text.replace(" ", "").replace("|", "")
        per = int(round(self.beats / step))
        for bar in bars:
            for i in range(per):
                c = text[((bar - bars[0]) * per + i) % len(text)]
                if c == ".":
                    continue
                sw = swing * step if i % 2 else 0.0
                self.hit(part, fn, self.b(bar) + i * step + sw, vel * {"x": 1.0, "X": 1.25, "o": 0.62}[c], gain, **kw)

    def swell(self, part, x, beat, gain=0.0, pan=0.0):
        """Any prepared sound; gain is in dB relative to matched loudness."""
        if not self.dry_run:
            self.put(part, (x * db(-20 - loudness(x))).astype(np.float32), self.t(beat), db(gain), pan)

    # -------------------------------------------------------------- mixing

    def mix(self, spec, echo=(1.5, 0.36, 2300), hall="hall", wobble=1.0, level=-19.0, master=(), drive=1.15):
        """Sum the parts. spec: part -> dict(db, eq, hall, room, echo, trem=(cycles per beat, depth))."""
        m = self.n if self.loop else fast_len(self.n + ns(1.0))
        kw = kweight(m)
        beats = self.bars * self.beats
        dry = np.zeros((2, m // 2 + 1), np.complex64)
        sends = {k: np.zeros_like(dry) for k in ("hall", "room", "echo")}
        rows = []
        for part, bus in self.bus.items():
            sp = dict(db=0.0, eq=(), hall=0.0, room=0.0, echo=0.0, trem=None)
            sp.update(spec[part])
            if sp["trem"]:
                cyc = max(1, round(sp["trem"][0] * beats))                          # whole cycles, so the loop holds
                w = sin1(cyc / self.n * np.arange(self.n)) * sp["trem"][1]
                bus = bus * np.stack([1 + w, 1 - w]).astype(np.float32)
            x = np.fft.rfft(bus, m, axis=1)
            x *= (response(sp["eq"], m) * db(sp["db"])).astype(np.complex64) if sp["eq"] else np.float32(db(sp["db"]))
            rows.append((part, 10 * np.log10((np.abs(x) ** 2 * kw).sum() / m ** 2 + 1e-12)))
            if self.balance is not None:
                y = np.fft.irfft(x * np.sqrt(kw).astype(np.float32), m, axis=1)[:, :self.n]
                cut = [int(self.t(self.b(q)) * SR) for q in range(1, self.bars + 1, 8)] + [self.n]
                self.balance[part] = [10 * np.log10(np.mean(y[:, i:j] ** 2) + 1e-12) for i, j in zip(cut, cut[1:])]
            dry += x
            for k in sends:
                if sp[k]:
                    sends[k] += np.float32(sp[k]) * x
        self.bus.clear()
        out = dry
        if np.any(sends["echo"]):
            z = -1j * TAU * np.arange(m // 2 + 1) / m
            d = self.t(echo[0])
            lp = response([("lp", echo[2], 0.6), ("hp", 320, 0.6)], m)
            tap = np.exp(z * d * SR) * lp
            s = sends["echo"].mean(axis=0)
            den = 1 - (echo[1] * tap) ** 2
            e = np.stack([s * tap / den, s * echo[1] * tap ** 2 / den]).astype(np.complex64)
            e = e + 0.25 * e[::-1]
            out = out + e
            sends["hall"] += 0.35 * e
        for k, nm in (("hall", hall), ("room", "room")):
            if np.any(sends[k]):
                ir = room(nm)
                if ir.shape[1] > m:
                    raise ValueError("reverb longer than the track")
                out = out + sends[k] * np.fft.rfft(ir, m, axis=1).astype(np.complex64)
        out = out * response([("hp", 30, 0.7), ("lp", 11500, 0.6), ("lp", 13500, 0.6), *master], m).astype(np.complex64)
        x = np.fft.irfft(out, m, axis=1)[:, :self.n].astype(np.float64)
        if wobble:
            x = self._wobble(x, wobble)
        x *= db(level) / rms(x)
        x = sat(x, drive, 2)
        if not self.loop:
            x = fade(x, 0.002, 1.2)
        x = filt(x, ("hp", 26, 0.7), circ=self.loop)
        for _ in range(3):
            x = limit(x * db(level) / rms(x), db(-3.4), circ=self.loop)
        tot = 10 * np.log10(sum(10 ** (v / 10) for _, v in rows))
        self.report = "  ".join("%s %.1f" % (p, v - tot) for p, v in rows)
        if self.balance:
            lines = []
            for p, v in sorted(self.balance.items(), key=lambda q: -max(q[1])):
                lines.append("   %-8s" % p + "".join("%7.1f" % (a - tot) if a - tot > -45 else "      ." for a in v))
            sums = [10 * np.log10(sum(10 ** (v[i] / 10) for v in self.balance.values())) - tot for i in range(len(v))]
            self.report = "level by 8 bars\n" + "\n".join(lines) + "\n   %-8s" % "all" + "".join("%7.1f" % a for a in sums)
        return x

    def _wobble(self, x, amount):
        """Tape wow and flutter: whole cycles over the loop."""
        n = self.n
        dur = n / SR
        t = np.arange(n) / n
        d = np.zeros(n)
        for hz_, cents_ in ((0.43, 2.4), (0.71, 1.5), (5.3, 0.9)):
            cyc = max(1, round(hz_ * dur))
            d += cents_ * amount * 0.000578 / (TAU * cyc / dur) * SR * np.sin(TAU * cyc * t + hz_ * 7)
        if not self.loop:
            d -= d.min()
        p = np.arange(n) - d
        i = np.floor(p).astype(np.int64)
        f = p - i
        out = np.empty_like(x)
        w = (-f * (f - 1) * (f - 2) / 6, (f + 1) * (f - 1) * (f - 2) / 2, -(f + 1) * f * (f - 2) / 2, (f + 1) * f * (f - 1) / 6)
        for c in range(2):
            y = np.zeros(n)
            for k in range(4):
                j = i + k - 1
                y += w[k] * (x[c][j % n] if self.loop else x[c][np.clip(j, 0, n - 1)])
            out[c] = y
        return out


@lru_cache(None)
def _pad_gain(kind, bright):
    return db(-20 - loudness(pad((50, 57, 64, 66), 3.0, 0.6, 0, 0.5, 0.5, bright, kind=kind)))


@lru_cache(None)
def _line_gain(kind):
    return db(-20 - loudness(line([(0.05, 1.0, 74, 0.6)], kind)))


@lru_cache(None)
def _drum_gain(fn, kw):
    return db(-20 - loudness(fn(vel=0.6, var=0, **dict(kw))))


@lru_cache(300)
def _drum(fn, vel, var, kw):
    return (fn(vel=vel, var=var, **dict(kw)) * _drum_gain(fn, kw)).astype(np.float32)


def lint(song):
    """Report semitone and minor-ninth rubs between notes that sound together for more than 0.6 beats."""
    ev = sorted(song.log, key=lambda e: e[1])
    seen = {}
    for i, (pa, a0, a1, m) in enumerate(ev):
        for pb, b0, b1, k in ev[i + 1:]:
            if b0 >= a1:
                break
            iv = abs(m - k)
            both = min(a1, b1) - b0
            if both > 0.6 and (iv in (1, 13, 25)):
                bar = int(b0 // song.beats) + 1
                seen.setdefault((bar, pa, pb, min(m, k), max(m, k)), round(both, 2))
    names = "C C# D D# E F F# G G# A A# B".split()
    nm = lambda m: names[m % 12] + str(m // 12 - 1)
    return ["bar %d: %s/%s %s-%s for %.1f beats" % (b, p, q, nm(x), nm(y), v) for (b, p, q, x, y), v in sorted(seen.items())]


# ------------------------------------------------------------------ the theme
# "Hook, line and Sa-turn": down to the fifth, up a step, then the cast, a leap of a fifth, and it is reeled in.

THEME_A = """D5:1.5 A4:.5 B4:1 | F#5:2 E5:1 | D5:1.5 A4:.5 B4:1 | E5:3 |
             B4:1 D5:1 E5:1 | F#5:1.5 A5:.5 F#5:1 | E5:2 D5:.5 B4:.5 | A4:3"""
THEME_A2 = """D5:1.5 A4:.5 B4:1 | F#5:2 E5:1 | D5:1.5 A4:.5 B4:1 | A5!:2 F#5:1 |
              G5:1.5 F#5:.5 E5:1 | F#5:1.5 D5:.5 B4:1 | A4:1 B4:1 E5:1 | D5:3"""
THEME_B = """B4:1 D5:1 F#5:1 | E5:2 C#5:1 | D5:1 B4:1 G4:1 | A4:3 |
             B4:1 D5:.5 E5:.5 F#5:1 | A5:2 F#5:1 | G5:1 E5:1 C5:1 | E5:2 C#5:1"""
HARMONY_A2 = """A4:1.5 F#4:.5 F#4:1 | D5:2 B4:1 | B4:1.5 F#4:1.5 | F#5:2 C#5:1 |
                D5:2 A#4:1 | D5:1.5 A4:.5 F#4:1 | E4:1 G4:1 B4:1 | F#4:3"""


# ------------------------------------------------------------------ scenery

def buoy(name="D5"):
    """A bell buoy somewhere out there."""
    f = hz(name)
    y = modal(ns(3.2), [(f * 0.5, 0.35, 3.0), (f, 1.0, 2.4), (f * 1.19, 0.30, 1.6), (f * 1.5, 0.22, 1.2), (f * 2, 0.40, 1.1), (f * 2.6, 0.12, 0.6)], 0.003)
    return np.stack([y, np.roll(y, 19)])


def meteor(seed, top="A6", land="D5"):
    """A small one, whistling past."""
    r = rng("meteor", seed)
    n = ns(0.75)
    p = np.clip(tt(n) / 0.55, 0, 1)
    f = hz(top) * (hz(land) / hz(top)) ** (p ** 1.4) * (1 + 0.012 * sin1(9 * tt(n)))
    e = env(n, [(0, 0), (0.05, 0.8), (0.40, 1), (0.56, 0.35), (0.75, 0)])
    y = (sin1(phase(f)) + 0.18 * sin1(2 * phase(f)) + 0.05 * sin1(3 * phase(f))) * e
    y += 0.5 * sweep(noise(n, r, 300, 6000), f, 4.0) * e
    return np.stack([y, 0.8 * y + 0.2 * np.roll(y, 31)])


def surf(dur, seed=0):
    """One slow wave of solar wind."""
    r = rng("surf", seed)
    n = ns(dur)
    e = env(n, [(0, 0), (dur * 0.42, 1.0), (dur * 0.62, 0.45), (dur, 0)])
    fc = env(n, [(0, 350), (dur * 0.42, 1500), (dur, 420)])
    return np.stack([sweep(noise(n, r, 200, 5000, -3), fc, 0.7) * e for _ in range(2)])


def hey(seed=0):
    """The whole crew: HEY!"""
    r = rng("hey", seed)
    n = ns(0.55)
    y = np.zeros((2, n))
    for i in range(7):
        lag = r.uniform(0, 0.03)
        p = (57, 59, 62, 54, 59, 62, 50)[i] + env(n, [(0, -1.5), (0.05 + lag, 1.6), (0.18, 0.6), (0.42, -3.5), (0.55, -4)]) + r.normal(0, 0.3)
        fm = [(env(n, [(0, 560), (0.12, 520), (0.35, 330)]), 110, 1.0), (env(n, [(0, 1500), (0.12, 1750), (0.35, 2100)]), 190, 0.5), (2600, 280, 0.2)]
        x = voice(mtof(p) * (1 + 0.012 * lfn(n, 35, r)), fm, 0.75, 5000)
        x = x / np.abs(x).max() * env(n, [(0, 0), (0.015 + lag, 0), (0.05 + lag, 1), (0.16, 0.85), (0.34 + lag, 0), (0.55, 0)])
        x[:ns(0.1)] += 0.12 * burst(ns(0.1), r, 0.03, 700, 3500, 0.01)
        a = (r.uniform(-0.8, 0.8) + 1) * np.pi / 4
        y += np.stack([x * np.cos(a), x * np.sin(a)])
    return y


MIX = dict(
    sea=dict(db=-9, hall=0.4), pad=dict(db=-11, hall=0.25, eq=[("hp", 160, 0.6), ("pk", 270, 0.9, -1.5)]),
    ep=dict(db=-6, hall=0.22, room=0.15, trem=(1.5, 0.16), eq=[("ls", 180, 0.7, -2), ("pk", 270, 0.8, -1.5), ("hs", 1200, 0.6, 5)]),
    bass=dict(db=-3.5, room=0.10), drone=dict(db=-15, hall=0.45), box=dict(db=-9, hall=0.45, echo=0.3),
    vibes=dict(db=-3.5, hall=0.35, echo=0.16, eq=[("hs", 1500, 0.7, 3)]), acc=dict(db=-1.5, hall=0.26, room=0.15), acc2=dict(db=-7, hall=0.3),
    horn=dict(db=-8, hall=0.45), crew=dict(db=-9, hall=0.5, eq=[("hp", 160, 0.6)]), ther=dict(db=-3.5, hall=0.5, echo=0.2),
    ping=dict(db=-11, hall=0.6, echo=0.7), kick=dict(db=-5, room=0.15), brush=dict(db=-5, room=0.25), cym=dict(db=-5, hall=0.3),
    marimba=dict(db=-6, hall=0.22, room=0.15), shaker=dict(db=-6, room=0.2), rim=dict(db=-6, room=0.35), wood=dict(db=-7, room=0.35),
    fx=dict(db=-9, hall=0.35, echo=0.35), bell=dict(db=-9, hall=0.45, room=0.2), clap=dict(db=-7, room=0.45), stomp=dict(db=-3, room=0.3), drum=dict(db=-5, room=0.25), timp=dict(db=-4.5, hall=0.3),
    tune=dict(db=-3, hall=0.2, room=0.2), tuba=dict(db=-9, room=0.2), low=dict(db=-5, hall=0.22, room=0.15), lead=dict(db=-4, hall=0.3))


def spec(s, **over):
    """The house mix with this track's changes."""
    return {p: {**MIX.get(p, {}), **over.get(p, {})} for p in set(MIX) | set(over)}


# ------------------------------------------------------------------ tracks

@track(100, 48, 3)
def title_theme(s):
    ep = {  # voicings above the bass, led so that no voice jumps
        "D": "A3 D4 E4 F#4", "G": "G3 B3 D4 F#4", "D/F#": "F#3 A3 D4 F#4", "Asus": "E3 A3 D4 E4",
        "Em": "E3 G3 B3 D4", "A7s": "E3 G3 A3 D4", "A7": "E3 G3 A3 C#4", "Bm7": "F#3 A3 B3 D4", "F#m7": "F#3 A3 C#4 E4",
        "Gm6": "G3 A#3 D4 E4", "D/A": "F#3 A3 D4 F#4", "A9s": "G3 B3 D4 E4", "Bm": "F#3 B3 D4 F#4", "A/C#": "E3 A3 C#4 E4",
        "G5": "G3 B3 D4 G4", "C": "G3 C4 E4 G4", "Em9": "G3 B3 D4 F#4", "D0": "F#3 A3 D4 E4"}
    form = {1: "D G D G Bm7 G Em9 A9s", 9: "D G D/F# Asus G D/F# Em A7s", 17: "D G Bm7 F#m7 Gm6 D/A A9s D0",
            25: "Bm A/C# G5 D/F# Bm F#m7 C A7", 33: "G G F#m7 Bm7 A9s Gm6 D/A A7s", 41: "D G Bm7 F#m7 Gm6 D/A A9s D0"}
    bass = {
        1: "D2:3 | D2:3 | D2:3 | D2:3 | B1:3 | G2:3 | E2:3 | A2:3",
        9: "D2:2 A2:1 | G2:2 B2:1 | F#2:2 A2:1 | A2:2 E2:1 | G2:2 D2:1 | F#2:2 A2:1 | E2:2 B2:1 | A2:2 A1:1",
        17: "D2:2 A2:1 | G2:2 D3:1 | B2:2 F#2:1 | F#2:2 C#3:1 | G2:2 A#2:1 | A2:2 F#2:1 | A2:2 E2:1 | D2:2 C#3:1",
        25: "B2:2 F#2:1 | C#3:2 A2:1 | G2:2 D3:1 | F#2:2 D2:1 | B2:2 F#2:1 | F#2:2 A2:1 | C3:2 G2:1 | A2:1 B2:1 C#3:1",
        33: "G2:3 | G2:2 D2:1 | F#2:3 | B1:2 F#2:1 | E2:3 | G2:3 | A2:3 | A2:2 A1:1",
        41: "D2:2 A2:1 | G2:2 D3:1 | B2:2 F#2:1 | F#2:2 C#3:1 | G2:2 A#2:1 | A2:2 F#2:1 | A2:2 E2:1 | D2:3"}
    for start, names in form.items():
        for i, nm in enumerate(names.split()):
            bar, ch = start + i, notes(ep[nm])
            b = s.b(bar)
            # pad: always there, hardly noticed
            s.pad("pad", b, 3, ch, 0.62 if start in (33, 1) else 0.5, 0.9, 0.8, 0.5 if start == 33 else 0.36)
            # electric piano: broken chords in the quiet parts, oom-pah-pah when the band plays
            if start in (1, 9, 33):
                order = (0, 1, 2, 3, 2, 1) if i % 2 == 0 else (0, 2, 3, 1, 3, 2)
                for k, o in enumerate(order):
                    s.note("ep", "epiano", b + k / 2, 1.0 if k else 1.6, ch[o], (0.50 if k == 0 else 0.40) + 0.03 * (k == 3), leg=1.0)
            else:
                v = 0.50 if start == 25 else 0.46
                s.chord("ep", "epiano", b + 1, 0.85, ch[1:], v, 0.008)
                s.chord("ep", "epiano", b + 2, 0.75, ch[1:], v * 0.86, 0.008)
                s.note("ep", "epiano", b, 1.0, ch[0], v * 0.8)
        s.tune("bass", "bass", start, bass[start], 0.55 if start in (1, 33) else 0.66, jit=0.005, leg=0.93)

    # 1: far away, a concertina holds the horizon and a music box tries to remember the tune
    s.note("drone", "accordion", s.b(1), 12, midi("D4"), 0.34, attack=1.6, release=0.9)
    s.note("drone", "accordion", s.b(1), 12, midi("A3"), 0.34, attack=2.0, release=0.9)
    s.tune("box", "celesta", 3, "-:2 A5:1 | F#5:3", 0.32, shape=0)
    for bar, beat, v in ((1, 0, -4), (2, 1.6, -9), (4, 0.4, -7), (36, 1.4, -8), (48, 1.5, -8)):
        s.swell("sea", buoy(), s.b(bar, beat), v, pan=-0.45)
    for bar, d in ((1, 4), (4, 5), (8, 4), (33, 5), (37, 4)):
        s.swell("sea", surf(s.t(d * 3), bar), s.b(bar), -9)
    s.tune("box", "celesta", 5, "D5:1.5 A4:.5 B4:1 | F#5:3 | -:1 E5:1 D5:1 | E5:3", 0.46, shape=0)
    # 2: vibraphone sings it alone
    s.tune("vibes", "vibes", 9, THEME_A, 0.62, leg=1.12)
    # 3: concertina takes over, a horn walks down underneath
    s.tune("acc", "accordion", 17, THEME_A2, 0.60)
    s.tune("horn", "brass", 17, "A3:3 | B3:3 | D4:3 | C#4:3 | A#3:3 | A3:3 | G3:2 B3:1 | A3:3", 0.34, kind="horn")
    s.tune("vibes", "vibes", 17, "-:3 | -:1 D6,:1 B5,:1 | -:3 | -:1 C#6,:1 A5,:1 | -:3 | -:3 | -:3 | -:1 A5,:.5 F#5,:.5 E5,:.5 D5,:.5", 0.40)
    # 4: the crew joins in
    s.tune("acc", "accordion", 25, THEME_B, 0.70)
    s.tune("crew", "crew", 25, "F#4:3 | E4:3 | D4:3 | D4:3 | F#4:3 | F#4:3 | E4:3 | E4:3", 0.42, vowels="ou")
    s.tune("crew", "crew", 25, "D4:3 | C#4:3 | B3:3 | A3:3 | D4:3 | C#4:3 | C4:3 | C#4:3", 0.42, vowels="ou")
    s.tune("vibes", "vibes", 25, "-:3 | -:1 A5:.5 E5:.5 C#5:.5 A4:.5 | -:3 | -:1 D5:.5 F#5:.5 A5:.5 F#5:.5 | -:3 | -:1 C#5:.5 E5:.5 F#5:.5 E5:.5 | -:3 | -:1 G5:.5 E5:.5 C#5:.5 A4:.5", 0.46)
    # 5: out of the hatch: theremin over open space, the motif four times slower
    s.solo("ther", "theremin", 33, "D5:3 | A4:1.5 B4:1.5 | F#5:3 | E5:2 D5:1 | G5:3 | E5:2 D5:1 | F#5:2 D5:1 | E5:3", 0.62, port=0.08, vib=0.30)
    for bar, nm in ((33, "A5"), (34, "F#5"), (35, "C#6"), (36, "A5"), (37, "B5"), (38, "D6"), (39, "A5"), (40, "D6")):
        s.note("ping", "kalimba", s.b(bar, 1.5), 0.5, midi(nm), 0.42)
    # 6: everybody
    s.tune("acc", "accordion", 41, THEME_A2, 0.70)
    s.tune("acc2", "melodica", 41, HARMONY_A2, 0.50)
    s.tune("vibes", "vibes", 41, THEME_A2, 0.42, shift=12, leg=1.1)
    s.tune("horn", "brass", 41, "A3:3 | B3:3 | D4:3 | C#4:3 | A#3:3 | A3:3 | G3:2 B3:1 | A3:3", 0.44, kind="horn")
    s.tune("crew", "crew", 41, "F#4:3 | F#4:3 | F#4:3 | E4:3 | D4:3 | D4:3 | E4:3 | D4:3", 0.40, vowels="ou")

    # brushes and boots
    for bars, k in ((range(17, 25), 0.8), (range(25, 33), 1.0), (range(41, 48), 1.0)):
        s.beatbox("kick", kick, bars, "x.....", 0.55 * k, 0)
        s.beatbox("brush", brush_tap, bars, "..x.xo ..x.x.", 0.46 * k, -3)
        for bar in bars:
            s.swell("brush", brush_swirl(s.t(3) * 0.95, 0.4, bar), s.b(bar), -9)
    s.beatbox("kick", stomp, range(25, 33), "X.....", 0.55, -1)
    s.beatbox("brush", tambourine, range(25, 33), "..o.o.", 0.45, -5, pan=0.3)
    s.beatbox("brush", tambourine, range(41, 48), "..o.o.", 0.38, -6, pan=0.3)
    s.swell("cym", cymbal(0.5, 1, 2.4, 0.9), s.b(24, 0) - 1, -7)
    s.swell("cym", cymbal(0.5, 2, 2.6, 1.0), s.b(40, 0) - 1.3, -5)

    return s.mix(spec(s, vibes=dict(db=-4.5), box=dict(db=-8, echo=0.5)))


@track(96, 48, 4)
def drift_1(s):
    """Warm and sunny: two-chord porch music with a marimba that never hurries."""
    v = {"D69": "F#3 A3 B3 E4", "Dmaj9": "F#3 A3 C#4 E4", "Gmaj9": "F#3 A3 B3 D4", "G69": "E3 A3 B3 D4", "F#m7": "F#3 A3 C#4 E4",
         "Bm7": "F#3 A3 D4 E4", "Em9": "G3 B3 D4 F#4", "Em7": "G3 B3 D4 E4", "A13s": "G3 B3 D4 F#4", "D/F#": "A3 B3 D4 E4"}
    form = {1: "D69 Dmaj9 Gmaj9 G69 D69 Bm7 Em9 A13s", 9: "D69 D69 Gmaj9 G69 F#m7 Bm7 Em9 A13s",
            17: "D69 D69 Gmaj9 G69 F#m7 Bm7 Em9 A13s", 25: "Bm7 F#m7 Gmaj9 D/F# Em7 Bm7 Gmaj9 A13s",
            33: "D69 D69 Gmaj9 G69 F#m7 Bm7 Em9 A13s", 41: "D69 Dmaj9 Gmaj9 G69 Em9 Em9 A13s A13s"}
    groove = "D2:1.5 A2:2.5 | D2:3 A2:1 | G2:1.5 D3:2.5 | G2:3 D2:1 | F#2:1.5 C#3:2.5 | B1:3 F#2:1 | E2:1.5 B2:2.5 | A2:3 E2:1"
    bass = {1: "-:4 | -:4 | -:4 | -:4 | D2:4 | B1:4 | E2:4 | A2:3 A1:1", 9: groove, 17: groove,
            25: "B1:4 | F#2:4 | G2:4 | F#2:3 D2:1 | E2:4 | B1:3 D2:1 | G2:4 | A2:3 A1:1", 33: groove,
            41: "D2:1.5 A2:2.5 | D2:3 A2:1 | G2:1.5 D3:2.5 | G2:3 D2:1 | E2:1.5 B2:2.5 | E2:4 | A2:1.5 E2:2.5 | A2:2 -:2"}
    for start, names in form.items():
        quiet = start in (1, 25)
        for i, nm in enumerate(names.split()):
            b, ch = s.b(start + i), notes(v[nm])
            s.pad("pad", b, 4, ch, 0.62 if quiet else 0.45, 1.2, 0.9, 0.42 if quiet else 0.30)
            if quiet:
                s.chord("ep", "epiano", b, 3.6, ch, 0.48, 0.035)
                if i % 2 or start == 25:
                    for k, o in ((1.5, 3), (2.0, 2), (2.5, 1), (3.0, 3)):
                        s.note("ep", "epiano", b + k, 1.2, ch[o] + (12 if k == 3.0 else 0), 0.34)
            elif i % 2 == 0:
                s.chord("ep", "epiano", b, 1.35, ch, 0.52, 0.010)
                s.chord("ep", "epiano", b + 1.5, 1.6, ch[1:], 0.40, 0.008)
            else:
                s.chord("ep", "epiano", b, 2.4, ch, 0.48, 0.012)
                s.chord("ep", "epiano", b + 3.5, 0.4, ch[1:], 0.32, 0.006)
        s.tune("bass", "bass", start, bass[start], 0.62, leg=0.92, shape=0.05)
    # the marimba: three against the bar, always a little different
    riff_d = "A4:.5 -:1 D5:.5 -:1 E5:.5 -:.5 | -:.5 F#5:.5 -:1 E5:.5 -:1 D5:.5"
    riff_g = "B4:.5 -:1 D5:.5 -:1 F#5:.5 -:.5 | -:.5 E5:.5 -:1 D5:.5 -:1 B4:.5"
    riff_f = "A4:.5 -:1 C#5:.5 -:1 E5:.5 -:.5 | -:.5 F#5:.5 -:1 D5:.5 -:1 A4:.5"
    riff_e = "B4:.5 -:1 D5:.5 -:1 E5:.5 -:.5 | -:.5 F#5:.5 -:1 E5:.5 -:1 B4:.5"
    for start, vel in ((9, 0.50), (17, 0.38), (33, 0.40), (41, 0.44)):
        last = riff_e if start != 41 else riff_e.split("|")[0] + "| -:4"
        for k, t in enumerate((riff_d, riff_g, riff_f if start != 41 else riff_e, last)):
            s.tune("marimba", "marimba", start + 2 * k, t, vel * (1 if start != 41 else 1 - 0.13 * k), shape=0.04)
    for bar, beat, nm in ((2, 2.5, "A5"), (2, 3, "B5"), (4, 2.5, "F#5"), (4, 3, "A5"), (6, 3, "D6"), (8, 2.5, "B5"), (26, 2, "A5"), (28, 2.5, "D6"), (30, 2, "F#5"), (32, 2.5, "B5"), (48, 2.5, "A5")):
        s.note("ping", "kalimba", s.b(bar, beat), 0.8, midi(nm), 0.42)
    # tune 1: vibraphone; ends on the cadence of the title theme
    s.tune("vibes", "vibes", 17, """F#5:1.5 E5:.5 D5:1 A4:1 | B4:3 -:1 | -:1 D5:.5 E5:.5 F#5:1 A5:1 | F#5:2.5 -:1.5 | -:4 |
           F#5:1.5 E5:.5 D5:1 B4:1 | A4:1 B4:1 E5:2 | D5:3 -:1""", 0.58, leg=1.1)
    # accordion sits on the porch
    s.tune("acc", "accordion", 25, "F#4:2 A4:2 | E4:3 C#4:1 | D4:3 E4:1 | F#4:4 | G4:2 B4:2 | A4:3 F#4:1 | F#4:2 D4:2 | E4:4", 0.50, attack=0.09)
    # tune 2: hook, line and Saturn, whistled over the fence
    s.tune("acc2", "melodica", 33, """D5:1.5 A4:.5 B4:1 -:1 | F#5:2 E5:1 -:1 | D5:1.5 A4:.5 B4:1 -:1 | E5:3 -:1 | -:4 |
           D5:1 E5:1 F#5:2 | A5:1.5 F#5:.5 E5:1 D5:1 | E5:2 B4:1 -:1""", 0.56)
    s.tune("vibes", "vibes", 41, "-:4 | -:2 A5,:1 F#5,:1 | -:4 | -:2 B5,:1 D5,:1 | -:4 | -:1 A4,:1 B4,:1 E5,:1 | D5,:4 | -:4", 0.46, leg=1.2)
    for bars, k in ((range(9, 25), 1.0), (range(33, 47), 1.0)):
        s.beatbox("kick", kick, bars, "x..o.... x..o..o.", 0.48 * k, -2)
        s.beatbox("brush", brush_tap, bars, "..o...x. ..o...xo", 0.42 * k, -5)
        s.beatbox("shaker", shaker, bars, "oxoxoxox", 0.40 * k, -4, pan=0.35)
    s.beatbox("rim", rim, list(range(17, 25)) + list(range(33, 41)), "x..x..o. ..x.x...", 0.36, -7, pan=-0.35)
    for bar in (1, 25):
        s.swell("sea", surf(s.t(12), bar), s.b(bar), -8)
        s.swell("sea", surf(s.t(12), bar + 1), s.b(bar + 4), -8)
    return s.mix(spec(s, ep=dict(db=-5.5), marimba=dict(db=-5), vibes=dict(db=-3), acc=dict(db=-6), acc2=dict(db=-5), pad=dict(db=-9.5), sea=dict(db=-4.5)), level=-19.6)


@track(64, 32, 4)
def drift_2(s):
    """Dreamy: the engines are off. The theremin sings the title motif at a quarter of its speed."""
    v = {"Gmaj9": "B3 D4 F#4 A4", "D/F#": "A3 D4 E4 A4", "Em9": "G3 B3 D4 F#4", "Bm11": "A3 D4 E4 F#4", "A9s": "G3 B3 D4 E4",
         "F#m7": "A3 C#4 E4 F#4", "C": "G3 B3 D4 F#4", "G/B": "G3 B3 D4 F#4", "Gm6": "G3 A#3 D4 E4", "D/A": "F#3 A3 D4 E4"}
    form = {1: "Gmaj9 D/F# Em9 Bm11 Gmaj9 D/F# Em9 A9s", 9: "Gmaj9 D/F# Em9 Bm11 Gmaj9 A9s F#m7 Bm11",
            17: "C G/B Gm6 D/A Gmaj9 F#m7 Em9 A9s", 25: "Gmaj9 D/F# Em9 Bm11 Gmaj9 D/F# Em9 A9s"}
    bass = {1: "G2:4 | F#2:4 | E2:4 | B1:4 | G2:4 | F#2:4 | E2:4 | A2:4", 9: "G2:4 | F#2:4 | E2:4 | B1:4 | G2:4 | A2:4 | F#2:4 | B1:2 B2:2",
            17: "C3:4 | B2:4 | A#2:4 | A2:4 | G2:4 | F#2:4 | E2:4 | A2:2 A1:2", 25: "G2:4 | F#2:4 | E2:4 | B1:4 | G2:4 | F#2:4 | E2:4 | A1:4"}
    for start, names in form.items():
        for i, nm in enumerate(names.split()):
            b, ch = s.b(start + i), notes(v[nm])
            s.pad("pad", b, 4, ch, 0.62, 1.7, 1.2, 0.40 if start != 17 else 0.52)
            if start in (9, 17):
                s.pad("choir", b, 4, ch[1:], 0.55, 1.9, 1.3, 0.5, kind="choir")
            if start == 9:                                                       # rocking arpeggio
                for k, o in enumerate((0, 1, 2, 3, 2, 1, 3, 2)):
                    s.note("ep", "epiano", b + k / 2, min(1.5, 4.3 - k / 2), ch[o], 0.44 if k == 0 else 0.33, leg=1.0)
            else:
                s.chord("ep", "epiano", b, 3.8, ch, 0.46, 0.055)
                if i % 2:
                    for k, o in ((1.5, 1), (2, 2), (2.5, 3), (3, 2)):
                        s.note("ep", "epiano", b + k, 1.5, ch[o], 0.32)
        for p, d, m, _ in seq(bass[start], 4):                                    # bass note with a soft sub underneath
            s.note("bass", "bass", s.b(start) + p, d, m, 0.52)
            s.pad("sub", s.b(start) + p, d, (m,), 0.5, 0.9, 0.7, 0.05)
    s.tune("vibes", "vibes", 9, """-:2 F#5:1 A5:1 | E5:3 -:1 | -:2 D5:1 F#5:1 | B4:3 -:1 | -:2 F#5:1 A5:1 | B5:2 A5:1 E5:1 | C#5:3 -:1 | D5:3 -:1""",
           0.50, leg=1.25, motor=3.4, depth=0.3)
    s.solo("ther", "theremin", 17, """D5:2 A4:1 B4:1 | F#5:2.5 E5:1.5 | D5:3 E5:1 | F#5:3 -:1 | A5:2 F#5:2 | E5:3 C#5:1 | A4:1 B4:1 E5:2 | D5:3 -:1""",
           0.60, port=0.085, vib=0.30)
    for bar, t in ((2, "-:2 A5:.5 E5:.5 D6:1"), (4, "-:2.5 F#5:.5 B5:1"), (6, "-:2 E5:.5 A5:1.5"), (8, "-:1.5 B4:.5 D5:.5 E5:.5 B5:1"),
                   (26, "-:2 A5:.5 E5:.5 D6:1"), (28, "-:2.5 F#5:.5 B5:1"), (30, "-:2 D5:.5 E5:.5 A5:1"), (32, "-:2 B4:.5 E5:1.5")):
        s.tune("box", "celesta", bar, t, 0.42, shape=0)
    s.tune("vibes", "vibes", 29, "F#5:3 E5:1 | D5:3 A4:1 | B4:4 | -:4", 0.40, leg=1.3, motor=3.4, depth=0.3)
    s.beatbox("kick", kick, range(17, 24), "x.......", 0.42, -4)
    s.beatbox("shaker", shaker, range(17, 24), "o.xo.ox.", 0.34, -7, pan=0.3)
    for bar in range(18, 25, 2):
        s.swell("brush", brush_swirl(s.t(2), 0.4, bar), s.b(bar, 1.5), -8)
    for bar in range(1, 33, 4):
        s.swell("sea", surf(s.t(15), bar), s.b(bar), -7, pan=0.3 if bar % 8 == 1 else -0.3)
    for bar, v_ in ((4, -9), (16, -9), (25, -7), (31, -10)):
        s.swell("sea", buoy("A4"), s.b(bar, 1), v_, pan=-0.4)
    return s.mix(spec(s, pad=dict(db=-6.5, hall=0.35), choir=dict(db=-10, hall=0.5), sub=dict(db=-10), ep=dict(db=-4.5, echo=0.12, hall=0.3),
                      vibes=dict(db=-3, echo=0.35, hall=0.45), box=dict(db=-7, echo=0.6, hall=0.5), ther=dict(db=-3.5, echo=0.25, hall=0.5),
                      bass=dict(db=-5), sea=dict(db=-5)), echo=(1.5, 0.45, 1900), hall="space", wobble=1.4, level=-19.9)


@track(90, 48, 4)
def drift_3(s):
    """Slightly groovy: barnacles shuffling on the hull. Swung sixteenths, upright bass, marimba riff."""
    sw = 0.17
    v = {"Em9": "G3 B3 D4 F#4", "A13": "G3 B3 C#4 F#4", "Dmaj9": "F#3 A3 C#4 E4", "D69": "F#3 A3 B3 E4", "Bm7": "F#3 A3 D4 E4",
         "Gmaj9": "F#3 A3 B3 D4", "F#m7": "E3 A3 C#4 E4", "A13s": "G3 B3 D4 F#4"}
    ca, cb = "Em9 A13 Dmaj9 Bm7 Em9 A13 D69 D69", "Gmaj9 F#m7 Em9 D69 Gmaj9 F#m7 Bm7 A13s"
    ba = """E2:.75 E2,:.25 -:.5 B2:.5 -:.5 D3:.5 B2:.5 G#2,:.5 | A2:.75 A2,:.25 -:.5 E2:.5 -:.5 G2:.5 E2:.5 C#2,:.5 |
            D2:.75 D2,:.25 -:.5 A2:.5 -:.5 F#2:.5 A2:.5 A#2,:.5 | B2:.75 B2,:.25 -:.5 F#2:.5 -:.5 A2:.5 F#2:.5 F2,:.5 |
            E2:.75 E2,:.25 -:.5 B2:.5 -:.5 D3:.5 B2:.5 G#2,:.5 | A2:.75 A2,:.25 -:.5 E2:.5 -:.5 G2:.5 E2:.5 C#2,:.5 |
            D2:.75 D2,:.25 -:.5 A2:.5 -:1 A2:.5 B2:.5 | D2:1.5 A2:.5 -:1 F#2:.5 F2,:.5"""
    bb = """G2:.75 G2,:.25 -:.5 D3:.5 -:.5 B2:.5 D3:.5 G2,:.5 | F#2:.75 F#2,:.25 -:.5 C#3:.5 -:.5 A2:.5 C#3:.5 F2,:.5 |
            E2:.75 E2,:.25 -:.5 B2:.5 -:.5 G2:.5 B2:.5 C#3,:.5 | D3:.75 D3,:.25 -:.5 A2:.5 -:.5 F#2:.5 D2:.5 F#2,:.5 |
            G2:.75 G2,:.25 -:.5 D3:.5 -:.5 B2:.5 D3:.5 G2,:.5 | F#2:.75 F#2,:.25 -:.5 C#3:.5 -:.5 A2:.5 C#3:.5 A#2,:.5 |
            B2:.75 B2,:.25 -:.5 F#2:.5 -:.5 D3:.5 B2:.5 A#2,:.5 | A2:1.5 E2:.5 -:1 F#2:.5 F2,:.5"""
    calm = "E2:3 B2:1 | A2:3 E2:1 | D2:3 A2:1 | B2:3 F#2:1 | E2:3 B2:1 | A2:3 E2:1 | D2:4 | D2:2 F#2:1.5 F2,:.5"
    for start, names, line_ in ((1, ca, calm), (9, ca, ba), (17, cb, bb), (25, ca, calm), (33, cb, bb), (41, ca, ba)):
        s.tune("bass", "bass", start, line_, 0.64, swing=sw, leg=0.9, shape=0.04)
        for i, nm in enumerate(names.split()):
            b, ch = s.b(start + i), notes(v[nm])
            s.pad("pad", b, 4, ch, 0.60 if start == 25 else 0.42, 0.9, 0.8, 0.34)
            if start in (1, 25):
                s.chord("ep", "epiano", b, 1.9, ch, 0.52, 0.018)
                s.chord("ep", "epiano", b + 2.5, 1.0, ch[1:], 0.38, 0.010)
            elif i % 2 == 0:
                s.chord("ep", "epiano", b, 1.2, ch, 0.52, 0.009)
                s.chord("ep", "epiano", b + 1.75 + sw / 4, 0.3, ch[1:], 0.40, 0.006)
                s.chord("ep", "epiano", b + 2.5, 1.1, ch, 0.44, 0.008)
            else:
                s.chord("ep", "epiano", b + 0.5, 0.35, ch[1:], 0.42, 0.006)
                s.chord("ep", "epiano", b + 1.5, 1.6, ch, 0.50, 0.009)
                s.chord("ep", "epiano", b + 3.75 + sw / 4, 0.25, ch[1:], 0.34, 0.006)
    riff = """-:.5 B4:.25 D5:.25 E5:.5 -:.25 D5:.25 -:.5 B4:.5 A4:.25 B4:.25 -:.5 | -:.5 B4:.25 D5:.25 E5:.5 -:.25 F#5:.25 -:.5 E5:.5 D5:.25 B4:.25 -:.5 |
              -:.5 A4:.25 B4:.25 E5:.5 -:.25 E5:.25 -:.5 F#5:.5 E5:.25 A4:.25 -:.5 | -:.5 F#5:.25 E5:.25 D5:.5 -:.25 B4:.25 -:.5 A4:.5 B4:.25 D5:.25 -:.5 |
              -:.5 B4:.25 D5:.25 E5:.5 -:.25 D5:.25 -:.5 B4:.5 A4:.25 B4:.25 -:.5 | -:.5 B4:.25 D5:.25 E5:.5 -:.25 F#5:.25 -:.5 E5:.5 D5:.25 B4:.25 -:.5 |
              -:.5 A4:.25 B4:.25 D5:.5 -:.25 E5:.25 -:.5 F#5:.5 A5:.25 F#5:.25 -:.5 | E5:.5 D5:.5 -:3"""
    s.tune("marimba", "marimba", 9, riff, 0.52, swing=sw)
    s.tune("marimba", "marimba", 41, riff, 0.48, swing=sw)
    s.tune("vibes", "vibes", 17, """-:.5 B4:.5 D5:.5 F#5:1.5 E5:.5 D5:.5 | E5:1 C#5:.5 A4:1.5 -:1 | -:.5 A4:.5 B4:.5 D5:1.5 B4:.5 A4:.5 | B4:1 A4:1 -:2 |
           -:.5 B4:.5 D5:.5 F#5:1.5 A5:.5 F#5:.5 | E5:1.5 F#5:.5 C#5:1 -:1 | D5:.5 E5:.5 F#5:1 E5:.5 D5:.5 B4:1 | E5:2.5 -:1.5""", 0.58, leg=1.05)
    s.solo("whistle", "whistle", 25, """-:4 | -:2 E5:.5 F#5:.5 A5:1 | F#5:2 E5:1 -:1 | D5:1 B4:1 -:2 | -:4 | -:2 F#5:.5 E5:.5 B4:1 | D5:2 A4:1 -:1 | -:4""",
           0.55, port=0.045, vib=0.18)
    s.tune("acc2", "melodica", 33, """D5:.75 A4:.25 B4:1 F#5:1.5 E5:.5 | C#5:.75 A4:.25 B4:1 E5:2 | D5:.75 A4:.25 B4:1 F#5:1 A5:1 | F#5:1.5 E5:.5 D5:1 -:1 |
           D5:.75 A4:.25 B4:1 F#5:1.5 E5:.5 | C#5:.75 A4:.25 B4:1 E5:1 F#5:1 | A5:1.5 F#5:.5 E5:1 D5:1 | E5:1.5 D5:.5 B4:1 -:1""", 0.58, swing=sw)
    s.tune("marimba", "marimba", 33, "-:3.5 A5,:.25 F#5,:.25 | -:4 | -:4 | -:3 A4,:.25 B4,:.25 D5,:.25 F#5,:.25 | -:4 | -:4 | -:4 | -:3 B4,:.25 D5,:.25 E5,:.25 B5,:.25", 0.45, swing=sw)
    s.tune("vibes", "vibes", 41, "-:4 | -:4 | -:4 | -:4 | -:4 | -:4 | -:2 A5,:1 F#5,:1 | E5,:3 -:1", 0.42, leg=1.2)
    groove = [b for b in range(9, 25)] + [b for b in range(33, 48)]
    s.beatbox("kick", kick, groove, "X......o ..x..... X......o ..x..o..", 0.56, 0, 0.25, sw)
    s.beatbox("brush", brush_tap, groove, "....x..o .o..x... ....x..o .o..x..o", 0.52, -2, 0.25, sw)
    s.beatbox("shaker", hat, groove, "x.o.x.o. x.o.x.oo", 0.40, -8, 0.25, sw, pan=0.25)
    s.beatbox("kick", kick, list(range(1, 9)) + list(range(25, 33)), "x....... ..o.....", 0.46, -2, 0.25, sw)
    s.beatbox("rim", rim, list(range(25, 33)) + list(range(5, 9)), "....x... ....x.o.", 0.42, -5, 0.25, sw, pan=-0.2)
    s.beatbox("shaker", shaker, list(range(3, 9)) + list(range(25, 33)), "o.x.o.x. o.x.o.xo", 0.38, -7, 0.25, sw, pan=0.3)
    for bar in (8, 24, 32, 40):
        s.beatbox("wood", woodblock, [bar], "........ ....x.ox", 0.42, -6, 0.25, sw, pan=0.4)
    s.swell("cym", cymbal(0.4, 5, 1.8, 0.8), s.b(16, 1.3), -9)
    s.swell("cym", cymbal(0.4, 6, 1.8, 0.8), s.b(32, 1.3), -9)
    return s.mix(spec(s, ep=dict(db=-4, eq=[("ls", 180, 0.7, -2), ("pk", 270, 0.8, -2), ("hs", 1000, 0.6, 8)]), bass=dict(db=-2.5), marimba=dict(db=-5), vibes=dict(db=-3.5), acc2=dict(db=-5), whistle=dict(db=-2, hall=0.35, echo=0.3),
                      pad=dict(db=-12.5), kick=dict(db=-3), brush=dict(db=-5)), level=-19.6)


@track(144, 32, 4)
def shower(s):
    """Meteor shower polka. The title motif, wound up and let go."""
    v = {"D": "F#3 A3 D4", "G": "G3 B3 D4", "A7": "G3 A3 C#4 E4", "Bm": "F#3 B3 D4", "Em": "G3 B3 E4", "Gm6": "G3 A#3 D4 E4", "D/F#": "F#3 A3 D4",
         "B7": "F#3 A3 B3 D#4", "E7": "E3 G#3 B3 D4"}
    root = {"D": ("D2", "A2"), "G": ("G2", "D3"), "A7": ("A2", "E2"), "Bm": ("B2", "F#2"), "Em": ("E2", "B2"), "Gm6": ("G2", "A#2"),
            "D/F#": ("F#2", "A2"), "B7": ("B2", "D#3"), "E7": ("E2", "G#2")}
    a = "D D G A7 D Bm Em/A7 D"
    for start, names in ((1, a), (9, a), (17, "G Gm6 D/F# B7 Em E7 A7 A7"), (25, a)):
        for i, nm in enumerate(names.split()):
            b = s.b(start + i)
            pair = nm.split("/") if nm == "Em/A7" else (nm, nm)
            for h, c in enumerate(pair):
                ch = notes(v[c])
                r0 = root[c][h if pair[0] == pair[1] else 0]
                if start + i == 24 and h == 1:
                    continue
                s.note("bass", "bass", b + 2 * h, 0.85, midi(r0), 0.72)
                s.note("tuba", "brass", b + 2 * h, 0.55, midi(r0), 0.46, kind="tuba")
                s.chord("acc", "accordion", b + 2 * h + 1, 0.40, ch, 0.50, 0.003, attack=0.02)
                if start > 1:
                    s.chord("ep", "epiano", b + 2 * h + 1, 0.45, ch, 0.44, 0.004)
                if start in (9, 25):
                    s.chord("acc", "accordion", b + 2 * h + 1.5, 0.28, ch, 0.34, 0.003, attack=0.02)
            s.pad("pad", b, 4, notes(v[pair[0]]), 0.45, 0.3, 0.4, 0.4)
    tune = """D5:.75 A4:.25 B4:.5 D5:.5 F#5!:1 E5:1 | D5:.5 E5:.5 F#5:.5 A5:.5 F#5:1 D5:1 | B4:.5 D5:.5 G5:.5 B5:.5 A5:1 G5:1 | E5:.5 F#5:.5 G5:.5 F#5:.5 E5:1 C#5:1 |
              D5:.75 A4:.25 B4:.5 D5:.5 F#5!:1 A5:1 | B5:.5 A5:.5 F#5:.5 E5:.5 D5:1 B4:1 | E5:.5 G5:.5 F#5:.5 E5:.5 C#5:.5 E5:.5 D5:.5 C#5:.5 | D5:1 F#5:.5 A5:.5 D6!:1 -:1"""
    s.tune("marimba", "marimba", 1, tune, 0.78)
    s.tune("marimba", "marimba", 9, tune, 0.72)
    s.tune("tune", "accordion", 9, tune, 0.62, leg=0.82, attack=0.02)
    s.tune("marimba", "marimba", 25, tune, 0.80)
    s.tune("tune", "accordion", 25, tune, 0.66, leg=0.82, attack=0.02)
    s.tune("box", "celesta", 25, tune, 0.40)
    # small answers falling out of the sky
    s.tune("box", "celesta", 1, "-:4 | -:4 | -:4 | -:2 A5:.5 G5:.5 E5:.5 C#5:.5 | -:4 | -:4 | -:4 | -:3 A5:.25 F#5:.25 D5:.5", 0.5)
    s.tune("box", "celesta", 9, "-:2 A5:1 F#5:1 | A5:2 -:2 | -:2 D6:1 B5:1 | A5:2 -:2 | -:2 A5:1 D6:1 | F#6:1 D6:1 -:2 | -:4 | -:3 A5:.25 F#5:.25 D5:.5", 0.46)
    # middle: long notes, then a dead stop and a wood block
    mid = """G5:1.5 F#5:.5 E5:1 D5:1 | E5:1.5 D5:.5 A#4:2 | F#5:1.5 D5:.5 A4:1 D5:1 | F#5:1 D#5:1 B4:2 | G5:1.5 F#5:.5 E5:1 B4:1 | G#4:1 B4:1 D5:1 E5:1 |
             C#5:1 E5:1 G5:1 E5:1 | A5!:1 A4:1 -:2"""
    s.tune("tune", "accordion", 17, mid, 0.70)
    s.tune("vibes", "vibes", 17, mid, 0.50)
    for i, t in enumerate(("B4 D5 G5 D5", "A#4 D5 E5 D5", "A4 D5 F#5 D5", "A4 B4 D#5 B4", "B4 E5 G5 E5", "G#4 B4 D5 B4", "G4 C#5 E5 C#5")):
        for k in range(8):
            s.note("marimba", "marimba", s.b(17 + i, k / 2), 0.4, midi(t.split()[k % 4]), 0.50 if k % 4 == 0 else 0.38, gain=-3)
    s.tune("horn", "brass", 25, "D4:2 A3:2 | B3:2 F#4:2 | E4:2 D4:2 | E4:4 | D4:2 A3:2 | B3:2 F#4:2 | G4:2 E4:2 | D4:3 -:1", 0.62, kind="trombone")
    for k, (bar, beat, land) in enumerate(((3, 2, "D5"), (7, 2, "C#5"), (12, 2, "A4"), (16, 1.5, "D5"), (18, 2, "A#4"), (22, 2, "B4"), (24, 0.6, "A4"), (27, 2, "D5"), (30, 2, "B4"), (32, 1.5, "D5"))):
        s.swell("fx", meteor(k, "A6" if k % 2 else "F#6", land), s.b(bar, beat), -2, pan=-0.6 if k % 2 else 0.6)
    full = [b for b in range(1, 33) if b != 24]
    s.beatbox("kick", kick, full, "x...x...", 0.62, 0)
    s.beatbox("brush", brush_tap, [b for b in full if b > 4], "..x...x. ..x...xo", 0.62, -1)
    s.beatbox("shaker", hat, full, "o.x.o.x. o.x.oox.", 0.42, -7, 0.25, 0.10, pan=0.3)
    s.beatbox("shaker", tambourine, [b for b in full if b > 8], "..x...x.", 0.50, -3, pan=-0.3)
    s.beatbox("wood", woodblock, list(range(1, 9)) + list(range(17, 24)), "x.xxx... x.xxx.x.", 0.46, -5, pan=0.45)
    s.hit("wood", woodblock, s.b(24, 2), 0.8, -1, pan=0.2, f=660.0)
    s.hit("wood", woodblock, s.b(24, 3), 0.9, 0, pan=-0.2)
    s.hit("kick", stomp, s.b(24, 0), 0.8)
    for bar in (9, 17, 25):
        s.swell("cym", cymbal(0.5, bar, 0.0, 0.5), s.b(bar), -4)
    s.swell("cym", cymbal(0.5, 9, 0.8, 0.35), s.b(24, 2), -5)
    return s.mix(spec(s, marimba=dict(db=-2.5, hall=0.15, room=0.2), tune=dict(db=-4.5, hall=0.2, room=0.2), acc=dict(db=-6.5, hall=0.12, room=0.2), tuba=dict(db=-7, room=0.2),
                      box=dict(db=-9, hall=0.35, echo=0.25), ep=dict(db=-10), horn=dict(db=-7), vibes=dict(db=-9), pad=dict(db=-16), kick=dict(db=-3.5), brush=dict(db=-4.5)),
                 echo=(0.75, 0.3, 2600), wobble=0.7, level=-18.7)


W = """F#4:2 B4:1 B4:2 C#5:1 D5!:2 C#5:1 B4:3 | F#5!:3 D5:2 B4:1 D5:6 | E5:2 C#5:1 A4:2 C#5:1 E5!:2 D5:1 C#5:3 | E5!:3 C#5:2 A4:1 C#5:6 |
       F#4:2 B4:1 B4:2 C#5:1 D5!:2 C#5:1 B4:3 | B5!:3 A5:2 F#5:1 G5:3 D5:3 | E5:2 D5:1 C#5:2 B4:1 A#4:2 B4:1 C#5:3 | B4!:6 -:6"""
W_LOW = """D4:2 F#4:1 F#4:2 A4:1 B4:2 A4:1 F#4:3 | D5:3 B4:2 F#4:1 B4:6 | C#5:2 A4:1 E4:2 A4:1 C#5:2 B4:1 A4:3 | C#5:3 A4:2 E4:1 A4:6 |
           D4:2 F#4:1 F#4:2 A4:1 B4:2 A4:1 F#4:3 | G5:3 F#5:2 D5:1 D5:3 B4:3 | G4:2 G4:1 E4:2 E4:1 F#4:2 F#4:1 A#4:3 | F#4:6 -:6"""


@track(120, 48, 4)
def whopper(s):
    """Boss shanty in B minor, twelve-eight. The chorus is the title theme with its sleeves rolled up."""
    u = 1 / 3
    v = {"Bm": "F#3 B3 D4", "A": "E3 A3 C#4", "G": "G3 B3 D4", "F#": "F#3 A#3 C#4", "Em": "G3 B3 E4", "D": "F#3 A3 D4", "F#m": "F#3 A3 C#4",
         "F#s": "F#3 B3 C#4", "A/B": "E3 A3 C#4", "G/B": "G3 B3 D4"}
    root = {"Bm": "B1 F#2", "A": "A1 E2", "G": "G1 D2", "F#": "F#1 C#2", "Em": "E2 B1", "D": "D2 A1", "F#m": "F#1 C#2", "F#s": "F#1 C#2", "A/B": "B1 B1", "G/B": "B1 B1"}
    wc = "Bm Bm A A Bm G Em/F# Bm"
    form = {1: "Bm A G F# Bm A G F#", 9: wc, 17: wc, 25: "G D Bm F#m G Bm Em F#", 33: "Bm Bm G/B A/B Em G F#s F#", 41: "Bm Bm A A Bm G Em/F# Bm/F#"}
    for start, names in form.items():
        for i, nm in enumerate(names.split()):
            bar, b = start + i, s.b(start + i)
            pair = nm.split("/") if nm in ("Em/F#", "Bm/F#") else (nm, nm)
            thin = 33 <= bar < 37
            for h, c in enumerate(pair):
                ch, (lo, hi) = notes(v[c]), root[c].split()
                for k in range(2):
                    q = b + 2 * h + k
                    m = midi(lo if k == 0 else hi)
                    if not thin or k == 0:
                        s.note("bass", "bass", q, 0.62, m + 12, 0.78)
                        s.note("bass", "bass", q + 2 * u, 0.30, m + 12, 0.56)
                    if start != 33:                                               # squeeze box on the lifted beats
                        s.chord("acc", "accordion", q + 2 * u, 0.28, ch, 0.44 if start < 9 else 0.50, 0.002, attack=0.018)
                s.pad("pad", b + 2 * h, 2, ch, 0.55, 0.25, 0.35, 0.45)
    # low brass: four bars that walk down to the dominant
    riff = """B2!:2 B2:1 B2:3 D3:2 C#3:1 B2:3 | A2!:2 A2:1 A2:3 C#3:2 B2:1 A2:3 | G2!:2 G2:1 G2:3 B2:2 A2:1 G2:3 | F#2!:3 F#2:3 A#2:3 C#3:3"""
    for bar in (1, 5):
        s.tune("low", "brass", bar, riff, 0.72, u, leg=0.86, kind="trombone", players=3)
        s.tune("low", "brass", bar, riff, 0.55, u, leg=0.86, shift=-12, kind="tuba")
    s.tune("tune", "accordion", 9, W, 0.70, u, leg=0.9, attack=0.022)
    s.tune("low", "brass", 9, """B2:6 -:6 | B2:6 F#2:6 | A2:6 -:6 | A2:6 E2:6 | B2:6 -:6 | G2:6 D3:6 | E2:6 F#2:6 | B2:3 F#2:3 B2:6""", 0.55, u, kind="trombone")
    s.tune("tune", "accordion", 17, W, 0.74, u, leg=0.9, attack=0.022)
    s.tune("acc2", "melodica", 17, W_LOW, 0.58, u, leg=0.9)
    s.tune("low", "brass", 17, """-:6 B2!:2 C#3:1 D3:3 | D3:6 -:6 | -:6 A2!:2 B2:1 C#3:3 | C#3:6 -:6 | -:6 B2!:2 C#3:1 D3:3 | G3:6 D3:6 | E3:3 G3:3 F#3:3 E3:3 | D3:3 C#3:3 B2:6""", 0.68, u, kind="trombone", players=3)
    s.tune("crew", "crew", 17, "B3:12 | D4:12 | C#4:12 | C#4:12 | B3:12 | B3:12 | B3:6 A#3:6 | B3:12", 0.55, u, vowels="oa")
    for bar in range(17, 24):
        ch = notes(v[wc.split()[bar - 17].split("/")[0]])
        for k in range(12):
            s.note("marimba", "marimba", s.b(bar, k * u), 0.3, ch[(0, 1, 2, 1, 2, 1)[k % 6]] + 12, 0.50 if k % 3 == 0 else 0.36)
    # chorus: hook, line and Saturn
    hook = """D5:5 A4:1 B4:6 | F#5!:9 E5:3 | D5:5 A4:1 B4:6 | A5!:9 F#5:3 | G5:5 F#5:1 E5:6 | F#5:5 D5:1 B4:6 | A4:3 B4:3 E5:6 | C#5!:6 A#4:3 F#4:3"""
    s.tune("lead", "brass", 25, hook, 0.74, u, shift=-12, kind="trombone", players=3)
    s.tune("lead", "brass", 25, hook, 0.60, u, kind="trumpet")
    s.tune("tune", "accordion", 25, hook, 0.66, u, gain=-2)
    s.tune("crew", "crew", 25, "D4:12 | D4:12 | D4:12 | C#4:12 | D4:12 | D4:12 | E4:12 | C#4:12", 0.62, u, vowels="oa")
    s.tune("crew", "crew", 25, "B3:12 | A3:12 | B3:12 | A3:12 | B3:12 | B3:12 | B3:12 | A#3:12", 0.62, u, vowels="oa")
    s.tune("low", "brass", 25, """G2:6 D3:6 | D3:6 A2:6 | B2:6 F#2:6 | F#2:6 C#3:6 | G2:6 B2:6 | B2:6 F#2:6 | E2:6 G2:6 | F#2:6 A#2:3 C#3:3""", 0.62, u, kind="tuba")
    # it dives: everyone holds their breath
    s.solo("ther", "theremin", 33, "B4:12 | _:6 C#5:3 D5:3 | D5:9 B4:3 | E5:12 | G5:9 E5:3 | D5:6 B4:6 | C#5:12 | _:6 F#5:6", 0.62, u, port=0.08, vib=0.38)
    for bar in range(33, 41):
        ch = notes(v[form[33].split()[bar - 33]])
        lvl = 0.30 + 0.035 * (bar - 33)
        for k in range(12):
            s.note("marimba", "marimba", s.b(bar, k * u), 0.3, ch[(0, 2, 1, 2, 0, 2)[k % 6]] + (12 if bar > 36 or k % 2 else 0), lvl * (1.2 if k % 3 == 0 else 0.9))
    s.tune("low", "brass", 33, "B2:12 | B2:9 D3:3 | B2:12 | B2:9 C#3:3 | E3:9 D3:3 | G3:6 D3:6 | F#3:12 | F#3:6 E3:3 C#3:3", 0.50, u, kind="trombone")
    # and up again, all hands
    s.tune("tune", "accordion", 41, W.replace("B4!:6 -:6", "B4!:6 A#4:3 C#5:3"), 0.78, u, leg=0.9, attack=0.022)
    s.tune("acc2", "melodica", 41, W_LOW.replace("F#4:6 -:6", "F#4:6 F#4:3 A#4:3"), 0.60, u, leg=0.9)
    s.tune("lead", "brass", 41, """D4:6 F#4:6 | F#4:9 D4:3 | E4:6 A3:6 | C#4:9 E4:3 | D4:6 F#4:6 | G4:9 D4:3 | E4:6 C#4:6 | D4:6 C#4:6""", 0.60, u, kind="trombone", players=3)
    s.tune("low", "brass", 41, """B2!:2 B2:1 B2:3 D3:2 C#3:1 B2:3 | B2!:2 B2:1 B2:3 F#2:6 | A2!:2 A2:1 A2:3 C#3:2 B2:1 A2:3 | A2!:2 A2:1 A2:3 E2:6 |
           B2!:2 B2:1 B2:3 D3:2 C#3:1 B2:3 | G2!:2 G2:1 G2:3 D3:6 | E2:3 G2:3 F#2:3 A#2:3 | B2:3 F#2:3 F#2:3 C#3:3""", 0.62, u, kind="tuba")
    s.tune("crew", "crew", 41, "B3:12 | D4:12 | C#4:12 | C#4:12 | B3:12 | D4:12 | B3:6 A#3:6 | B3:6 A#3:6", 0.60, u, vowels="oa")

    # the deck
    beat = [b for b in range(1, 49) if not 33 <= b < 37]
    s.beatbox("stomp", stomp, beat, "X..o..X..o..", 0.74, 0, u)
    s.beatbox("clap", clap, [b for b in beat if b > 8], "...x.....x..", 0.58, -4, u)
    s.beatbox("drum", frame_drum, beat, "x.ox.ox.oxxo", 0.60, -3, u)
    s.beatbox("shaker", tambourine, [b for b in beat if b > 4], "o.ox.oo.ox.o", 0.44, -5, u, pan=0.3)
    s.beatbox("drum", frame_drum, range(33, 37), "x....ox.....", 0.50, -4, u, f=74.0)
    s.beatbox("drum", frame_drum, range(39, 41), "xxxxxxXxxXxx", 0.58, -3, u, f=110.0)
    for bar, beat_, nm, v_ in ((1, 0, "B1", 0.8), (4, 2, "F#2", 0.6), (4, 3, "F#2", 0.7), (5, 0, "B1", 0.7), (8, 2, "F#2", 0.6), (8, 3, "F#2", 0.8), (9, 0, "B1", 0.8), (17, 0, "B1", 0.8),
                               (24, 2, "F#2", 0.6), (24, 3, "F#2", 0.7), (25, 0, "G2", 0.8), (28, 3, "F#2", 0.6), (32, 0, "F#2", 0.7), (32, 2, "F#2", 0.7), (32, 3, "F#2", 0.8), (33, 0, "B1", 0.8),
                               (35, 0, "B1", 0.6), (37, 0, "E2", 0.7), (38, 0, "G2", 0.7), (39, 0, "F#2", 0.7), (40, 0, "F#2", 0.7), (40, 2, "F#2", 0.8), (40, 3, "F#2", 0.9), (41, 0, "B1", 0.9)):
        s.swell("timp", timpani(midi(nm), v_), s.b(bar, beat_), -2 + 20 * np.log10(v_ / 0.8))
    for k in range(9):
        s.swell("timp", timpani(midi("F#2"), 0.5, k % 4), s.b(40, 1 + k * u), -13 + k)
    for bar in range(2, 9, 2):
        s.swell("crew", hey(bar), s.b(bar, 3), 3)
    for bar in (10, 12, 14, 16, 34, 36, 37, 38, 39, 40):
        s.swell("crew", hey(bar), s.b(bar, 3 if bar < 33 else 2), 2)
    for bar in (9, 17, 25, 41):
        s.swell("cym", cymbal(0.6, bar, 0.0, 0.8), s.b(bar), -2)
    for bar, beat_ in ((1, 0), (8, 3), (8, 3 + 2 * u), (24, 3), (24, 3 + 2 * u), (33, 0), (35, 0), (40, 3), (40, 3 + 2 * u)):
        s.swell("bell", buoy("F#5"), s.b(bar, beat_), 0, pan=0.35)                  # all hands
    s.swell("cym", cymbal(0.5, 40, 2.6, 0.4), s.b(39, 2.8), -3)
    s.swell("cym", cymbal(0.5, 24, 1.6, 0.3), s.b(24, 0.8), -5)
    return s.mix(spec(s, tune=dict(db=-1.5, hall=0.18, room=0.2), acc=dict(db=-8, room=0.25), acc2=dict(db=-8), low=dict(db=-5, hall=0.22, room=0.15), lead=dict(db=-4, hall=0.3),
                      crew=dict(db=-6.5, hall=0.35, room=0.2, eq=[("hp", 140, 0.6)]), bass=dict(db=-4), marimba=dict(db=-10, room=0.2), ther=dict(db=-4, hall=0.5, echo=0.2),
                      pad=dict(db=-14), stomp=dict(db=-2.5, room=0.3), clap=dict(db=-6, room=0.45), drum=dict(db=-4.5, room=0.25), shaker=dict(db=-9), timp=dict(db=-4.5, hall=0.3), cym=dict(db=-7)),
                 echo=(1.0, 0.3, 2200), wobble=0.6, level=-18.3)


@track(100, 30, 3)
def finale(s):
    """The title theme comes home. Ends on a real ending: flat six, flat seven, one."""
    v = {"D": "F#3 A3 D4 E4", "G": "G3 B3 D4 F#4", "D/F#": "F#3 A3 D4 F#4", "Asus": "E3 A3 D4 E4", "Bm7": "F#3 A3 B3 D4", "F#m7": "F#3 A3 C#4 E4", "Gm6": "G3 A#3 D4 E4",
         "D/A": "F#3 A3 D4 F#4", "A9s": "G3 B3 D4 E4", "Bm": "F#3 B3 D4 F#4", "C": "G3 C4 E4 G4", "A7": "G3 A3 C#4 E4", "Bb": "F3 A#3 D4 F4", "C6": "G3 C4 E4 G4", "D!": "F#3 A3 D4 F#4"}
    a2 = "D G Bm7 F#m7 Gm6 D/A A9s"
    chords = ("D G D/F# Asus " + a2 + " D Bm F#m7 C A7 " + a2 + " Bb C6 D! D! D! D!").split()
    bass = """D2:3 | G2:3 | F#2:3 | A2:3 | D2:2 A2:1 | G2:2 D3:1 | B2:2 F#2:1 | F#2:2 C#3:1 | G2:2 A#2:1 | A2:2 F#2:1 | A2:2 E2:1 | D2:2 C#3:1 |
              B2:2 F#2:1 | F#2:2 A2:1 | C3:2 G2:1 | A2:1 B2:1 C#3:1 | D3:2 A2:1 | G2:2 D3:1 | B2:2 F#2:1 | F#2:2 C#3:1 | G2:2 A#2:1 | A2:2 F#2:1 | A2:2 E2:1 |
              A#2:2 F2:1 | C3:2 G2:1 | D2:3 | _:3 | D2:3 | _:3 | -:3"""
    s.tune("bass", "bass", 1, bass, 0.70, leg=0.95)
    for i, nm in enumerate(chords):
        bar, b, ch = i + 1, s.b(i + 1), notes(v[nm])
        big = 5 <= bar <= 26
        if bar <= 26:
            s.pad("pad", b, 3 if bar < 26 else 9, ch, 0.62, 0.7, 0.9, 0.45 if big else 0.35)
        if bar < 5:
            for k, o in enumerate((0, 1, 2, 3, 2, 1)):
                s.note("ep", "epiano", b + k / 2, 1.2, ch[o], 0.46 if k == 0 else 0.36, leg=1.0)
        elif bar < 26:
            s.chord("ep", "epiano", b, 0.9, ch, 0.50, 0.006)
            s.chord("ep", "epiano", b + 1, 0.85, ch[1:], 0.52, 0.006)
            s.chord("ep", "epiano", b + 2, 0.8, ch[1:], 0.46, 0.006)
        elif bar == 26:
            s.chord("ep", "epiano", b, 7, ch, 0.60, 0.03)
    # alone
    s.tune("vibes", "vibes", 1, "D5:1.5 A4:.5 B4:1 | F#5:2 E5:1 | D5:1.5 A4:.5 B4:1 | E5:3", 0.60, leg=1.15)
    s.tune("box", "celesta", 1, "-:3 | -:3 | -:3 | -:1 A5:.5 B5:.5 E6:1", 0.40)
    # together: first the squeeze box and a horn ...
    climb = "B4:1 D5:.5 E5:.5 F#5:1 | A5!:2 F#5:1 | G5:1 E5:1 C5:1 | E5:1 C#5:1 A4:.5 C#5:.5"
    last = THEME_A2.rsplit("|", 1)[0] + "| D5!:3 | E5!:3 | F#5!:3 | _:3"
    s.tune("acc", "accordion", 5, THEME_A2, 0.56, gain=-1)
    s.tune("horn", "brass", 5, "A3:3 | B3:3 | D4:3 | C#4:3 | A#3:3 | A3:3 | G3:2 B3:1 | A3:3", 0.40, kind="horn")
    s.tune("acc2", "melodica", 9, " | ".join(HARMONY_A2.split("|")[4:]), 0.46)
    # ... then the crew and the trombones ...
    s.tune("acc", "accordion", 13, climb, 0.70)
    s.tune("lead", "brass", 13, climb, 0.60, kind="trombone", shift=-12, players=3, gain=-2)
    s.tune("acc2", "melodica", 13, "F#4:1 B4:1 D5:1 | F#5:2 C#5:1 | E5:1 C5:1 G4:1 | A4:2 E4:1", 0.52)
    s.tune("horn", "brass", 13, "D4:3 | C#4:3 | C4:3 | C#4:3", 0.55, kind="horn")
    s.tune("crew", "crew", 13, "D4:3 | F#4:3 | E4:3 | E4:3", 0.50, vowels="ou", gain=-1)
    s.tune("crew", "crew", 13, "B3:3 | C#4:3 | C4:3 | C#4:3", 0.50, vowels="ou", gain=-1)
    # ... then the whole harbour
    h_last = HARMONY_A2.rsplit("|", 1)[0] + "| A#4:3 | C5:3 | D5:3 | _:3"
    s.tune("acc", "accordion", 17, last, 0.80, gain=0.5)
    s.tune("lead", "brass", 17, last, 0.74, kind="trumpet", gain=1)
    s.tune("lead", "brass", 17, last, 0.76, kind="trombone", shift=-12, players=3, gain=1.5)
    s.tune("acc2", "melodica", 17, h_last, 0.62, gain=1)
    s.tune("vibes", "vibes", 17, last, 0.58, shift=12, leg=1.1)
    s.tune("horn", "brass", 17, "A3:3 | B3:3 | D4:3 | C#4:3 | A#3:3 | A3:3 | G3:2 B3:1 | F3:3 | G3:3 | A3:3 | _:3", 0.66, kind="horn", gain=2)
    top = "F#4:3 | F#4:3 | F#4:3 | E4:3 | D4:3 | D4:3 | E4:3 | D4:3 | E4:3 | F#4:3 | _:3"
    s.tune("crew", "crew", 17, top, 0.72, vowels="oa", gain=1.5)
    s.tune("crew", "crew", 17, "A3:3 | B3:3 | B3:3 | A3:3 | A#3:3 | A3:3 | B3:3 | A#3:3 | C4:3 | D4:3 | _:3", 0.72, vowels="oa", gain=1.5)
    # the deck
    s.beatbox("kick", kick, range(5, 13), "x.....", 0.50, -1)
    s.beatbox("kick", stomp, range(13, 24), "X.....", 0.66, 0)
    s.beatbox("brush", brush_tap, range(5, 13), "..x.xo ..x.x.", 0.42, -4)
    s.beatbox("brush", brush_tap, range(13, 24), "..x.xo ..x.xo", 0.58, -1)
    s.beatbox("shaker", tambourine, range(13, 24), "..x.x.", 0.46, -4, pan=0.3)
    s.beatbox("clap", clap, range(17, 24), "..x.x.", 0.46, -5)
    for bar, beat, nm, v_ in ((4, 2, "A2", 0.3), (5, 0, "D2", 0.45), (12, 0, "D2", 0.45), (12, 2, "D2", 0.45), (13, 0, "B1", 0.7), (16, 0, "A2", 0.6), (16, 1, "A2", 0.6), (16, 2, "A2", 0.8),
                              (17, 0, "D2", 0.9), (20, 0, "F#2", 0.6), (23, 0, "A2", 0.6), (23, 2, "A2", 0.8), (24, 0, "A#1", 0.9), (24, 2, "A#1", 0.6), (25, 0, "C2", 0.9), (25, 2, "C2", 0.7), (26, 0, "D2", 1.0)):
        s.swell("timp", timpani(midi(nm), v_), s.b(bar, beat), -1 + 20 * np.log10(v_ / 0.8))
    for k in range(14):                                                          # roll under the last chord
        s.swell("timp", timpani(midi("D2"), 0.4, k % 4), s.b(26, 1 + k * 0.25), -9 - k * 0.7)
    for bar, sw_, g in ((5, 2.2, -8), (13, 1.6, -6), (17, 2.2, -2), (26, 2.6, -2)):
        s.swell("cym", cymbal(0.5, bar, sw_, 1.3), s.beat_at(s.t(s.b(bar)) - sw_), g)
    for bar in (13, 24, 25):
        s.swell("cym", cymbal(0.6, bar, 0.0, 0.8), s.b(bar), -3)
    # bells over the last chord, then the music box remembers the whole tune after all
    for k, nm in enumerate(("D6", "A5", "F#5", "A5", "D6", "F#6", "D6", "A5")):
        s.note("box", "celesta", s.b(26, 0.5 + k * 0.5), 2, midi(nm), 0.50 - 0.02 * k)
    s.tune("box", "celesta", 29, "D5:1.5 A4:.5 B4:1 | D5:3", 0.52, shape=0)
    s.swell("sea", buoy("D5"), s.b(30, 0), -3)
    s.swell("sea", surf(6.5, 9), s.b(27, 1), -8)
    return s.mix(spec(s, acc=dict(db=-2), acc2=dict(db=-7.5), lead=dict(db=-4.5, hall=0.35), horn=dict(db=-9), crew=dict(db=-7, hall=0.45, eq=[("hp", 150, 0.6)]), vibes=dict(db=-4),
                      box=dict(db=-6, echo=0.35, hall=0.5), kick=dict(db=-4), timp=dict(db=-4.5, hall=0.35), cym=dict(db=-5), pad=dict(db=-10), sea=dict(db=-7, hall=0.4)), level=-18.5)


# ------------------------------------------------------------------ build

def new_song(name):
    fn, bars, bpm, beats = TRACKS[name]
    if name == "finale":                                                         # breathes: starts slowly, sails, slows into the last chord
        tempo = [(0, 88), (9, 90), (12, 102), (14, 106), (66, 106), (69, 92), (72, 90), (75, 80), (78, 84), (81, 84), (84, 80), (90, 66)]
        return Song(name, bpm, beats, bars, False, tempo, 2.5)
    return Song(name, bpm, beats, bars)


def build(name, balance=False):
    t = time.time()
    fn = TRACKS[name][0]
    s = new_song(name)
    s.balance = {} if balance else None
    x = fn(s)
    if s.loop:
        x = zero_start(x)
    write_wav(os.path.join(OUT, name + ".wav"), x, rng("dither", name))
    return "%-12s %6.2f s  %5.1f dB peak  %6.1f dB rms  (%.0f s to render)\n   parts, dB of the whole: %s" % (
        name, x.shape[1] / SR, 20 * np.log10(np.abs(x).max()), 20 * np.log10(rms(x)), time.time() - t, s.report)


def read_score(name):
    s = new_song(name)
    s.dry_run = True
    s.mix = lambda *a, **k: None
    TRACKS[name][0](s)
    return s


if __name__ == "__main__":
    a = sys.argv[1:]
    dry = "--lint" in a
    names = [x for x in a if not x.startswith("--")] or list(TRACKS)
    bad = [n for n in names if n not in TRACKS]
    if bad:
        sys.exit("unknown track: " + ", ".join(bad))
    if dry:
        for n in names:
            s = read_score(n)
            print(n, "%d notes" % len(s.log), *(lint(s) or ["no clashes"]), sep="\n   ")
    else:
        with ProcessPoolExecutor(min(4, len(names))) as ex:
            for text in ex.map(build, names, ["--balance" in a] * len(names)):
                print(text)
