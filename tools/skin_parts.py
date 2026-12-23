"""Dustz skin parts, drawn or cut for make_skin.py: the print, the knob pointer, the lit keys (cut out of the Blender
plates in tools/chassis/), the red digits and the wordmark. All artwork is ours."""
import math
import os
import shutil
import tempfile

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

import face_geom as G

HERE = os.path.dirname(os.path.abspath(__file__))
FONT_MONT = os.path.join(HERE, "fonts", "Montserrat-VF.ttf")
FONT_SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
FONT_MED = os.path.join(HERE, "fonts", "BarlowSemiCondensed-Medium.ttf")
FONT_BLACK = os.path.join(HERE, "fonts", "ArchivoBlack-Regular.ttf")
CHASSIS = os.path.join(HERE, "chassis")

W, HT, SS, PS = G.W, G.H, 4, 3
INK = (240, 241, 243)             # print on the black panels
SOFT = (172, 176, 184)
RED = (255, 66, 60)               # the red print on black
DARK = (22, 24, 30)               # print on the metal and the keys
VALUE = (255, 112, 96)            # live values: red digits' colour, lightened until it reads
WHITE = (255, 255, 255)


def font_shim(bent_board):
    """bent_board.py draws its board text in Windows' Bahnschrift and Consolas. Away from Windows those are missing, so
    point the board at stand-ins from tools/fonts and the system; on Windows nothing changes."""
    if os.path.isfile(os.path.join(bent_board.SYS_FONTS, "bahnschrift.ttf")):
        return
    mono = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"
    monob = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf"
    sub = {"bahnschrift.ttf": FONT_SEMI, "consola.ttf": mono if os.path.isfile(mono) else FONT_MED,
           "consolab.ttf": monob if os.path.isfile(monob) else FONT_SEMI}
    d = tempfile.mkdtemp(prefix="dustz_fonts_")
    for name, src in sub.items():
        shutil.copyfile(src, os.path.join(d, name))
    bent_board.SYS_FONTS = d


# ---- helpers -------------------------------------------------------------------------------------------------------
_fonts, _plates = {}, {}


def font(path, size, weight=None):
    key = (path, int(round(size)), weight)
    if key not in _fonts:
        f = ImageFont.truetype(path, key[1])
        if weight and path == FONT_MONT:
            f.set_variation_by_name(weight)
        _fonts[key] = f
    return _fonts[key]


def rgba(rgb, a=255):
    return tuple(int(v) for v in rgb[:3]) + (int(a),)


def argb(rgb, a=255):
    return "%02x%02x%02x%02x" % (a, rgb[0], rgb[1], rgb[2])


def mix(c1, c2, t):
    return tuple(int(round(c1[i] + (c2[i] - c1[i]) * t)) for i in range(3))


def down(im, w, h):
    return im.resize((w, h), Image.LANCZOS)


def clear(w, h):
    return Image.new("RGBA", (w, h), (0, 0, 0, 0))


class Print:
    """Everything printed flat, drawn at 3x and reduced."""

    def __init__(self, w, h):
        self.w, self.h = w, h
        self.im = Image.new("RGBA", (w * PS, h * PS), (*INK, 0))
        self.d = ImageDraw.Draw(self.im)

    def text(self, xy, s, size, fill=INK, track=1.0, anchor="mm", path=FONT_MONT, weight="Bold"):
        f = font(path, size * PS, weight)
        widths = [self.d.textlength(ch, font=f) for ch in s]
        total = sum(widths) + track * PS * (len(s) - 1)
        x = xy[0] * PS - (total / 2 if anchor[0] == "m" else total if anchor[0] == "r" else 0)
        for ch, w_ in zip(s, widths):
            self.d.text((x, xy[1] * PS), ch, font=f, fill=rgba(fill), anchor="l" + anchor[1])
            x += w_ + track * PS
        return total / PS

    def line(self, pts, fill=INK, w=2.0):
        self.d.line([(x * PS, y * PS) for x, y in pts], fill=rgba(fill), width=int(round(w * PS)), joint="curve")

    def flat(self):
        return down(self.im, self.w, self.h)


