#!/usr/bin/env python3
"""Dustz skin: writes Plugin Skins (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

Two 3D objects on the butcher-block desk (handbook references/desk-and-margins.md): a small phrase sampler and its
control deck. tools/chassis/box_<page>_<state>.png are path-traced plates of our own model (tools/render_box.py, Blender):
state 0 with every key ice blue is the page's background, the lit keys are cut out of state 1. All print, the digits and
the knob pointers are drawn by tools/skin_parts.py. Positions: tools/face_geom.py (screen pixels).

Pages (function keys). Every column is one Q-Link bank, read top to bottom, under the key that switches its effect:
  VINYL  F1  303 VINYL Comp Noise Wow Level | 404 VINYL Frequency Noise Wow | CASSETTE Tone Hiss Age Drive | Wow Catch
  GRIT   F2  WARM SAT | LO-FI | COMP | FILTER + DRIVE
  SPACE  F3  TAPE ECHO | REVERB | CHORUS | PHASER
  HANDS  F4  SLICER | DOWNER | LOOPER (HOLD) | PITCH
  MASTER F5  ISOLATOR | Output Mix Order, Noise when | Record speed, Sync Tempo Echo sync | the signal path
  BENT   F6  the circuit-bent board
The sampler is on every page: eight pads, six small keys, HOLD and PITCH switch the effects, VOLUME is the output, CTRL 1-3 are
the first three controls of the effect touched last (their names are printed under them), the red digits show the tempo
or the value being turned, the footswitch is the bypass.

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>]
"""
import argparse
import json
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, action, knob_filmstrip_data,  # noqa: E402
                    button_data, knob_overlay_data, overlay_component)
import bent_board  # noqa: E402  the BENT page, shared look across the GreasyCratez family
import bent_spec   # noqa: E402  (registers Dustz's mascot, solder mask and two-column layout)
import face_geom as G  # noqa: E402
import gc_mark  # noqa: E402
import skin_parts as S  # noqa: E402
from skin_parts import INK, SOFT, VALUE, RED, DARK, WHITE, Print, argb, rgba  # noqa: E402

S.font_shim(bent_board)
W, HT = G.W, G.H
PARAMS, P, CHOICES, DEFAULTS, DISPLAYS, KINDS = [], {}, {}, {}, {}, {}


def H(name):
    return "Parameter %d" % P[name]


