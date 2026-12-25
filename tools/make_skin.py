#!/usr/bin/env python3
"""Geminiz skin: writes Plugin Skins (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

  PHASE  the console, our pedal slab and the foot box. Four Q-Link columns.
  DECK   time, sweep and sound of ours. Four columns.
  BENT   the circuit-bent board (tools/bent_board.py + tools/bent_spec.py), two columns.

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--scene <dir> [--page deck]]
MIT, (c) 2026 GreasyCratez.
"""
import argparse
import json
import math
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import Obj, obj, dump_json, entry, component_definition, button_data, knob_overlay_data, overlay_component  # noqa: E402
import bent_board  # noqa: E402
import bent_spec   # noqa: E402
import face3d as F  # noqa: E402
import stomp3d     # noqa: E402
import skin        # noqa: E402

FONT_VALUE = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
VALUE_COL = (222, 232, 255)
BGC = "ff101018"
R = "%d %d %d %d"

DIVS = ["8 Bars", "4 Bars", "2 Bars", "1/1", "1/2", "1/4D", "1/4", "1/4T", "1/8D", "1/8", "1/8T", "1/16", "1/32"]
LOCKS = ["Off", "1:4", "1:3", "1:2", "2:3", "1:1", "3:2", "2:1", "3:1", "4:1"]
PARAMS = ["Level", "Rate 1", "Rate Control", "Shape 1", "Shape 2", "Rate 2", "Depth A", "Feedback A", "Sweep A", "B Input", "Sweep Sync", "Sweep B",
          "Depth B", "Feedback B", "Phasor A", "Phasor B", "Engage", "Pedal", "Sync 1", "Division 1", "Sync 2", "Division 2", "Gen 2 Lock", "Mix", "Width",
          "Center", "Drive", "Lamp Speed", "Env to Pedal", "Tone", "Lamp Bleed", "Stuck Cells", "Flicker", "Ripple", "Sag", "Overwind", "Wiring", "Bend"]
P = {n: i for i, n in enumerate(PARAMS)}
CHOICES = {"Rate Control": ["MAN", "PED"], "Shape 1": ["SINE", "SQUARE"], "Shape 2": ["SINE", "SQUARE"], "Sweep A": ["GEN 1", "PED"],
           "B Input": ["IN A", "OUT A", "IN B"], "Sweep Sync": ["NORM", "REV"], "Sweep B": ["GEN 1", "GEN 2", "PED"],
           "Division 1": DIVS, "Division 2": DIVS, "Gen 2 Lock": LOCKS, "Wiring": ["STOCK", "CROSS", "FLIP"]}
BOOLS = ["Phasor A", "Phasor B", "Engage", "Sync 1", "Sync 2", "Bend"]
ROCKERS = {"Rate Control": (112, 160, 196), "Shape 1": (150, 128, 62), "Shape 2": (150, 128, 62), "Sweep A": (108, 158, 194), "Sweep Sync": (172, 34, 32)}
CHICKENS = {"B Input": F.BIN, "Sweep B": F.SWEEPB}
COLUMNS = {
    "PHASE": [["Rate 1", "Depth A", "Feedback A", "Shape 1"], ["Rate 2", "Depth B", "Feedback B", "Shape 2"],
              ["B Input", "Sweep B", "Sweep Sync", "Sweep A"], ["Pedal", "Env to Pedal", "Phasor A", "Phasor B"]],
    "DECK": [["Sync 1", "Division 1", "Sync 2", "Division 2"], ["Gen 2 Lock", "Rate Control", "Lamp Speed", "Center"],
             ["Mix", "Width", "Drive", "Tone"], ["Level", "Engage"]],
}
PAGES = ["PHASE", "DECK"]
DEMO = {"Level": 24 / 36, "Rate 1": 2.6 / 9, "Rate 2": 3.6 / 9, "Depth A": 7 / 9, "Feedback A": .4, "Depth B": 6 / 9, "Feedback B": .5, "Sweep B": .5,
        "Phasor A": 1, "Phasor B": 1, "Engage": 1, "Pedal": .5, "Division 1": 3 / 12, "Division 2": 4 / 12, "Mix": 1, "Width": 1, "Center": .5,
        "Lamp Speed": .65, "Tone": .5, "Env to Pedal": 0, "Drive": 0, "Gen 2 Lock": 0}
