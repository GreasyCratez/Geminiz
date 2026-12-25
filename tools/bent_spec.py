"""bent_spec.py - Geminiz's BENT page: what goes on the ultramarine board (drawn by tools/bent_board.py, the family's shared
board; this file only says what is on this plugin's board).

The board is the console's underside: two lamp housings, each with six photocells round one lamp, the two sweep
generators and the feedback wire. The bends:
  LAMP BLEED   light leaks from one housing to the other    -> each phasor's sound sweeps the other
  STUCK CELLS  two photocells taped over                    -> two stages stop moving, the notches split
  FLICKER      a dying lamp                                 -> the sweep twitches
  RIPPLE       mains hum on the lamp supply                 -> a 100 Hz warble
  SAG          a tired supply                               -> loud notes drag the lamps down
  OVERWIND     the feedback trimmer wound past its stop     -> it sings by itself
  WIRING       STOCK / CROSS / FLIP                         -> every other cell on the other lamp / feedback upside down
  BEND         the toggle that switches all of it in (down = the stock machine)
Ultramarine solder mask, a two-headed calf in the copper, REV GC-130.

Q-Links in COLUMNS (the house direction): the shared bent_board.py draws two rows of four panels, so this file
registers a two-column layout at run time (as other plugins of the family do); bent_board.py stays byte-identical.
"""
import math

from PIL import Image, ImageDraw

import bent_board as bb

# ---- ultramarine mask and the two-headed calf, registered at run time ----------------------------------------------
bb.MASKS["ultramarine"] = dict(sub=(16, 14, 66), pour=(38, 36, 128), hi=(50, 48, 150), hi2=(78, 76, 178), hatch=(72, 70, 172),
                               panel=(12, 10, 46), line=(208, 212, 232), dim=(180, 186, 220), edge=(10, 8, 40), bevel=(72, 68, 160))

_mascot = bb.mascot_mask


def _mascot_mask(kind, x, y, s=1.0):
    if kind != "calf2":
        return _mascot(kind, x, y, s)
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    at = lambda px, py: (bb.P(x + px * s), bb.P(y + py * s))  # noqa: E731
    poly = lambda pts, fill=255: d.polygon([at(*p) for p in pts], fill=fill)  # noqa: E731
    ell = lambda cx, cy, rx, ry, fill=255: d.ellipse([at(cx - rx, cy - ry), at(cx + rx, cy + ry)], fill=fill)  # noqa: E731
    line = lambda pts, w, fill=255: d.line([at(*p) for p in pts], fill=fill, width=bb.PW(w * s), joint="curve")  # noqa: E731
    # body, four knobbly legs, hooves, tail
    ell(100, 84, 50, 27)
    for lx, kx in ((66, 62), (82, 84), (118, 116), (134, 140)):
        line([(lx, 92), (kx, 112), (lx, 132)], 9)
        poly([(lx - 7, 129), (lx + 6, 129), (lx + 8, 139), (lx - 9, 139)])
    line(bb.bezier((148, 72), (178, 70), (162, 112), (180, 118), 24), 4)
    ell(182, 121, 6, 9)
    # two necks and two heads, looking apart
    for sx, hx, hy, face in ((1, 44, 34, -1), (1, 112, 24, 1)):
        line([(hx - face * 8 if face < 0 else hx - 12, hy + 12), (78 if face < 0 else 100, 76)], 22)
        ell(hx, hy, 19, 17)
        ell(hx + face * 17, hy + 8, 14, 10)                                   # muzzle
        poly([(hx - 12, hy - 12), (hx - 32, hy - 16), (hx - 18, hy - 2)])    # ears
        poly([(hx + 12, hy - 12), (hx + 32, hy - 16), (hx + 18, hy - 2)])
        for q in (-7, 7):                                                     # stubby horns
            line([(hx + q, hy - 14), (hx + q * 1.5, hy - 25)], 4)
        ell(hx + face * 3, hy - 3, 5, 5, 0)
        ell(hx + face * 4, hy - 3, 2.2, 2.2)
        ell(hx + face * 24, hy + 7, 2.2, 2.8, 0)
        line([(hx + face * 12, hy + 13), (hx + face * 24, hy + 13)], 1.8, 0)
    for cx, cy, rx, ry in ((88, 82, 14, 9), (124, 92, 10, 7), (112, 68, 8, 6)):   # patches
        ell(cx, cy, rx, ry, 0)
    return m, [], []


bb.mascot_mask = _mascot_mask

# ---- the two-column layout --------------------------------------------------------------------------------------
COL_X = (40, 962)                 # left / right column of panels
ROW_Y = (44, 186, 328, 470)       # the four panels of a column, top to bottom


def _slot_box(row, col):
    """row 0 = the left column (spec "top"), row 1 = the right column (spec "bottom"); col = place, top to bottom."""
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


_layout = bb.control_layout


def _control_layout(ctl, row, col):
    out = _layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":                                  # the shared board's 40 px segments: finger size
            wd.update(y=wd["y"] - 4, h=48)
    return out


bb.control_layout = _control_layout
bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts ----------------------------------------------------------------------------------------------------
LAMPS = ((470, 190), (810, 190))          # the two lamp housings
CHIPS = ((520, 400), (770, 400))          # the sweep generators