# ------------------------------------------------------------------------------------------------------------------
# The sixteen effects, in the order of src/dst_params.h: switch, key words, the controls and their short names
# ------------------------------------------------------------------------------------------------------------------
FX = [
    ("303 On", ["303", "VINYL"], "303 VINYL", [("303 Comp", "COMP"), ("303 Noise", "NOISE"), ("303 Wow Flut", "WOW FLUT"), ("303 Level", "LEVEL")]),
    ("404 On", ["404", "VINYL"], "404 VINYL", [("404 Frequency", "FREQ"), ("404 Noise", "NOISE"), ("404 Wow Flut", "WOW FLUT")]),
    ("Cassette On", ["CASS", "TAPE"], "CASSETTE", [("Cass Tone", "TONE"), ("Cass Hiss", "HISS"), ("Cass Age", "AGE"), ("Cass Drive", "DRIVE"), ("Cass Wow Flut", "WOW FLUT"), ("Cass Catch", "CATCH")]),
    ("Warm On", ["WARM", "SAT"], "WARM SAT", [("Warm Drive", "DRIVE"), ("Warm EQ Low", "EQ LOW"), ("Warm EQ High", "EQ HIGH"), ("Warm Level", "LEVEL")]),
    ("Lo-Fi On", ["LO-FI"], "LO-FI", [("Lo-Fi Rate", "RATE"), ("Lo-Fi Bit", "BIT"), ("Lo-Fi Filter", "FILTER"), ("Lo-Fi Balance", "BALANCE")]),
    ("Comp On", ["COMP"], "COMP", [("Comp Sustain", "SUSTAIN"), ("Comp Attack", "ATTACK"), ("Comp Ratio", "RATIO"), ("Comp Level", "LEVEL")]),
    ("Echo On", ["TAPE", "ECHO"], "TAPE ECHO", [("Echo Time", "TIME"), ("Echo Intensity", "INTENSITY"), ("Echo Level", "LEVEL"), ("Echo Heads", "HEADS")]),
    ("Reverb On", ["VERB"], "REVERB", [("Reverb Time", "TIME"), ("Reverb Tone", "TONE"), ("Reverb Balance", "BALANCE")]),
    ("Filter On", ["FILTER", "+ DRIVE"], "FILTER + DRIVE", [("Cutoff", "CUTOFF"), ("Resonance", "RESONANCE"), ("Drive", "DRIVE"), ("Filter Type", "TYPE")]),
    ("Isolator On", ["ISOLATOR"], "ISOLATOR", [("Iso Low", "LOW"), ("Iso Mid", "MID"), ("Iso High", "HIGH")]),
    ("Chorus On", ["CHORUS"], "CHORUS", [("Chorus Mode", "MODE"), ("Chorus Noise", "NOISE"), ("Chorus Balance", "BALANCE")]),
    ("Phaser On", ["PHASER"], "PHASER", [("Phaser Depth", "DEPTH"), ("Phaser Rate", "RATE"), ("Phaser Reso", "RESO")]),
    ("Slicer On", ["SLICER"], "SLICER", [("Slicer Pattern", "PATTERN"), ("Slicer Rate", "RATE"), ("Slicer Depth", "DEPTH"), ("Slicer Flange", "FLANGE")]),
    ("Downer On", ["DOWNER"], "DOWNER", [("Downer Depth", "DEPTH"), ("Downer Rate", "RATE"), ("Downer Filter", "FILTER"), ("Downer Reso", "RESO")]),
    ("Hold On", ["HOLD"], "LOOPER", [("Loop Length", "LENGTH"), ("Loop Speed", "SPEED"), ("Loop Size", "SIZE")]),
    ("Pitch On", ["PITCH"], "PITCH", [("Pitch", "PITCH"), ("Pitch Feedback", "FEEDBACK"), ("Pitch Balance", "BALANCE"), ("Pitch Voice 2", "2ND VOICE")]),
]
NAMES = {p: s for f in FX for p, s in f[3]}
NAMES.update({"Output": "OUTPUT", "Mix": "MIX", "Order": "ORDER", "Record Speed": "RECORD SPEED", "Noise When": "NOISE WHEN",
              "Sync": "SYNC", "Tempo": "TEMPO", "Echo Sync": "ECHO SYNC"})


def fx_cols(*ix):
    return [[p for p, _ in FX[i][3]] for i in ix]


CASS = [p for p, _ in FX[2][3]]
PAGE_COLS = {
    "VINYL": fx_cols(0, 1) + [CASS[:4], CASS[4:]],
    "GRIT": fx_cols(3, 4, 5, 8),
    "SPACE": fx_cols(6, 7, 10, 11),
    "HANDS": fx_cols(12, 13, 14, 15),
    "MASTER": fx_cols(9) + [["Output", "Mix", "Order", "Noise When"], ["Record Speed", "Sync", "Tempo", "Echo Sync"], []],
}
HEAD_FX = {"VINYL": [0, 1, 2], "GRIT": [3, 4, 5, 8], "SPACE": [6, 7, 10, 11], "HANDS": [12, 13, 14, 15], "MASTER": [9]}
MASTER_HEADS = [None, "OUTPUT", "TIME", "SIGNAL PATH"]
PAGES = G.PAGES
LIT_PLATE = {"VINYL": "vinyl", "GRIT": "grit", "SPACE": "grit", "HANDS": "grit", "MASTER": "grit"}
# the space under a short column: what it does, in plain words
NOTES = {
    ("VINYL", 1): ["FREQ turns a tinny", "kitchen radio into", "a big hi-fi."],
    ("VINYL", 3): ["CATCH: the tape has", "stretched. Now and", "then it sticks, sags", "and lets go.", "", "AGE: up to 60 years", "in a hot glovebox."],
    ("SPACE", 1): ["TONE darkens or", "brightens the room."],
    ("SPACE", 2): ["Two swept lines, as", "on an old polysynth.", "I + II shimmers."],
    ("SPACE", 3): ["RATE at Stop: set", "the notches by hand", "with DEPTH."],
    ("HANDS", 2): ["HOLD grabs the last", "moment. SPEED spins", "it, both ways."],
    ("MASTER", 0): ["Three bands, each up", "to +12 dB. Fully left", "removes the band."],
}