DEMO_TEXT = {"Level": "+0.0 dB", "Rate 1": "0.45 Hz", "Rate 2": "0.77 Hz", "Depth A": "8.0", "Feedback A": "4.0", "Depth B": "7.0", "Feedback B": "5.0",
             "Env to Pedal": "Off", "Division 1": "1/1", "Division 2": "1/2", "Gen 2 Lock": "Off", "Lamp Speed": "65 %", "Center": "Stock", "Mix": "100 %",
             "Width": "100 %", "Drive": "Off", "Tone": "Flat", "Pedal": "50 %"}


def H(name):
    return "Parameter %d" % P[name]


def font(size):
    return ImageFont.truetype(FONT_VALUE, size)


def knob(p, cx, cy, size=F.BIG, wx=None, wy=None, ww=84, label=None):
    return dict(kind="knob", param=p, cx=cx, cy=cy, size=size, style="grey", wx=wx if wx is not None else cx, wy=wy, ww=ww, wh=30, label=label or p.upper())


def widgets(page):
    wg = []
    if page == "PHASE":
        wg += [knob("Rate 1", *F.RATE1, size=F.KNOB_R, wx=F.WIN1[0], wy=F.WIN1[1], ww=80), knob("Rate 2", *F.RATE2, size=F.KNOB_R, wx=F.WIN2[0], wy=F.WIN2[1], ww=80),
               knob("Depth A", *F.DA, wx=F.WINA, wy=F.DA[1] + 4, ww=76), knob("Feedback A", *F.FA, wx=F.WINA, wy=F.FA[1] + 4, ww=76),
               knob("Depth B", *F.DB, wx=F.WINB, wy=F.DB[1] + 4, ww=76), knob("Feedback B", *F.FB, wx=F.WINB, wy=F.FB[1] + 4, ww=76),
               knob("Env to Pedal", *F.ENV, size=F.KNOB_R, wx=F.ENV[0], wy=F.ENV[1] + 72)]
        for p, (x, y) in (("Shape 1", F.SHAPE1), ("Rate Control", F.RATECTL), ("Shape 2", F.SHAPE2), ("Sweep A", F.SWEEPA), ("Sweep Sync", F.SYNC)):
            wg.append(dict(kind="rocker", param=p, id=p.lower().replace(" ", "_"), cx=x, cy=y, color=ROCKERS[p]))
        for p, (x, y) in CHICKENS.items():
            wg.append(dict(kind="lever", param=p, id=p.lower().replace(" ", "_"), cx=x, cy=y, pos=(-60, 0, 60), hw=dict(chicken=35, patch=[84, 92, -4])))
        wg.append(dict(kind="power", param="Engage", id="power", cx=F.POWER[0], cy=F.POWER[1]))
        for p, (x, y) in (("Phasor A", F.LED_A), ("Phasor B", F.LED_B)):
            wg.append(dict(kind="led", param=p, cx=x, cy=y, r=8, colors=[(255, 52, 40)], off=(70, 14, 16), frames=2, strip="lamp_%s.png" % p[-1].lower()))
        q = F.PEDAL
        wg.append(dict(kind="fader", param="Pedal", cx=q["cx"], y0=q["y0"], y1=q["y1"], w=q["w"], h=q["h"], color=(30, 30, 33), line=(214, 214, 208),
                       wy=q["wy"], ww=84, wh=30))
        for p, (x, y) in (("Phasor A", F.STOMP_A), ("Phasor B", F.STOMP_B)):
            wg.append(dict(kind="stomp", param=p, id="stomp " + p[-1], cx=x, cy=y, size=62))
    else:
        for c, names in enumerate(COLUMNS["DECK"]):
            bx, _, bw, _ = F.DCOL[c]
            for r, p in enumerate(names):
                y = F.DY[r]
                if p in ("Sync 1", "Sync 2", "Rate Control", "Engage"):
                    off, on = {"Rate Control": ("MAN", "PED"), "Engage": ("OFF", "ON")}.get(p, ("FREE", "SYNC"))
                    wg.append(dict(kind="button", param=p, label=p.upper() if p != "Engage" else "POWER", cx=bx + bw / 2, cy=y + 14, w=176, h=54,
                                   lines=[off], text_on=on, sizes=[22], lit=(120, 150, 255), pure=1.2, glow=.35, ink=(236, 238, 246), ink_on=(10, 10, 30),
                                   off="key_%s_off.png" % p.lower().replace(" ", "_"), on="key_%s_on.png" % p.lower().replace(" ", "_"), pad=12, pad_y=14))
                else:
                    wg.append(knob(p, bx + 62, y + 6, size=F.KNOB_R, wx=bx + 196, wy=y + 16, ww=132, label={"Env to Pedal": "ENV"}.get(p, p.upper())))
    return wg