def plate(page, state):
    if (page, state) not in _plates:
        im = Image.open(os.path.join(CHASSIS, "box_%s_%d.png" % (page, state))).convert("RGBA")
        if im.size != (W, HT):
            raise ValueError("chassis plates must be %dx%d" % (W, HT))
        _plates[(page, state)] = im
    return _plates[(page, state)]


def value_slot(w, h):
    big = clear(w * SS, h * SS)
    d = ImageDraw.Draw(big)
    d.rounded_rectangle([0, 0, w * SS - 1, h * SS - 1], radius=5 * SS, fill=(92, 94, 100, 150))
    d.rounded_rectangle([SS, SS, w * SS - 1 - SS, h * SS - 1 - SS], radius=4 * SS, fill=(18, 5, 6, 255))
    return down(big, w, h)


# ---- the knob pointer ------------------------------------------------------------------------------------------------
FACE_S = 72
CAP_UP = 0.355 * math.sin(math.radians(G.TILT)) * G.PPI        # the cap stands this far above its foot on the screen


def pointer_strip(frames=127, sweep=300.0):
    """The white line on the cap and the polished dot in its middle."""
    sy = math.cos(math.radians(G.TILT))
    strip = clear(FACE_S, FACE_S * frames)
    c, R = FACE_S / 2.0 * SS, G.CAP_R * SS
    for k in range(frames):
        a = math.radians(-sweep / 2 + sweep * k / (frames - 1))
        ux, uy = math.sin(a), -math.cos(a) * sy
        im = clear(FACE_S * SS, FACE_S * SS)

        def stroke(r0, r1, w_, col, dx=0.0, dy=0.0):
            lay = clear(FACE_S * SS, FACE_S * SS)
            d = ImageDraw.Draw(lay)
            q = [(c + ux * r + dx, c + uy * r + dy) for r in (r0, r1)]
            d.line(q, fill=col, width=int(w_))
            for s in q:
                d.ellipse([s[0] - w_ / 2, s[1] - w_ / 2, s[0] + w_ / 2, s[1] + w_ / 2], fill=col)
            im.alpha_composite(lay)

        stroke(R * 0.34, R * 0.94, 4.6 * SS, (0, 0, 0, 120), 0.8 * SS, 1.2 * SS)
        stroke(R * 0.34, R * 0.94, 4.2 * SS, (250, 250, 250, 255))
        r = 6.2 * SS
        d = ImageDraw.Draw(im)
        d.ellipse([c - r - SS, c - r * sy - SS, c + r + SS, c + r * sy + 1.6 * SS], fill=(0, 0, 0, 130))
        for g in range(12):
            t = g / 11.0
            q = r * (1 - 0.75 * t)
            ox, oy = -r * 0.26 * t, -r * 0.30 * t
            d.ellipse([c + ox - q, c + oy - q * sy, c + ox + q, c + oy + q * sy], fill=rgba(mix((176, 180, 186), WHITE, t ** 0.6)))
        strip.paste(down(im, FACE_S, FACE_S), (0, k * FACE_S))
    return strip


def ticks(p, cx, cy, col, n=11, major=5, skip=()):
    """The printed scale; skip leaves out the marks where a name stands over the knob."""
    for i in range(n):
        if i in skip:
            continue
        a = math.radians(-150 + 300.0 * i / (n - 1))
        r0, r1 = 34.5, 40.0 if i % major == 0 else 38.5
        p.line([(cx + math.sin(a) * r0, cy - math.cos(a) * r0 * 0.985), (cx + math.sin(a) * r1, cy - math.cos(a) * r1 * 0.985)], col, 2.2)


# ---- the keys --------------------------------------------------------------------------------------------------------
KEY_PAD = 7


def key_mask(w, h, inset, blur, r=5):
    m = Image.new("L", (w * SS, h * SS), 0)
    ImageDraw.Draw(m).rounded_rectangle([inset * SS, inset * SS, (w - inset) * SS, (h - inset) * SS], radius=r * SS, fill=255)
    return down(m.filter(ImageFilter.GaussianBlur(blur * SS)) if blur else m, w, h)