def key_lines(i):
    words = FX[i][1]
    if i < 8:
        return [(str(i + 1), -19, 22, S.FONT_BLACK)] + ([(words[0], 4, 17, S.FONT_SEMI), (words[1], 20, 17, S.FONT_SEMI)] if len(words) == 2 else [(words[0], 12, 18, S.FONT_SEMI)])
    if i == 14:
        return [("HOLD", -8, 22, S.FONT_SEMI), ("LOOPER", 14, 16, S.FONT_SEMI)]
    if i == 15:
        return [("PITCH", -8, 22, S.FONT_SEMI), ("SHIFT", 14, 16, S.FONT_SEMI)]
    return [(words[0], -8, 17, S.FONT_SEMI), (words[1], 8, 17, S.FONT_SEMI)] if len(words) == 2 else [(words[0], 0, 16.5 if len(words[0]) > 6 else 18, S.FONT_SEMI)]


def head_lines(i):
    return [(FX[i][2], 0, 19 if len(FX[i][2]) > 12 else 21, S.FONT_MONT)]


# ------------------------------------------------------------------------------------------------------------------
# Everything live on a page: pictures and live text first, touch areas and knobs last
# ------------------------------------------------------------------------------------------------------------------
CT_X, CT_Y, CT_W, CT_H = G.FK_X[1] - 46, 169, 274, 20


def widgets(page):
    wg, top = [], []
    K = S.KEY_PAD

    def key(i, k, strip, plate, lines, tag):
        x, y, w, h = k
        p = FX[i][0]
        wg.append(dict(kind="lamp", param=p, x=x - K, y=y - K, cw=w + 2 * K, ch=h + 2 * K, strip=strip, frames=2, make=lambda: S.key_strip(plate, k, lines)))
        top.append(dict(kind="button", param=p, x=x, y=y, cw=w, ch=h, tag=tag))

    for i, k in enumerate(G.face_keys()):
        key(i, k, "key_%02d.png" % i, "vinyl", key_lines(i), "pad")
    for i, k in zip(HEAD_FX[page], G.header_keys(page)):
        key(i, k, "head_%02d.png" % i, LIT_PLATE[page], head_lines(i), "head")
    for d in range(3):
        wg.append(dict(kind="lamp", param="Digit %d" % (d + 1), x=G.LED[0] + 4 + d * 32, y=G.LED[1] + 5, cw=S.DIG_W, ch=S.DIG_H, strip="digit.png", frames=11, make=S.digit_strip))
    wg.append(dict(kind="lamp", param="Select", x=CT_X, y=CT_Y, cw=CT_W, ch=CT_H, strip="ctrl_names.png", frames=16,
                   make=lambda: S.text_strip(CT_W, CT_H, [[s for _, s in f[3][:3]] for f in FX], 16.5, INK, [G.FK_X[1 + j] - CT_X for j in range(3)])))
    wg.append(dict(kind="lamp", param="Select", x=G.LED[0], y=G.LED[3] + 12, cw=G.LED[2] - G.LED[0], ch=24, strip="ctrl_fx.png", frames=16,
                   make=lambda: S.text_strip(G.LED[2] - G.LED[0], 24, [[f[2]] for f in FX], 17, RED)))
    wg.append(dict(kind="led", param="Engage", x=G.LAMP[0] - 16, y=G.LAMP[1] - 16, cw=32, ch=32))
    top.append(dict(kind="button", param="Engage", x=G.STOMP_TOUCH[0], y=G.STOMP_TOUCH[1], cw=G.STOMP_TOUCH[2], ch=G.STOMP_TOUCH[3], tag="stomp"))
    fx, fy, fw, fh = 0, G.FK_Y - 40, G.FK_W, G.FK_H
    top.append(dict(kind="fknob", param="Output", x=int(G.FK_X[0] - fw / 2), y=fy, cw=fw, ch=fh))
    for i, f in enumerate(FX):
        for j in range(3):
            top.append(dict(kind="fknob", param=f[3][j][0], x=int(G.FK_X[1 + j] - fw / 2), y=fy, cw=fw, ch=fh, cond=(i, 16, "Select")))
    for c, params in enumerate(PAGE_COLS[page]):
        for r, p in enumerate(params):
            x, y = G.cell(c, r)
            top.append(dict(kind="knob", param=p, x=x, y=y, cw=G.CELL_W, ch=G.CELL_H))
    if page == "MASTER":
        x, y = int(G.COL_X[3]) + 4, G.CP_Y0 + 6
        wg.append(dict(kind="lamp", param="Order", x=x, y=y, cw=178, ch=PATH_H, strip="path.png", frames=2, make=path_strip))
    return wg + top