# ------------------------------------------------------------------------------------------------------------------
def notch_strip(box):
    """The DECK picture, three frames by B Input: what the two combs do. Curves computed from the all-pass law."""
    x, y, w, h = box
    S = 3
    frames = Image.new("RGBA", (w, h * 3), (0, 0, 0, 0))
    ft = ImageFont.truetype(FONT_VALUE, 19 * S)
    a_col, b_col = (206, 214, 255, 255), (255, 176, 96, 255)

    def mag(f, f0):
        ph = -6 * 2 * math.atan(f / f0)
        return abs(complex(1 + math.cos(ph), math.sin(ph))) / 2

    for k in range(3):
        im = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)

        def curve(fn, col, top, bot):
            pts = []
            for i in range(0, w - 16):
                f = 40 * (12000 / 40) ** (i / (w - 17))
                db = max(-30.0, 20 * math.log10(fn(f) + 1e-6))
                pts.append(((8 + i) * S, (top - db / 30 * (bot - top)) * S))
            d.line(pts, fill=col, width=int(2.4 * S), joint="curve")

        def word(t, yy, col):
            d.text((w * S / 2, yy * S), t, font=ft, fill=col, anchor="mm")

        if k == 0:
            word("A  LEFT", 16, a_col)
            curve(lambda f: mag(f, 330), a_col, 32, 88)
            word("B  RIGHT", 116, b_col)
            curve(lambda f: mag(f, 900), b_col, 132, 188)
        elif k == 1:
            word("A INTO B: 12 STAGES", 20, a_col)
            curve(lambda f: mag(f, 330) * mag(f, 900), (240, 240, 250, 255), 46, 170)
            word("both sides", 190, (150, 160, 200, 255))
        else:
            word("LEFT IN, THROUGH A", 16, a_col)
            curve(lambda f: mag(f, 330), a_col, 32, 88)
            word("RIGHT IN, THROUGH B", 116, b_col)
            curve(lambda f: mag(f, 900), b_col, 132, 188)
        frames.paste(im.resize((w, h), Image.LANCZOS), (0, h * k))
    return frames


class Page:
    def __init__(self, name):
        self.name, self.key = name, name.lower()
        self.ch = stomp3d.Chassis(os.path.join(HERE, "chassis" + ("" if name == "PHASE" else "_" + self.key)))
        self.face = skin.place(self.ch, widgets(name))
        self.extra = []
        for w in self.face:
            if w["kind"] in ("rocker", "power"):
                w["film"], w["frames"], w["box"] = self.ch.patch("tog", w["id"])
                w["strip"] = "tog_%s.png" % w["id"]
        if name == "DECK":
            x, y, a, b = F.PIC
            self.extra.append(dict(param="B Input", box=self.ch.rect(x + 4, y + 4, a - 8, b - 8), strip="notches.png", frames=3))
        self.rects = [frame_rect(self, c) for c in COLUMNS[name]]


PHASE_EDGES = [(None, None, None, 557), (None, None, None, 557), (299, 250, 750, 576), (None, None, None, None)]
DECK_TOP = 116


