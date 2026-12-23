"""bent_spec.py - Dustz's BENT page: the sampler's main board after a circuit bender got to it (drawn by tools/bent_board.py,
the family's shared board; this file only says what is on Dustz's board).

The board: a codec, the effects DSP, two sample RAMs, an address counter, a master clock and the supply. The bends:
  SKIP   a wire that knocks the address counter back      -> the needle jumps, and sometimes lands home again
  WARP   the clock pulled once a turn                     -> a record left in the sun
  MOTOR  a resistor in the supply                         -> loud notes drag the clock down
  SPILL  the output soldered back to the input            -> it feeds on itself, only while you play
  BURN   RAM data lines that short now and then           -> bits flip in the samples
  CLOCK  the converter clock divided                      -> fewer and fewer samples
  BANK   the bank select line                             -> Stock, Ghost (an old bank leaks in), Flip (chunks backwards)
  BEND   the toggle that switches all of it in (down = the stock box)
Aluminium-grey-blue solder mask ("ice"), a 45 rpm adapter in the copper, REV GC-103.

Q-Links in COLUMNS: left column (bank 1) Skip, Warp, Motor, Spill; right column (bank 2) Burn, Clock, Bank, BEND.
"""

import math

import bent_board as bb

# ---- Dustz's own mascot (added to the shared board's tables at import)
_mascot_mask = bb.mascot_mask


def _adapter_mask(kind, x, y, s=1.0):
    """A 45 rpm adapter: a ring, three curved arms and a hub with a spindle hole."""
    if kind != "adapter":
        return _mascot_mask(kind, x, y, s)
    from PIL import Image, ImageDraw
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    K, cx, cy = bb.K, x + 80 * s, y + 80 * s

    def E(r, fill):
        d.ellipse([(cx - r * s) * K, (cy - r * s) * K, (cx + r * s) * K, (cy + r * s) * K], fill=fill)

    E(80, 255)
    E(62, 0)
    for a in range(3):                          # arms that lean as they go out
        pts = []
        for side in (-1, 1):
            q = []
            for k in range(13):
                t = k / 12.0
                r, th = 18 + 48 * t, math.radians(120 * a - 90 + 58 * t * t) + side * (0.46 - 0.24 * t)
                q.append(((cx + r * s * math.cos(th)) * K, (cy + r * s * math.sin(th)) * K))
            pts += q if side < 0 else q[::-1]
        d.polygon(pts, fill=255)
    E(27, 255)
    E(10, 0)
    for a in range(3):                          # the three notches in the rim
        th = math.radians(120 * a - 20)
        px, py, r = cx + 80 * s * math.cos(th), cy + 80 * s * math.sin(th), 9 * s
        d.ellipse([(px - r) * K, (py - r) * K, (px + r) * K, (py + r) * K], fill=0)
    return m, [], []


bb.mascot_mask = _adapter_mask
bb.MASKS["ice"] = dict(sub=(18, 34, 46), pour=(52, 92, 116), hi=(66, 112, 140), hi2=(98, 150, 180), hatch=(90, 142, 172),
                       panel=(10, 20, 28), line=(222, 240, 250), dim=(200, 224, 238), edge=(12, 24, 32), bevel=(84, 134, 162))

# ---- the two-column layout (registered into the shared board at import) --------------------------------------
COL_X = (40, 962)                 # left / right column of panels
ROW_Y = (44, 186, 328, 470)       # the four panels of a column, top to bottom


def _slot_box(row, col):
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


_control_layout = bb.control_layout


def _layout_48(ctl, row, col):
    """The BANK segments at 50 px tall (the shared board draws them 40 px, under the 48 px touch minimum)."""
    out = _control_layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":
            wd["y"] -= 3
            wd["h"] = 50
    return out


bb.control_layout = _layout_48


def qlink_columns(spec):
    """The two Q-Link banks as columns, top to bottom (parameter names)."""
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts -------------------------------------------------------------------------------------------------
IN = (410, 120)          # the codec
DIO = (520, 120)         # its coupling capacitor
ADC = (640, 150)         # the effects DSP (SPILL)
LATCH = (640, 262)       # the address counter (SKIP)
DAC = (640, 374)         # the sample RAM (BURN, BANK)
XTAL = (850, 120)        # the master clock (WARP)
DIV = (840, 220)         # the clock divider (CLOCK)
VCF = (440, 374)         # the output amp
REG = (820, 330)         # the supply (MOTOR)
RSAG = (770, 420)        # the resistor put in it


def parts(d, lyr):
    _ = lyr
    bb.dip(d, IN[0], IN[1], 8, 80, 36, ["CODEC"], print_size=12)
    bb.silk_text(d, (IN[0] - 46, IN[1] - 44), "U1", 13)
    bb.ceramic(d, DIO[0], DIO[1], 8, "C1")
    bb.silk_text(d, (DIO[0] - 18, DIO[1] + 16), "10n", 12)
    bb.dip(d, ADC[0], ADC[1], 14, 150, 48, ["EFFECTS", "DSP"], print_size=13)
    bb.silk_text(d, (ADC[0] - 98, ADC[1] - 14), "U2", 14)
    bb.dip(d, LATCH[0], LATCH[1], 14, 150, 44, ["ADDRESS", "COUNTER"], print_size=12)
    bb.silk_text(d, (LATCH[0] - 98, LATCH[1] - 14), "U3", 14)
    bb.dip(d, DAC[0], DAC[1], 14, 150, 44, ["SAMPLE RAM"], print_size=13)
    bb.silk_text(d, (DAC[0] - 98, DAC[1] - 14), "U4", 14)
    bb.crystal(d, XTAL[0], XTAL[1], "16.93")
    bb.silk_text(d, (XTAL[0] - 30, XTAL[1] - 34), "Y1", 13)
    bb.dip(d, DIV[0], DIV[1], 8, 96, 40, ["CLOCK", "DIVIDER"], print_size=12)
    bb.dip(d, VCF[0], VCF[1], 8, 100, 40, ["LINE", "OUT"], print_size=12)
    bb.silk_text(d, (VCF[0] - 56, VCF[1] - 46), "U5", 13)
    bb.electrolytic(d, REG[0], REG[1], 20, "220u", col=(30, 30, 34))
    bb.silk_text(d, (REG[0] + 26, REG[1] - 18), "5V", 12)
    bb.resistor(d, RSAG[0], RSAG[0] + 70, RSAG[1])