PATH_H = 464


def path_strip():
    """The signal path for both ORDER settings, as blocks from top to bottom."""
    fr = []
    dirt = ("DIRT", ["WARM SAT  >  LO-FI", "303  >  404  >  TAPE"], True)
    space = ("SPACE", ["CHORUS  >  PHASER", "SLICER  >  ECHO  >  VERB"], False)
    for order in ((space, dirt), (dirt, space)):
        p = Print(178, PATH_H)
        blocks = [("IN", [], None), ("TONE", ["FILTER  >  ISOLATOR", "COMP  >  PITCH"], False), *order, ("HANDS", ["DOWNER  >  LOOPER"], False), ("OUT", [], None)]
        y = 8
        for k, (t, lines, hot) in enumerate(blocks):
            h = 26 if hot is None else 40 + 20 * len(lines)
            if hot is not None:
                q = [6 * S.PS, y * S.PS, 172 * S.PS, (y + h) * S.PS]
                p.d.rounded_rectangle(q, radius=7 * S.PS, fill=rgba((120, 18, 24) if hot else (30, 32, 37)), outline=rgba(RED if hot else (92, 96, 104)), width=int(1.6 * S.PS))
            p.text((89, y + (13 if hot is None else 17)), t, 17, INK, track=1.2, weight="ExtraBold")
            for j, s in enumerate(lines):
                p.text((89, y + 38 + 20 * j), s, 15, INK if hot else SOFT, track=0.0, path=S.FONT_SEMI)
            y += h
            if k < len(blocks) - 1:
                p.line([(89, y + 3), (89, y + 13)], RED, 2.4)
                p.line([(84, y + 9), (89, y + 14), (94, y + 9)], RED, 2.4)
                y += 17
        fr.append(p.flat())
    return S.stack(fr)


