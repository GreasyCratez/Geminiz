"""Geminiz's pages as stomp3d scenes. PHASE: the wide silver desk console with its ultramarine panel, a small pedal slab of ours
and the grey two-button foot box. DECK: a second panel of the same console. make_skin.py --scene exports them,
tools/stomp3d/bake.py bakes them into tools/chassis*/.  MIT, (c) 2026 GreasyCratez.
"""
import math
import os
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import gc_mark  # noqa: E402
import skin  # noqa: E402

FONT = os.path.join(HERE, "fonts", "Montserrat-SemiBold.ttf")
K = stomp3d.K

SILVER = (206, 206, 201)
ULTRA = (47, 46, 140)                  # the ultramarine panel, satin
INK = (232, 234, 240)                  # silver-white print on it
BLACK_INK = (20, 20, 22)               # print on bare silver
SUB = (17, 17, 24)                     # the black sub-panels
CASE_DARK = (34, 34, 40)

# ---- PHASE page ----------------------------------------------------------------------------------------------------
CASE = (14, 14, 992, 602)
PANEL = (30, 104, 960, 500)
DECK = (1026, 16, 238, 400)
FOOT = (1024, 430, 242, 184)

RATE1 = (110, 192)
RATE2 = (920, 192)
KNOB_R = 78                            # the small rate knobs
BIG = 90
DA, FA = (112, 366), (112, 516)
DB, FB = (917, 366), (917, 516)
WIN1, WIN2 = (214, 204), (822, 204)
WINA, WINB = 228, 803                  # x of the value windows beside the phasor knobs
SHAPE1, RATECTL, SHAPE2 = (282, 196), (434, 196), (754, 196)
SWEEPA = (360, 462)
BIN = (520, 494)
SYNC = (676, 356)
SWEEPB = (676, 512)
LED_A, LED_B = (404, 310), (584, 310)
POWER = (928, 56)
PEDAL = dict(cx=1090, y0=138, y1=306, w=86, h=44, wy=60)
ENV = (1204, 214)
STOMP_A, STOMP_B = (1084, 556), (1204, 556)

# ---- DECK page -----------------------------------------------------------------------------------------------------
DCASE = (14, 14, 1252, 602)
DPANEL = (30, 92, 1220, 512)
DCOL = [(40 + 302 * k, 100, 294, 496) for k in range(4)]
DY = (168, 286, 406, 524)
PIC = (954, 386, 278, 198)             # x, y, w, h of the picture

STYLES = {
    "grey": dict(shape="skirted", height=.34, cap=.62, drum=.78, skirt=(196, 194, 184), cap_color=(16, 16, 19), flutes=28, rough=.34, coat=.3),
}

# the maker's-name letters, ours: wide, thin, squared round
_GLYPHS = {
    "G": [[(1, .14), (.86, 0), (.14, 0), (0, .14), (0, .86), (.14, 1), (.86, 1), (1, .86), (1, .54), (.56, .54)]],
    "E": [[(1, 0), (.14, 0), (0, .14), (0, .86), (.14, 1), (1, 1)], [(0, .5), (.78, .5)]],
    "M": [[(0, 1), (0, .10), (.07, 0), (.14, .02), (.5, .62), (.86, .02), (.93, 0), (1, .10), (1, 1)]],
    "I": [[(.5, 0), (.5, 1)]],
    "N": [[(0, 1), (0, .08), (.08, 0), (.15, .03), (.85, .97), (.92, 1), (1, .92), (1, 0)]],
    "Z": [[(0, 0), (.90, 0), (1, .08), (.96, .15), (.04, .85), (0, .92), (.10, 1), (1, 1)]],
}


def title(pr, word, x, y, h, w, gap, weight, fill):
    d = pr.d
    x0 = x
    for ch in word:
        gw = w * (.12 if ch == "I" else 1.14 if ch == "M" else 1.0)
        for line in _GLYPHS[ch]:
            pts = [(x + (u - .5) * (w if ch == "I" else gw) + gw / 2, y + v * h) for u, v in line]
            d.line(pts, fill=fill, width=weight)
        x += gw + gap
    pr.note("%s wordmark" % word, (x0, y - weight / 2, x - gap, y + h + weight / 2), None, fill, wide=True)
    return x - gap


