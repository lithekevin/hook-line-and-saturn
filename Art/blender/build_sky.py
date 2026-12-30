"""Builds everything that floats in the sky: 33 species (sky_<id>) and the Whoppers (whopper_<id>).

blender --background --factory-startup --python build_sky.py -- [words]
    no words            build all meshes
    sky_duck duck ...   build only these (the prefix may be left out)
    rock ice ...        build a whole class: rock ice metal crystal life weird whopper
    sheet:<class>       contact sheet Art/previews/sky_<class>.png   (sheet:<class>:back, :top, :front for other views)
    look:<a>,<b>[:view] sheet of a few models, bigger, as Art/previews/sky_look.png
    thumbs[:i/n]        icons of all models, or the i-th of n parts so that several Blenders can share the work
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import kit
import sky_common
from sky_common import BUILD

CLASSES = {
    "rock": ["petrock", "potato", "snowman", "moonlet", "rogue"],
    "ice": ["hailstone", "snowball", "iceberg", "frostmoon", "icegiant"],
    "metal": ["satellite", "fridge", "roadster", "booster", "station", "ironmoon", "dyson"],
    "crystal": ["geode", "prism", "diamond", "glassmoon", "gemplanet"],
    "life": ["jelly", "manta", "whale", "tardigrade", "turtle"],
    "weird": ["boot", "teapot", "piano", "duck", "slab", "disco"],
    "whopper": ["halley", "ceres", "pluto", "mars", "saturn", "saturn_ring"],
}
VIEWS = {"": (1.0, -0.62, 0.55), "back": (-0.8, 0.75, 0.35), "top": (0.45, -0.3, 1.0), "front": (1.0, 0.0, 0.12),
         "left": (0.75, 0.9, 0.25), "low": (0.8, -0.5, -0.6), "side": (0.0, -1.0, 0.15)}

for mod in ("sky_rock", "sky_ice", "sky_metal", "sky_crystal", "sky_life", "sky_weird", "sky_whopper"):
    if os.path.exists(os.path.join(os.path.dirname(os.path.abspath(__file__)), mod + ".py")):
        __import__(mod)


def full(word):
    """Mesh name for an id, with or without its prefix."""
    for name in (word, "sky_" + word, "whopper_" + word):
        if name in BUILD:
            return name
    raise SystemExit("unknown model: " + word)


def of_class(c):
    return [("whopper_" if c == "whopper" else "sky_") + i for i in CLASSES[c]]


def item(name):
    if name == "whopper_saturn":
        return (name, [("whopper_saturn", (0, 0, 0)), ("whopper_saturn_ring", (0, 0, 0))])
    return (name, [(name, (0, 0, 0))])


def main():
    words = kit.args()
    jobs = [w for w in words if w.split(":")[0] in ("sheet", "look", "thumbs")]
    names = []
    for w in words:
        if w not in jobs:
            names += [n for n in of_class(w) if n in BUILD] if w in CLASSES else [full(w)]
    if not words:
        names = list(BUILD)
    for n in names:
        t = time.time()
        BUILD[n]()
        if time.time() - t > 3:
            print("     %s took %.1f s" % (n, time.time() - t))

    for job in jobs:
        part = job.split(":")
        if part[0] == "sheet":
            c, view = part[1], part[2] if len(part) > 2 else ""
            items = [item(n) for n in of_class(c) if n != "whopper_saturn_ring"]
            kit.sheet("sky_%s%s.png" % (c, "_" + view if view else ""), items, cols=3 if len(items) <= 6 else 4, cell=460,
                      view=VIEWS[view])
        elif part[0] == "look":
            view = part[2] if len(part) > 2 else ""
            items = [item(full(n)) for n in part[1].split(",")]
            kit.sheet("sky_look%s.png" % ("_" + view if view else ""), items, cols=min(3, len(items)), cell=620 if len(items) < 5 else 460,
                      view=VIEWS[view])
        elif part[0] == "thumbs":
            icons = [n for c in CLASSES for n in of_class(c) if n != "whopper_saturn_ring"]
            if len(part) > 1:
                i, n = (int(v) for v in part[1].split("/"))
                icons = icons[i::n]
            for n in icons:
                kit.thumb(n, item(n)[1], 256)


main()