def draw_page(page):
    im = S.plate(page.lower(), 0).copy()
    for k in G.face_keys() + G.header_keys(page):
        S.key_glow(im, k, (236, 248, 255), 0.55)
    p = Print(W, HT)
    # ---- the sampler's print
    wm = S.wordmark(23, DARK)
    im.alpha_composite(wm, (48, 40))
    p.text((416, 45), "DZ-303", 17, DARK, track=1.0, anchor="rm", weight="ExtraBold")
    p.text((416, 60), "STEREO DIRT SECTION", 11.5, (70, 74, 82), track=0.7, anchor="rm", path=S.FONT_SEMI)
    p.text((G.FK_X[0], 86), "VOLUME", 14, INK, track=0.8, weight="ExtraBold")
    p.text((G.FK_X[2], 80), "EFFECTS CONTROL", 13, RED, track=1.0, weight="ExtraBold")
    for a, b in ((144, 192), (364, 410)):
        p.line([(a, 80), (b, 80)], RED, 1.6)
    for j in range(3):
        for s, dx in ((str(j + 1), 0),):
            p.text((G.FK_X[1 + j] - 38, 98), s, 14, INK, track=0, weight="ExtraBold")
    for j, x in enumerate(G.FK_X):
        S.ticks(p, x, G.FK_Y, INK if j == 0 else RED)
    p.text((G.FK_X[0] - 26, 179), "MIN", 13.5, SOFT, track=0.4, path=S.FONT_SEMI)
    p.text((G.FK_X[0] + 26, 179), "MAX", 13.5, SOFT, track=0.4, path=S.FONT_SEMI)
    p.text(((G.LED[0] + G.LED[2]) / 2, 196), "BPM / VALUE", 13, INK, track=0.6, weight="ExtraBold")
    p.text((290, 196), "SMALL KEYS", 12, SOFT, track=1.2, weight="Bold")
    p.line([(170, 196), (238, 196)], (92, 96, 104), 1.4)
    p.line([(342, 196), (410, 196)], (92, 96, 104), 1.4)
    by = (G.BAR[1] + G.BAR[3]) / 2
    p.text((56, by), "EFFECT PADS", 15, WHITE, track=1.0, anchor="lm", weight="ExtraBold")
    p.text((406, by), "STACK AS MANY AS YOU LIKE", 14, WHITE, track=0.4, anchor="rm", path=S.FONT_SEMI)
    p.line([(46, 509), (416, 509)], DARK, 1.6)
    p.text((262, 526), "BYPASS", 17, DARK, track=1.0, weight="ExtraBold")
    p.text((262, 545), "FOOTSWITCH", 13, (70, 74, 82), track=0.8, path=S.FONT_SEMI)
    gc_mark.stamp(im, 50, 516, 112, DARK)
    # ---- the deck's print
    for i, k in enumerate(G.face_keys()):
        S.key_text(p, k, key_lines(i))
    for i, k in zip(HEAD_FX[page], G.header_keys(page)):
        S.key_text(p, k, head_lines(i))
    if page == "MASTER":
        for x, t in zip(G.COL_X, MASTER_HEADS):
            if t:
                p.text((x + G.COL_W / 2, G.KEY_Y + 28), t, 20, DARK, track=1.0, weight="ExtraBold")
    for c, params in enumerate(PAGE_COLS[page]):
        for r, q in enumerate(params):
            x, y = G.cell(c, r)
            im.alpha_composite(S.value_slot(G.CELL_W - 20, G.VAL_H), (x + 10, y + G.VAL_DY))
            p.text((x + G.CELL_W / 2, y + G.NAME_DY - 1), NAMES[q], 16, INK, track=0.5, weight="ExtraBold")
            S.ticks(p, *G.knob_centre(c, r), RED, skip=(4, 5, 6))
        note = NOTES.get((page, c))
        if note:
            x, y = G.cell(c, len(params))
            for k, ln in enumerate(note):
                p.text((x + 10, y + 22 + k * 23), ln, 18, SOFT, track=0.1, anchor="lm", path=S.FONT_MED)
    im.alpha_composite(p.flat())
    return im


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
def label(colour, height, just="horizontallyCentred verticallyCentred"):
    return obj(("version", 1),
               ("textStyle", obj(("version", 1),
                                 ("font", obj(("version", 1), ("name", "Titillium Web"), ("style", "SemiBold"), ("height", float(height)))),
                                 ("colour", colour), ("justification", just), ("case", "Original"))),
               ("type", "Value"), ("handleName", "Data"))


def focus_child(w, h):
    return entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "18ffffff"), ("outlineColour", "ffffffff"),
                                       ("backgroundInset", 2.0), ("outlineThickness", 1.0)), "0 0 %d %d" % (w, h), "No", "Show", "WhenFocussed")


ACTS = [action("Mouse Down", "Q-Link", "Data", ""), action("Double Click", "Show Overlay", "Data", "knob overlay"),
        action("Enter Pressed", "Show Overlay", "Data", "knob overlay")]
FS = S.FACE_S
KX, KY = (G.CELL_W - FS) // 2, int(round(G.KNOB_DY - S.CAP_UP - FS / 2.0))
FX_, FY_ = (G.FK_W - FS) // 2, int(round(40 - S.CAP_UP - FS / 2.0))