def on_tape(d, lyr):
    _ = lyr
    # BANK: three taped jumpers (Stock, Ghost, Flip)
    for x, label, col in ((640, "STK", (30, 60, 140)), (724, "GHO", (220, 110, 40)), (808, "FLP", (200, 60, 50))):
        bb.film_box(d, x, 540, 46, 24, label, col)
        bb.leads(d, (x - 12, 552), (x - 16, 564), 2)
        bb.leads(d, (x + 12, 552), (x + 16, 564), 2)


PRODUCT = "Dustz"
TABS = ["VINYL", "GRIT", "SPACE", "HANDS", "MASTER", "BENT"]
ACTIVE = 5
DEMO = {"Skip": (0.45, "45"), "Warp": (0.3, "30"), "Motor": (0.0, "Off"), "Spill": (0.25, "25"), "Burn": (0.4, "40"),
        "Clock": (0.0, "Off"), "Bank": (1, ""), "Bend": (1, "")}


def _knob(param, pad, to):
    left = pad[0] < 600
    return dict(kind="knob", param=param, name=param, pad_dx=LPAD if left else RPAD, to=to, path=bb.route_hv(pad, to))


SPEC = dict(
    mask="ice",
    title="DUSTZ",
    rev="REV GC-103",
    mascot=("adapter", 350, 462, 0.68),
    seed=101,
    top=[
        _knob("Skip", lpad(0), (LATCH[0] - 70, LATCH[1] - 24)),
        _knob("Warp", lpad(1), (XTAL[0] - 10, XTAL[1] + 30)),
        _knob("Motor", lpad(2), (LATCH[0] - 70, LATCH[1] + 26)),
        dict(_knob("Spill", lpad(3), (RSAG[0], RSAG[1])), path=[lpad(3), (352, 576), (756, 576), (770, 562), (RSAG[0], RSAG[1])]),
    ],
    bottom=[
        _knob("Burn", rpad(0), (LATCH[0] + 70, LATCH[1] - 24)),
        _knob("Clock", rpad(1), (LATCH[0] + 60, LATCH[1] + 26)),
        dict(kind="seg", param="Bank", name="Bank", options=["Stock", "Ghost", "Flip"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(IN[0] + 42, IN[1]), (DIO[0] - 8, DIO[1])],
        [(DIO[0] + 8, DIO[1]), (560, DIO[1]), (560, ADC[1])],
        [(XTAL[0], XTAL[1] + 20), (XTAL[0], DIV[1] - 22)],
        [(DIV[0] - 50, DIV[1]), (730, DIV[1]), (730, ADC[1])],
        [(DAC[0] - 78, DAC[1]), (VCF[0] + 52, VCF[1])],
        [(REG[0], REG[1] + 22), (REG[0], RSAG[1])],
    ] + [[(ADC[0] - 60 + i * 20, ADC[1] + 26), (ADC[0] - 60 + i * 20, LATCH[1] - 24)] for i in range(7)]
      + [[(LATCH[0] - 60 + i * 20, LATCH[1] + 24), (LATCH[0] - 60 + i * 20, DAC[1] - 24)] for i in range(7)],
    parts=parts,
    tape=[(724, 544, 262, 46, 0.8, 90), (REG[0] + 10, REG[1] + 34, 84, 24, -4.0, 18)],
    on_tape=on_tape,
    wires=[
        ((DAC[0] - 60, DAC[1] + 24), (520, 440), (350, 300), (IN[0] - 30, IN[1] + 22), (240, 200, 40)),            # SPILL
        ((LATCH[0] + 60, LATCH[1] - 24), (760, 200), (760, 320), (DAC[0] + 60, DAC[1] - 22), (226, 60, 60)),       # SKIP
        ((LATCH[0] + 40, LATCH[1] - 24), (700, 190), (780, 260), (DAC[0] + 40, DAC[1] - 22), (236, 236, 236)),     # SKIP
    ],
    leads=[],
    glue=[(XTAL[0], XTAL[1], 24, 20), (RSAG[0] + 35, RSAG[1], 44, 20)],
    kapton=[(LATCH[0] + 30, LATCH[1] + 34, 56, 14, 6, 21)],
    notes=[
        (738, 52, "clock pulled", 18, -3),
        (428, 262, "needle jumps", 18, -3),
        (790, 452, "motor starved", 18, 2),
        (396, 208, "out into in", 18, -2),
        (640, 490, "wrong bank", 19, -2, bb.PAINT_RED),
        (466, 486, "dust everywhere", 18, -4),
    ],
    arrows=[],
    skulls=[(1150, 120, 10)],
    stars=[(372, 52), (944, 440)],
    tag=(856, 480),
    legend=(360, 590),
)