def _box(d, box, r=16, width=2.6, col=INK):
    x, y, w, h = box
    d.rounded_rectangle([x, y, x + w, y + h], radius=r, outline=col, width=width)


def _scale(pr, x, y, r, labels, size=17):
    """The knob's scale: a tick for every step, the figures that fit."""
    n = len(labels)
    for k, t in enumerate(labels):
        a = math.radians(-135 + 270 * k / (n - 1))
        sn, cs = math.sin(a), -math.cos(a)
        pr.d.line([(x + (r - 5) * sn, y + (r - 5) * cs), (x + (r + 1) * sn, y + (r + 1) * cs)], fill=INK, width=1.6)
        if t:
            pr.text((x + (r + 13) * sn, y + (r + 13) * cs), t, FONT, size, INK, track=0)


def _sine(d, x, y, w=24, h=12):
    d.line([(x - w / 2 + w * i / 24, y - h / 2 * math.sin(math.tau * i / 24)) for i in range(25)], fill=INK, width=2.2)


def _square(d, x, y, w=24, h=12):
    d.line([(x - w / 2, y + h / 2), (x - w / 4, y + h / 2), (x - w / 4, y - h / 2), (x + w / 4, y - h / 2), (x + w / 4, y + h / 2), (x + w / 2, y + h / 2)], fill=INK, width=2.2)


def _slabs_phase():
    silver = dict(finish="brushed", color=SILVER, finish_opts=dict(metal=.55, rough=.42))
    return [dict(id="panel", rect=list(PANEL), height=.625, color=ULTRA, finish="satin", radius=16, bevel=.008, ink_glow=.12),
            dict(id="case", rect=list(CASE), height=.60, radius=10, bevel=.05, screws=[[28, 30], [992, 30], [20, 320], [1000, 320]], ink_glow=.02, **silver),
            dict(id="deck", rect=list(DECK), height=.42, color=(38, 38, 96), finish="satin", radius=14, bevel=.05, ink_glow=.12),
            dict(id="foot", rect=list(FOOT), height=.52, color=(98, 100, 104), finish="powder", radius=10, bevel=.06,
                 screws=[[1038, 596], [1252, 596]], ink_glow=.06)]