def knob_cell():
    w, h = G.CELL_W, G.CELL_H
    return component_definition(ACTS, [
        focus_child(w, h),
        entry("knob", "Knob", knob_filmstrip_data("pointer.png", 127), "%d %d %d %d" % (KX, KY, FS, FS), "No", "Show", "Always"),
        entry("value", "Label", label(argb(VALUE), 25.0), "10 %d %d %d" % (G.VAL_DY, w - 20, G.VAL_H), "No", "Show", "Always")], "00000000")


def face_knob():
    return component_definition(ACTS, [
        focus_child(G.FK_W, G.FK_H),
        entry("knob", "Knob", knob_filmstrip_data("pointer.png", 127), "%d %d %d %d" % (FX_, FY_, FS, FS), "No", "Show", "Always")], "00000000")


def children_for(wgs, defs):
    ch = []
    data = obj(("version", 1), ("handleName", "Data"))
    for wd in wgs:
        p, k = wd["param"], wd["kind"]
        remap = [("Data", H(p))]
        bounds = "%d %d %d %d" % (wd["x"], wd["y"], wd["cw"], wd["ch"])
        clear = "clear_%dx%d.png" % (wd["cw"], wd["ch"])
        if k == "button":
            ch.append(entry("%s %s" % (p, wd["tag"]), "Button", button_data(clear, clear, 1, 1), bounds, "No", "Hide", "Always", remap=remap))
        elif k == "led":
            ch.append(entry("%s led" % p, "Button", button_data("led_on.png", "led_off.png", 1, 1), bounds, "No", "Hide", "Always", remap=remap))
        elif k == "lamp":
            ch.append(entry("%s %s" % (p, wd["strip"][:-4]), "Image",
                            obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", wd["strip"]), ("numFrames", wd["frames"]),
                                ("handleName", "Data")), bounds, "No", "Hide", "Always", remap=remap))
        else:
            name = "knob_cell" if k == "knob" else "face_knob"
            if name not in defs:
                defs[name] = knob_cell() if k == "knob" else face_knob()
            kw = {}
            if wd.get("cond"):
                i, n, q = wd["cond"]
                kw = dict(invalidating=["IndexedEnabling/%d/%d/%s" % (i, n, H(q))])
            ch.append(entry(p if k == "knob" else "%s ctrl" % p, name, data, bounds, "Yes", "Hide", "Always", remap=remap, **kw))
    return ch


def column_rects(page):
    out = []
    for c, params in enumerate(PAGE_COLS[page]):
        if params:
            x, y = G.cell(c, 0)
            out.append("%d %d %d %d" % (x - 3, y - 1, G.CELL_W + 6, G.ROW_P * (len(params) - 1) + G.CELL_H + 2))
    return out


def build_tui():
    defs, tabs = {}, []
    bgc = "ff5e4330"
    for i, page in enumerate(PAGES):
        ch = children_for(widgets(page), defs)
        tabs.append(obj(("version", 1), ("tabName", page), ("fnKeyIndex", i), ("fnKeySubIndex", 0),
                        ("componentDefinition", component_definition([], ch, bgc, bg_image="bg_%s.png" % page.lower())),
                        ("qlinkBoundsData", column_rects(page))))
    all_defs = list(defs.items()) + [("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), bgc))]
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    all_defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", 5), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, bgc, bg_image="bg_bent.png")), ("qlinkBoundsData", brects)))
    repl = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    repl += [obj(("key", H(n)), ("value", ["Bypass", "Active"] if n == "Engage" else ["Off", "On"])) for n in PARAMS if KINDS[n] == "bool" and n not in CHOICES]
    return obj(("pageData", obj(("version", 1),
                                ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                                             ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in all_defs]))),
                                ("replacementStrings", repl), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))))


def build_qlinks():
    def qmap(cols):
        """Column c of the 4 x 4 grid, read top to bottom (Q-Links 13, 9, 5, 1 for the first)."""
        m = {13 + c - 4 * r: P[p] for c, params in enumerate(cols) for r, p in enumerate(params)}
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    cols = [PAGE_COLS[k] for k in PAGES] + [bent_spec.qlink_columns(bent_spec.SPEC)]
    maps = [obj(("Tab", i + 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(c))) for i, c in enumerate(cols)]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", maps))), ("Program Mode Q-Links", qmap(PAGE_COLS["VINYL"])))