def key_glow(im, k, col, amount):
    """The lamp under a translucent key: brighter in the middle, its colour deeper at the rim."""
    x, y, w, h = k
    core = Image.new("L", (w, h), 0)
    ImageDraw.Draw(core).ellipse([w * 0.12, h * 0.10, w * 0.88, h * 0.90], fill=255)
    core = ImageChops.multiply(core.filter(ImageFilter.GaussianBlur(min(w, h) * 0.17)), key_mask(w, h, 4, 1.5))
    lay = Image.new("RGBA", (w, h), (*col, 0))
    lay.putalpha(core.point(lambda v: int(v * amount)))
    im.alpha_composite(lay, (x, y + 1))


def key_text(p, k, lines, x0=0, y0=0):
    """lines = [(text, dy from the key's centre, size, font)], in the dark ink the keys carry."""
    x, y, w, h = k
    for s, dy, size, path in lines:
        p.text((x - x0 + w / 2, y - y0 + h / 2 + 1 + dy), s, size, DARK, track=0.3, path=path, weight="ExtraBold" if path == FONT_MONT else None)


def key_strip(page, k, lines):
    """Frame 0 clear (the plate's own ice-blue key shows), frame 1 the same key lit, with its print and a glow round it."""
    x, y, w, h = k
    fw, fh, P_ = w + 2 * KEY_PAD, h + 2 * KEY_PAD, KEY_PAD
    lit = plate(page, 1).copy()
    key_glow(lit, k, (255, 128, 116), 0.50)
    crop = lit.crop((x - P_, y - P_, x + w + P_, y + h + P_))
    crop.putalpha(key_mask(fw, fh, P_ + 0.5, 0.8))
    glow = Image.new("RGBA", (fw, fh), (255, 48, 52, 0))
    glow.putalpha(key_mask(fw, fh, P_ - 1, 3.2, 8).point(lambda v: int(v * 0.60)))
    glow.alpha_composite(crop)
    p = Print(fw, fh)
    key_text(p, (P_, P_, w, h), lines)
    glow.alpha_composite(p.flat())
    strip = clear(fw, fh * 2)
    strip.paste(glow, (0, fh))
    return strip


# ---- the red digits ----------------------------------------------------------------------------------------------------
SEGS = ["abcdef", "bc", "abged", "abgcd", "fgbc", "afgcd", "afgedc", "abc", "abcdefg", "abcdfg", ""]
DIG_W, DIG_H = 32, 50


def digit_strip():
    """Eleven frames, 0-9 and blank, unlit segments just visible, leaning like the real thing."""
    fr = []
    w, h, t, k = DIG_W * SS, DIG_H * SS, 4.6 * SS, 0.10
    x0, x1, y0, ym, y1 = 6.5 * SS, 25.0 * SS, 5 * SS, 25 * SS, 45 * SS

    def sk(x, y):
        return x + (h / 2 - y) * k, y

    def hseg(y):
        return [sk(x0 + 2 * SS, y), sk(x0 + 2 * SS + t / 2, y - t / 2), sk(x1 - 2 * SS - t / 2, y - t / 2), sk(x1 - 2 * SS, y), sk(x1 - 2 * SS - t / 2, y + t / 2), sk(x0 + 2 * SS + t / 2, y + t / 2)]

    def vseg(x, a, b):
        g = 1.2 * SS
        a, b = a + g, b - g
        return [sk(x, a), sk(x + t / 2, a + t / 2), sk(x + t / 2, b - t / 2), sk(x, b), sk(x - t / 2, b - t / 2), sk(x - t / 2, a + t / 2)]

    shape = {"a": hseg(y0), "g": hseg(ym), "d": hseg(y1), "f": vseg(x0, y0, ym), "b": vseg(x1, y0, ym), "e": vseg(x0, ym, y1), "c": vseg(x1, ym, y1)}
    for on in SEGS:
        im = clear(w, h)
        d = ImageDraw.Draw(im)
        for s, q in shape.items():
            if s not in on:
                d.polygon(q, fill=(70, 12, 12, 255))
        lit = clear(w, h)
        for s in on:
            ImageDraw.Draw(lit).polygon(shape[s], fill=(255, 40, 30, 255))
        im.alpha_composite(lit.filter(ImageFilter.GaussianBlur(2.6 * SS)))
        im.alpha_composite(lit)
        hot = clear(w, h)
        for s in on:
            ImageDraw.Draw(hot).polygon(shape[s], fill=(255, 170, 140, 150))
        m = hot.getchannel("A").filter(ImageFilter.MinFilter(5)).filter(ImageFilter.GaussianBlur(1.2 * SS))
        hot.putalpha(ImageChops.multiply(m, lit.getchannel("A")))
        im.alpha_composite(hot)
        fr.append(down(im, DIG_W, DIG_H))
    return stack(fr)