def frame_rect(pg, col):
    """The column's controls as the MPC boxes them, the same small gap on every side. The PHASE page's third column
    also takes in the two lamps, which lie inside its area."""
    k = COLUMNS[pg.name].index(col)
    pid = {H(p) for p in col}
    boxes = []
    for ch in page_children(pg):
        d = json.loads(dump_json(ch))
        lamp = d["componentData"]["name"].endswith(" led")
        mine = any(m["value"] in pid for m in d["handle remapping"]["map"])
        if (mine and not lamp) or (lamp and pg.name == "PHASE" and "B Input" in col):
            x, y, w, h = map(int, d["bounds"]["bounds"].split())
            boxes.append((x, y, x + w, y + h))
    g = 5
    x0, y0 = min(b[0] for b in boxes) - g, min(b[1] for b in boxes) - g
    x1, y1 = max(b[2] for b in boxes) + g, max(b[3] for b in boxes) + g
    x0, y0, x1, y1 = max(0, x0), max(0, y0), min(1280, x1), min(628, y1)
    if pg.name == "PHASE":                  # opened out where the plain box would run through a word
        x0, y0, x1, y1 = [a if o is None else o for a, o in zip((x0, y0, x1, y1), PHASE_EDGES[k])]
    else:                                   # DECK: four columns in line, clear of the button names above them
        x0, x1, y0, y1 = x0 - 1, x1 + 1, DECK_TOP, (345 if k == 3 else 573)
    return "%d %d %d %d" % (x0, y0, x1 - x0, y1 - y0)


def page_children(pg):
    children = []
    for w in pg.extra:
        children.append(entry(w["param"] + " picture", "Image", film(w["strip"], w["frames"]), R % tuple(w["box"]), "No", "Hide", "Always", remap=[("Data", H(w["param"]))]))
    order = {"led": 0, "knob": 1, "fader": 1, "lever": 2, "rocker": 2, "power": 2, "button": 3, "stomp": 3}
    for w in sorted(pg.face, key=lambda q: order[q["kind"]]):
        p, remap = w["param"], [("Data", H(w["param"]))]
        if w["kind"] in ("rocker", "power"):
            x, y, bw, bh = w["box"]
            children.append(entry(p + " picture", "Image", film(w["strip"], w["frames"]), R % (x, y, bw, bh), "No", "Hide", "Always", remap=remap))
            children.append(entry(p + " touch", "Button", button_data("clear.png", "clear.png", 1, 1), R % (x, y, bw, bh), "No", "Hide", "Always", remap=remap))
        else:
            children.append(skin.entry_for(w, H, remap))
    return children


def film(image, frames):
    return obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", image), ("numFrames", frames), ("handleName", "Data"))


def build_tui(pages):
    defs = []
    for pg in pages:
        defs += list(skin.defs(pg.face, VALUE_COL, 24.0).items())
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), BGC)))
    defs.append(("menu overlay", overlay_component("KnobOverlay", knob_overlay_data(False), BGC)))
    tabs = []
    for k, pg in enumerate(pages):
        tabs.append(obj(("version", 1), ("tabName", pg.name), ("fnKeyIndex", k), ("fnKeySubIndex", 0),
                        ("componentDefinition", component_definition([], page_children(pg), BGC, bg_image="bg_%s.png" % pg.key)), ("qlinkBoundsData", pg.rects)))
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs += list(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", len(pages)), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, BGC, bg_image="bg_bent.png")), ("qlinkBoundsData", brects)))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()] + [obj(("key", H(n)), ("value", ["Off", "On"])) for n in BOOLS]
    seen, uniq = set(), []
    for k, v in defs:
        if k not in seen:
            seen.add(k)
            uniq.append(obj(("key", k), ("value", v)))
    return obj(("pageData", obj(("version", 1),
                                ("componentDefinitions", obj(("version", 2), ("importFiles", []), ("localComponentDefinitions", uniq))),
                                ("replacementStrings", replacements), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))))


def build_qlinks():
    def qmap(cols):
        m = {13 + c - 4 * r: P[p] for c, params in enumerate(cols) for r, p in enumerate(params)}
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))
    sets = [COLUMNS["PHASE"], COLUMNS["DECK"], bent_spec.qlink_columns(bent_spec.SPEC)]
    entries = [obj(("Tab", k + 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(c))) for k, c in enumerate(sets)]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))),
               ("Program Mode Q-Links", qmap(COLUMNS["PHASE"])))