def check_params(path):
    with open(path, encoding="utf-8") as f:
        params = json.load(f)["params"]
    for i, p in enumerate(params):
        n = p["name"]
        PARAMS.append(n)
        P[n], KINDS[n] = i, p.get("kind")
        DEFAULTS[n] = float(p.get("default") or 0.0)
        DISPLAYS[n] = p.get("display", "")
        if p.get("kind") == "choice" and p.get("choices"):
            CHOICES[n] = list(p["choices"])
    want = [p for f in FX for p, _ in f[3]]
    first = P[want[0]]
    if PARAMS[first:first + len(want)] != want or [P[f[0]] for f in FX] != list(range(5, 21)):
        sys.exit("make_skin: the plugin's parameters are not in the skin's order")


# ------------------------------------------------------------------------------------------------------------------
# Previews: a lit demo state (normalised values)
# ------------------------------------------------------------------------------------------------------------------
DEMO = {"Digit 1": 1.0, "Digit 2": 0.9, "Digit 3": 0.0, "Echo On": 1.0, "Select": 0.0}


def norm(p):
    return DEMO.get(p, DEFAULTS.get(p, 0.0))


def frame(img, p, frames):
    hh, k = img.height // frames, int(round(norm(p) * (frames - 1)))
    return img.crop((0, k * hh, img.width, (k + 1) * hh))


def render_preview(bg, wgs, assets, qrects=()):
    im = bg.copy()
    d = ImageDraw.Draw(im, "RGBA")
    f = ImageFont.truetype(S.FONT_SEMI, 22)
    for wd in wgs:
        p, k = wd["param"], wd["kind"]
        if k == "lamp":
            im.alpha_composite(frame(assets[wd["strip"]], p, wd["frames"]), (wd["x"], wd["y"]))
        elif k == "led":
            im.alpha_composite(assets["led_on.png" if norm(p) >= 0.5 else "led_off.png"], (wd["x"], wd["y"]))
        elif k == "fknob" and (not wd.get("cond") or wd["cond"][0] == int(round(norm("Select") * 15))):
            im.alpha_composite(frame(assets["pointer.png"], p, 127), (wd["x"] + FX_, wd["y"] + FY_))
        elif k == "knob":
            im.alpha_composite(frame(assets["pointer.png"], p, 127), (wd["x"] + KX, wd["y"] + KY))
            d.text((wd["x"] + wd["cw"] / 2, wd["y"] + G.VAL_DY + G.VAL_H / 2), DISPLAYS.get(p, ""), font=f, fill=rgba(VALUE), anchor="mm")
    for qr in qrects:
        x, y, w, h = map(int, qr.split())
        d.rounded_rectangle([x, y, x + w, y + h], radius=8, outline=(255, 162, 26, 255), width=2)
    return im


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    a = ap.parse_args()
    check_params(a.params)
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    save("pointer.png", S.pointer_strip())
    off, on = S.led_pair()
    save("led_off.png", off)
    save("led_on.png", on)
    bgs = {}
    for page in PAGES:
        bgs[page] = draw_page(page)
        bgs[page].convert("RGB").save(os.path.join(a.out, "bg_%s.png" % page.lower()), optimize=True)
        for wd in widgets(page):
            if wd.get("make") and wd["strip"] not in assets:
                save(wd["strip"], wd["make"]())
            if wd["kind"] == "button":
                n = "clear_%dx%d.png" % (wd["cw"], wd["ch"])
                if n not in assets:
                    save(n, Image.new("RGBA", (wd["cw"], wd["ch"]), (0, 0, 0, 0)))
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)
    for n, fn in (("TUI.json", build_tui), ("Q-Links.json", build_qlinks)):
        with open(os.path.join(a.out, n), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(fn()) + "\n")
    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        for page in PAGES:
            for suffix, rects in (("", column_rects(page)), (" (clean)", ())):
                render_preview(bgs[page], widgets(page), assets, rects).convert("RGB").save(os.path.join(a.preview, "Dustz - %s%s.png" % (page, suffix)))
        bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(os.path.join(a.preview, "Dustz - BENT.png"))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