def _phase(sc):
    pr, d = sc.print, sc.print.d
    # ---- the silver strip ------------------------------------------------------------------------------------------
    title(pr, "GEMINIZ", 66, 38, 46, 96, 42, 5.0, BLACK_INK)
    pr.text((928, 92), "POWER", FONT, 17, BLACK_INK, track=2.4)
    # ---- the top row -----------------------------------------------------------------------------------------------
    _box(d, (44, 112, 596, 142))
    _box(d, (650, 112, 328, 142))
    pr.text((206, 126), "SWEEP GENERATOR 1", FONT, 18, INK, track=1.6)
    pr.text((814, 126), "SWEEP GENERATOR 2", FONT, 18, INK, track=1.0)
    for (x, y) in (RATE1, RATE2):
        _scale(pr, x, y, 40, ["1", "2", "3", "", "", "", "", "8", "9", "10"], 17.6)
        pr.text((x, 240), "RATE", FONT, 17, INK, track=2.0)
    for x, y in (SHAPE1, SHAPE2):
        _sine(d, x, 150)
        _square(d, x, 241)
    pr.text((SHAPE1[0] + 66, 197), "SHAPE", FONT, 17, INK, track=1.0)
    pr.text((SHAPE2[0] - 66, 197), "SHAPE", FONT, 17, INK, track=1.0)
    pr.text((RATECTL[0], 147), "MAN", FONT, 17, INK, track=1.6)
    pr.text((RATECTL[0], 242), "PED", FONT, 17, INK, track=1.6)
    pr.text((530, 186), "RATE", FONT, 17, INK, track=1.6)
    pr.text((530, 208), "CONTROL", FONT, 17, INK, track=1.0)
    # ---- phasor A --------------------------------------------------------------------------------------------------
    _box(d, (44, 262, 384, 328))
    pr.text((150, 284), "PHASOR A", FONT, 21, INK, track=4.0)
    for (x, y), lab, scale in ((DA, "DEPTH", ["1", "2", "3", "4", "5", "6", "7", "8", "9", "10"]), (FA, "FEEDBACK", ["0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10"])):
        _scale(pr, x, y, 44, scale, 17.6)
        pr.text((WINA, y - 30), lab, FONT, 17, INK, track=.2)
    sx = SWEEPA[0]
    d.rounded_rectangle([sx - 54, 366, sx + 54, 580], radius=14, fill=SUB + (255,))
    pr.text((sx, 388), "GEN 1", FONT, 17, INK, track=1.6)
    pr.text((sx, 532), "PED", FONT, 17, INK, track=1.6)
    pr.text((sx, 562), "SWEEP", FONT, 18, INK, track=2.6)
    # ---- phasor B --------------------------------------------------------------------------------------------------
    _box(d, (440, 262, 538, 328))
    pr.text((878, 284), "PHASOR B", FONT, 21, INK, track=4.0)
    for (x, y), lab, scale in ((DB, "DEPTH", ["1", "2", "3", "4", "5", "6", "7", "8", "9", "10"]), (FB, "FEEDBACK", ["0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10"])):
        _scale(pr, x, y, 44, scale, 17.6)
        pr.text((WINB + 2, y - 30), lab, FONT, 17, INK, track=0)
    pr.mark(gc_mark, BIN[0], 344, 86, INK)                      # our mark where the coloured badge sits
    bx, by = BIN
    d.rounded_rectangle([bx - 74, 394, bx + 74, 580], radius=14, outline=SUB, width=3.4)
    pr.text((bx - 45, by - 46), "IN A", FONT, 17, INK, track=.4)
    pr.text((bx, by - 70), "OUT A", FONT, 17, INK, track=.4)
    pr.text((bx + 45, by - 46), "IN B", FONT, 17, INK, track=.4)
    pr.text((bx, 545), "PHASOR B", FONT, 17, INK, track=1.6)
    pr.text((bx, 567), "INPUT", FONT, 17, INK, track=2.6)
    sx = SYNC[0]
    d.rounded_rectangle([sx - 76, 298, sx + 72, 582], radius=14, fill=SUB + (255,))
    pr.text((sx, 312), "NORM", FONT, 17, INK, track=1.6)
    pr.text((sx, 399), "REV", FONT, 17, INK, track=1.6)
    pr.text((sx, 420), "SWEEP SYNC", FONT, 17, INK, track=1.0)
    pr.text((sx - 46, 472), "GEN 1", FONT, 17, INK, track=0)
    pr.text((sx, 448), "GEN 2", FONT, 17, INK, track=0)
    pr.text((sx + 46, 472), "PED", FONT, 17, INK, track=0)
    pr.text((sx, 562), "SWEEP", FONT, 18, INK, track=2.6)
    # ---- our pedal slab --------------------------------------------------------------------------------------------
    pr.text((PEDAL["cx"], 30), "PEDAL", FONT, 19, INK, track=3.0)
    for k in range(11):                                         # the treadle's travel marks
        y = PEDAL["y0"] + (PEDAL["y1"] - PEDAL["y0"]) * k / 10
        for side in (-1, 1):
            d.line([(PEDAL["cx"] + side * 50, y), (PEDAL["cx"] + side * (60 if k % 5 == 0 else 55), y)], fill=INK, width=1.6)
    pr.text((PEDAL["cx"], 98), "TOE", FONT, 17, (170, 176, 220), track=2.0)
    pr.text((PEDAL["cx"], 348), "HEEL", FONT, 17, (170, 176, 220), track=2.0)
    pr.text((ENV[0], ENV[1] - 80), "ENV TO", FONT, 17, INK, track=.4)
    pr.text((ENV[0], ENV[1] - 60), "PEDAL", FONT, 17, INK, track=.4)
    _scale(pr, ENV[0], ENV[1], 39, ["", "", "", "", "", ""])
    pr.text((1145, 388), "OURS", FONT, 17, (170, 176, 220), track=6.0)
    # ---- the foot box ----------------------------------------------------------------------------------------------
    d.rounded_rectangle([1036, 442, 1254, 494], radius=4, fill=(212, 212, 208, 255))
    pr.mark(gc_mark, 1074, 468, 62, BLACK_INK)
    title(pr, "GEMINIZ", 1114, 458, 20, 15, 5, 2.6, BLACK_INK)
    pr.text((STOMP_A[0], 512), "A", FONT, 24, (240, 240, 236), track=0)
    pr.text((STOMP_B[0], 512), "B", FONT, 24, (240, 240, 236), track=0)


