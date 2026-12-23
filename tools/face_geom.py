"""Dustz geometry, shared by the 3D bake (render_box.py) and the skin (make_skin.py). No dependencies.

Everything is in MPC screen pixels (1280 x 628). The bake looks through an orthographic camera tilted 10 degrees at 100
px to the inch, set so that a point on the boxes' top faces lands exactly on its screen pixel: print can be drawn flat by
make_skin.py and still sit on the metal.

Two objects on the butcher-block desk. Left: a little phrase sampler (charcoal case, brushed aluminium plate, black
control panel with four knobs, red digits and six small keys, a red bar, eight pads, HOLD, PITCH, and a
footswitch with its lamp in the strip along the bottom). Right: its control deck, four Q-Link columns, a lit key over each. What is where
follows the hardware's panel; the drawing is ours.
"""
W, H = 1280, 628
PPI = 100.0
TILT = 10.0
BOX_H = 1.45
DEV = (26, 20, 436, 576)
DECK = (458, 20, 1254, 576)
DEV_PLATE = (38, 32, 424, 564)
DECK_PLATE = (464, 26, 1248, 570)

KNOB_R, CAP_R = 31.0, 23.5
# ---- the sampler
PANEL = (46, 70, 416, 311)
FK_X, FK_Y = (94, 187, 278, 369), 134
FK_W, FK_H = 84, 76                    # touch size
LED = (54, 204, 158, 264)
SK_X, SK_Y, SK_W, SK_H = (170, 252, 334), (204, 257), 76, 48
BAR = (46, 319, 416, 344)
PAD_X, PAD_Y, PAD_W, PAD_H = [46 + i * 76.5 for i in range(5)], (353, 431), 64, 68
STOMP, STOMP_S = (386, 533), 0.80      # the footswitch, and its size against a full-size one
LAMP = (326, 533)
STOMP_TOUCH = (212, 503, 204, 60)      # the whole right end of the strip is the switch
# ---- the deck
COL_X = [470 + i * 195.5 for i in range(4)]
COL_W = 186
KEY_Y, KEY_H = 32, 50
CP_Y0, CP_Y1 = 89, 566                 # the black panels
ROW_Y0, ROW_P = 92, 118
CELL_W, CELL_H = 170, 116
CELL_DX = (COL_W - CELL_W) // 2
NAME_DY, KNOB_DY, VAL_DY, VAL_H = 11, 55, 90, 26

PAGES = ["VINYL", "GRIT", "SPACE", "HANDS", "MASTER"]
ROWS = {"VINYL": (4, 3, 4, 2), "GRIT": (4, 4, 4, 4), "SPACE": (4, 3, 3, 3), "HANDS": (4, 4, 3, 4), "MASTER": (3, 4, 4, 0)}


def cell(c, r):
    return int(round(COL_X[c])) + CELL_DX, ROW_Y0 + ROW_P * r


def knob_centre(c, r):
    x, y = cell(c, r)
    return x + CELL_W / 2.0, y + KNOB_DY


def header_keys(page):
    """(x, y, w, h) of the lit keys over the columns; the cassette's spans its two columns."""
    k = [(int(round(x)), KEY_Y, COL_W, KEY_H) for x in COL_X]
    if page == "MASTER":
        return k[:1]
    if page == "VINYL":
        k = k[:2] + [(k[2][0], KEY_Y, k[3][0] + COL_W - k[2][0], KEY_H)]
    return k


def face_keys():
    """The sixteen keys on the sampler in effect order: pads 1-8, the six small keys, HOLD, PITCH."""
    pads = [(int(round(PAD_X[i % 4])), PAD_Y[i // 4], PAD_W, PAD_H) for i in range(8)]
    small = [(SK_X[i % 3], SK_Y[i // 3], SK_W, SK_H) for i in range(6)]
    return pads + small + [(int(round(PAD_X[4])), y, PAD_W, PAD_H) for y in PAD_Y]