def stack(frames):
    w, h = frames[0].size
    strip = clear(w, h * len(frames))
    for k, f in enumerate(frames):
        strip.paste(f, (0, k * h))
    return strip


def text_strip(w, h, rows, size, col, xs=None, path=FONT_SEMI):
    """One frame per row of words, each word centred on its x."""
    fr = []
    for words in rows:
        p = Print(w, h)
        for x, s in zip(xs or [w / 2], words):
            p.text((x, h / 2), s, size, col, track=0.4, path=path, weight=None)
        fr.append(p.flat())
    return stack(fr)


def led_pair():
    """The status lamp, off and on (32 px frame: with the 18 px led_glow.py adds, it ends where the pads do)."""
    n = 32
    out = []
    for on in (False, True):
        big = clear(n * SS, n * SS)
        c = n * SS / 2
        if on:
            g = clear(n * SS, n * SS)
            ImageDraw.Draw(g).ellipse([c - 9 * SS, c - 9 * SS, c + 9 * SS, c + 9 * SS], fill=(255, 40, 30, 210))
            big.alpha_composite(g.filter(ImageFilter.GaussianBlur(2.6 * SS)))
            d = ImageDraw.Draw(big)
            for i in range(10):
                r = 7.6 * SS * (1 - i / 12.0)
                d.ellipse([c - r, c - r, c + r, c + r], fill=rgba(mix((255, 44, 34), (255, 226, 206), i / 9.0)))
        out.append(down(big, n, n))
    return out


def wordmark(height, col):
    """DUSTZ in heavy capitals, its last letter coming apart into dust."""
    k, rng = 4, __import__("random").Random(33)
    f = ImageFont.truetype(FONT_BLACK, int(height * 1.36 * k))
    adv = [f.getlength(ch) * 1.03 for ch in "DUSTZ"]
    wz = int(sum(adv))
    m = Image.new("L", (wz + int(height * 1.1 * k), int(height * 1.5 * k)), 0)
    d = ImageDraw.Draw(m)
    base, x = height * 1.25 * k, 0.0
    for ch, a in zip("DUSTZ", adv):
        d.text((x, base), ch, font=f, fill=255, anchor="ls")
        x += a
    zx, top = wz - adv[4], base - height * k
    for _ in range(110):                                       # specks taken out of the Z ...
        t = 0.45 + 0.55 * rng.random()
        q = rng.uniform(0.012, 0.030) * height * k * (0.5 + t)
        px, py = zx + adv[4] * (0.25 + 0.78 * t), top + rng.random() * height * k
        if rng.random() < t * 0.6:
            d.ellipse([px - q, py - q, px + q, py + q], fill=0)
    for _ in range(70):                                       # ... and blown off to the right
        t = rng.random() ** 1.2
        q = rng.uniform(0.012, 0.042) * height * k * (1.1 - 0.7 * t)
        px, py = wz + t * height * 1.0 * k, top + (rng.random() * (1 - 0.35 * t) - 0.02 * t) * height * k
        d.ellipse([px - q, py - q, px + q, py + q], fill=255)
    m = m.crop(m.getbbox())
    m = down(m, max(1, m.width // k), max(1, m.height // k))
    im = Image.new("RGBA", m.size, (*col, 255))
    im.putalpha(m)
    return im