def parts(d, lyr):
    _ = lyr
    for n, (x, y) in enumerate(LAMPS):
        d.ellipse([bb.P(x - 84), bb.P(y - 84), bb.P(x + 84), bb.P(y + 84)], fill=(30, 30, 36), outline=(150, 150, 160), width=bb.PW(3))
        d.ellipse([bb.P(x - 30), bb.P(y - 30), bb.P(x + 30), bb.P(y + 30)], fill=(206, 150, 60))
        d.ellipse([bb.P(x - 17), bb.P(y - 17), bb.P(x + 17), bb.P(y + 17)], fill=(255, 232, 170))
        for k in range(6):
            a = math.radians(60 * k + 30 * n)
            bb.ldr(d, x + 58 * math.cos(a), y + 58 * math.sin(a), 13)
        bb.silk_text(d, (x, y + 102), "PHASOR %s  6 CELLS" % "AB"[n], 14, anchor="mm")
    for n, (x, y) in enumerate(CHIPS):
        bb.dip(d, x, y, 8, 84, 36, ("SWEEP %d" % (n + 1),))
        bb.electrolytic(d, x - 76, y - 2, 15, "22u")
        bb.trimpot(d, x + 58, y - 14, 26, 40 + 70 * n)
    bb.film_box(d, 610, 268, 62, 24, "47n")
    bb.film_box(d, 610, 302, 62, 24, "47n")
    bb.resistor(d, 372, 452, 492)
    bb.resistor(d, 832, 912, 492)
    bb.silk_text(d, (640, 222), "FEEDBACK", 13, anchor="mm")


SPEC = dict(
    mask="ultramarine",
    title="GEMINIZ",
    rev="REV GC-130",
    mascot=("calf2", 560, 420, 0.80),
    seed=47,
    top=[
        dict(kind="knob", param="Lamp Bleed", name="Lamp Bleed", pad_dx=LPAD, to=(386, 190),
             path=bb.route_hv(lpad(0), (386, 190))),
        dict(kind="knob", param="Stuck Cells", name="Stuck Cells", pad_dx=LPAD, to=(412, 240),
             path=[lpad(1), (366, lpad(1)[1]), (366, 240), (412, 240)]),
        dict(kind="knob", param="Flicker", name="Flicker", pad_dx=LPAD, to=(440, 190),
             path=[lpad(2), (344, lpad(2)[1]), (344, 300), (440, 300), (440, 214)]),
        dict(kind="knob", param="Ripple", name="Ripple", pad_dx=LPAD, to=(372, 492),
             path=[lpad(3), (346, lpad(3)[1] - 14), (346, 492), (372, 492)]),
    ],
    bottom=[
        dict(kind="knob", param="Sag", name="Sag", pad_dx=RPAD, to=(894, 190),
             path=[rpad(0), (930, rpad(0)[1]), (918, 90), (900, 190), (894, 190)]),
        dict(kind="knob", param="Overwind", name="Overwind", pad_dx=RPAD, to=(680, 268),
             path=[rpad(1), (926, rpad(1)[1]), (910, 318), (690, 318), (690, 268), (672, 268)]),
        dict(kind="seg", param="Wiring", name="Wiring", options=["STOCK", "CROSS", "FLIP"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(528, 190), (600, 190), (600, 268)],
        [(752, 190), (690, 190), (690, 302), (672, 302)],
        [(470, 274), (470, 360), (520, 382)],
        [(810, 274), (810, 360), (770, 382)],
    ],
    parts=parts,
    tape=[(640, 108, 66, 18, 4, 5), (738, 232, 56, 16, -8, 9)],
    wires=[
        ((520, 152), (600, 60), (700, 60), (760, 156), (240, 200, 40)),       # the light leaking across
        ((492, 244), (560, 266), (720, 266), (786, 244), (236, 236, 236)),    # crossed cells
        ((446, 492), (470, 434), (520, 478), (546, 426), (60, 160, 236)),     # hum
    ],
    leads=[((575, 396), (660, 286), 320, 110, (220, 40, 40), 60)],
    glue=[(826, 338, 18, 11)],
    kapton=[(470, 136, 44, 16, -8, 21)],
    sticker=(868, 530),
    notes=[
        (560, 42, "let the light in", 19, -3),
        (368, 88, "tape 2 cells", 19, 4),
        (850, 344, "too far!", 20, 7),
        (392, 522, "hmmmm", 20, -5),
        (734, 468, "moo moo", 22, -5),
    ],
    arrows=[],
    skulls=[(352, 60, 10)],
    stars=[(930, 340), (400, 604), (352, 372)],
    tag=(446, 560),
    legend=(590, 564),
)

PRODUCT = "Geminiz"
TABS = ["PHASE", "DECK", "BENT"]
ACTIVE = 2
DEMO = {"Lamp Bleed": (0.45, "45 %"), "Stuck Cells": (0.3, "30 %"), "Flicker": (0.6, "60 %"), "Ripple": (0.0, "Off"),
        "Sag": (0.35, "35 %"), "Overwind": (0.5, "50 %"), "Wiring": (1, ""), "Bend": (1, "")}