# ------------------------------------------------------------------------------------------------------------------
def render_preview(pg, bg, assets, frame=None, demo=None, text=None):
    val = {**DEMO, **(demo or {})}
    norm = lambda p: float(val.get(p, 0))  # noqa: E731
    words = {**DEMO_TEXT, **(text or {})}
    im = bg.convert("RGBA")

    def put(w):
        k = int(round(norm(w["param"]) * (w["frames"] - 1)))
        im.alpha_composite(stomp3d.frame(assets[w["strip"]], k, w["frames"]), tuple(w["box"][:2]))
    for w in pg.extra:
        put(w)
    order = {"led": 0, "knob": 1, "fader": 1, "lever": 2, "rocker": 2, "power": 2, "button": 3, "stomp": 3}
    for w in sorted(pg.face, key=lambda q: order[q["kind"]]):
        if w["kind"] in ("rocker", "power"):
            put(w)
            continue
        skin.preview(im, w, assets, norm, words.get(w["param"], ""), font(23), VALUE_COL)
    if frame is not None:
        d = ImageDraw.Draw(im)
        for r in (pg.rects if frame == "all" else [pg.rects[frame]]):
            x, y, a, b = map(int, r.split())
            d.rounded_rectangle([x, y, x + a, y + b], radius=10, outline=(255, 162, 26, 255), width=3)
    return im


def check_params(path):
    with open(path, encoding="utf-8") as f:
        params = json.load(f)["params"]
    names = [p["name"] for p in params]
    if names != PARAMS:
        sys.exit("make_skin: the plugin's parameters are %s, the skin expects %s" % (names, PARAMS))
    for p in params:
        if p["name"] in CHOICES and p.get("choices") and p["choices"] != CHOICES[p["name"]]:
            sys.exit("make_skin: choices of %s differ: %s" % (p["name"], p["choices"]))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene", help="only write the 3D scene for tools/stomp3d/bake.py into this folder")
    ap.add_argument("--page", default="phase", help="with --scene: phase or deck")
    a = ap.parse_args()
    check_params(a.params)
    if a.scene:
        F.build(a.page, widgets(a.page.upper())).export(a.scene)
        return
    pages = [Page(n) for n in PAGES]
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    line = dict(color=(246, 246, 240), width=4.4, edge=(0, 0, 0, 150), r0=.12, r1=.99)
    for pg in pages:
        skin.save_parts(pg.ch, pg.face, save, {"grey": line}, F.FONT)
        for w in pg.face:
            if w["kind"] in ("rocker", "power"):
                save(w["strip"], w["film"])
        for w in pg.extra:
            save(w["strip"], notch_strip(w["box"]))
        pg.bg = pg.ch.background()
        pg.bg.convert("RGB").save(os.path.join(a.out, "bg_%s.png" % pg.key), optimize=True)
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)
    for name, data in (("TUI.json", build_tui(pages)), ("Q-Links.json", build_qlinks())):
        with open(os.path.join(a.out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(data) + "\n")

    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        alt = {"Rate Control": 1, "Shape 1": 1, "Shape 2": 1, "Sweep A": 1, "Sweep Sync": 1, "B Input": 1, "Sweep B": 1, "Phasor A": 0, "Engage": 0,
               "Rate 1": 1, "Depth A": 0, "Feedback A": 1, "Pedal": 1, "Sync 1": 1, "Sync 2": 1}
        shots = [("PHASE (clean)", 0, None, None), ("PHASE", 0, "all", None), ("PHASE (other)", 0, None, alt),
                 ("DECK (clean)", 1, None, None), ("DECK", 1, "all", None), ("DECK (other)", 1, None, dict(alt, **{"B Input": .5}))]
        for name, k, fr, demo in shots:
            render_preview(pages[k], pages[k].bg, assets, fr, demo).convert("RGB").save(os.path.join(a.preview, "Geminiz - %s.png" % name))
        bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(os.path.join(a.preview, "Geminiz - BENT.png"))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