def _slabs_deck():
    silver = dict(finish="brushed", color=SILVER, finish_opts=dict(metal=.55, rough=.42))
    return [dict(id="panel", rect=list(DPANEL), height=.625, color=ULTRA, finish="satin", radius=16, bevel=.008, ink_glow=.12),
            dict(id="case", rect=list(DCASE), height=.60, radius=10, bevel=.05, screws=[[28, 30], [1252, 30], [21, 320], [1259, 320]], ink_glow=.02, **silver)]


def _deck(sc, widgets):
    pr, d = sc.print, sc.print.d
    end = title(pr, "GEMINIZ", 62, 36, 40, 56, 20, 4.6, BLACK_INK)
    pr.text((end + 80, 56), "DECK", FONT, 28, BLACK_INK, track=10.0, wide=True)
    pr.text((1010, 56), "OUR CONTROLS", FONT, 20, BLACK_INK, track=4.0, wide=True)
    pr.mark(gc_mark, 1196, 54, 86, BLACK_INK)
    for k, box in enumerate(DCOL):
        _box(d, box)
    for w in widgets:
        if w["kind"] == "knob":
            pr.text((w["wx"], w["cy"] - 22), w["label"], FONT, 19, INK, track=1.2)
            _scale(pr, w["cx"], w["cy"], 41, ["", "", "", "", "", ""])
        elif w["kind"] == "button":
            pr.text((w["cx"], w["cy"] - 52), w["label"], FONT, 19, INK, track=1.6)
    x, y, w, h = PIC
    pr.text((x + w / 2, 369), "THE NOTCHES", FONT, 18, INK, track=2.0)
    sc.screen(x + w / 2, y + h / 2, w, h, (16, 16, 24), bezel=6, height=.04, rough=.4, radius=8)
    d.rounded_rectangle([x, y, x + w, y + h], radius=8, fill=(12, 12, 24, 255))


def build(page, widgets):
    phase = page == "phase"
    sc = stomp3d.Scene(slabs=_slabs_phase() if phase else _slabs_deck(), styles=STYLES,
                       camera=dict(zoom=.975, sy=-.006), key=.92)
    if phase:
        _phase(sc)
    else:
        _deck(sc, widgets)
    skin.scene(sc, widgets, FONT, window=(8, 9, 14), rim=(150, 150, 150), key=(30, 30, 40))
    for w in widgets:                                           # real rockers and chicken heads
        if w["kind"] == "rocker":
            sc.toggle(w["id"], w["cx"], w["cy"], (1, -1), 1.0, rockerv=[28, 62], color=list(w["color"]), patch=[56, 88, -6])
        elif w["kind"] == "power":
            sc.toggle(w["id"], w["cx"], w["cy"], (-1, 1), 1.0, rocker=[68, 32], colors=[[150, 22, 26], [112, 16, 20]], patch=[92, 58, -6])
    return sc
