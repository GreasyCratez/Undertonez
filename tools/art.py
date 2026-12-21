"""Undertonez artwork that is not part of the rendered panel, drawn from code (Pillow + NumPy).

The strings behind the window (one film strip of a string sounding at sixteen strengths, one of the bridge at its
twenty-four places, both shared by all eight strings), the window's inside, the step lights' glow, the small pictures of the choices (LFO shapes, filter curves) and the Sounds mode
tile's background. The panel itself is tools/panel_paint.py + tools/render_plates.py.
"""
import math
from functools import lru_cache
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import panel_geom as G

HERE = Path(__file__).resolve().parent
BONE = (238, 228, 204)
NEON = (255, 178, 96)             # live values
GLOW = (255, 120, 40)             # a sounding string's own colour
LEVEL_FRAMES = 16
STEP_PAD, STEP_H = 26, 52         # the step strip reaches this far left of the first light; its height


@lru_cache(None)
def font(size, kind="semi"):
    name = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf",
            "black": "TitilliumWeb-Black.ttf", "bold": "TitilliumWeb-Bold.ttf"}[kind]
    return ImageFont.truetype(str(HERE / "fonts" / name), size)


def text(im, xy, s, size=24, col=BONE, anchor="lm", kind="semi", track=0.0):
    d = ImageDraw.Draw(im)
    f = font(size, kind)
    if not track:
        d.text(xy, s, font=f, fill=col, anchor=anchor)
        return
    widths = [d.textlength(ch, font=f) for ch in s]
    total = sum(widths) + track * (len(s) - 1)
    x, y = xy
    x -= total / 2 if anchor[0] == "m" else total if anchor[0] == "r" else 0
    for ch, w in zip(s, widths):
        d.text((x, y), ch, font=f, fill=col, anchor="l" + anchor[1])
        x += w + track


def strip(frames):
    w, h = frames[0].size
    im = Image.new("RGBA", (w, h * len(frames)))
    for i, f in enumerate(frames):
        im.paste(f, (0, i * h))
    return im


# ---- the strings ---------------------------------------------------------------------------------------------------
BRASS, BRASS_HI, BRASS_LO = (150, 116, 60), (226, 192, 120), (66, 49, 24)
OCTAVES = (1, 2, 4, 8, 16)


def bed(w=G.STR_W, h=G.STR_H):
    """One string's bed, opaque: dark felt, a fret line at every divider (the octaves in brass), the nut, the tail
    pin and the resting string. The bridge strip covers a string's far side with this same picture."""
    yy = np.arange(h, dtype=np.float32)[:, None] / (h - 1.0)
    k = 1.0 - 0.55 * (2 * yy - 1) ** 2                         # a shallow trough
    rgb = np.concatenate([24 * k + 4, 17 * k + 3, 13 * k + 3], -1)[:, None, :].repeat(w, 1)
    im = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB").convert("RGBA")
    d = ImageDraw.Draw(im)
    d.line([0, 0, w, 0], fill=(0, 0, 0, 255)); d.line([0, h - 1, w, h - 1], fill=(44, 34, 24, 255))
    for n in range(1, G.DIVS + 1):
        x = int(round(G.string_stop(n)))
        octave = n in OCTAVES
        d.line([x, 5 if octave else 10, x, h - 6 if octave else h - 11], fill=((132, 100, 52) if octave else (58, 44, 28)) + (255,))
    cy = h // 2
    d.line([G.STR_NUT, cy, G.STR_END, cy], fill=(92, 80, 64, 255))                      # the string at rest
    d.rectangle([G.STR_NUT - 4, 5, G.STR_NUT, h - 6], fill=BRASS + (255,))               # the nut
    d.line([G.STR_NUT - 4, 5, G.STR_NUT - 4, h - 6], fill=BRASS_HI + (255,))
    d.ellipse([G.STR_END - 3, cy - 3, G.STR_END + 3, cy + 3], fill=BRASS + (255,))       # the tail pin
    d.point((G.STR_END - 1, cy - 1), fill=BRASS_HI + (255,))
    return im


def string(v, w=G.STR_W, h=G.STR_H):
    """The string sounding at strength v (0..1): it brightens and its swing blurs into a band of light. Drawn at full
    length; the bridge strip on top of it hides everything past the bridge."""
    s = 4
    W, H = w * s, h * s
    out = Image.new("RGBA", (W, H))
    cy, x0, x1 = (h // 2 + 0.5) * s, (G.STR_NUT + 1) * s, G.STR_END * s
    if v > 0:
        half = (2.5 + 9.0 * v) * s                              # the swing: nothing at the nut, full a little way along
        band = Image.new("RGBA", (W, H))
        ImageDraw.Draw(band).polygon([(x0, cy), (x0 + 26 * s, cy - half), (x1, cy - half), (x1, cy + half), (x0 + 26 * s, cy + half)],
                                     fill=GLOW + (int(215 * v ** 0.7),))
        out.alpha_composite(band.filter(ImageFilter.GaussianBlur(2.6 * s)))
        core = Image.new("RGBA", (W, H))
        ImageDraw.Draw(core).polygon([(x0, cy), (x0 + 26 * s, cy - half * 0.45), (x1, cy - half * 0.45), (x1, cy + half * 0.45),
                                      (x0 + 26 * s, cy + half * 0.45)], fill=(255, 176, 92, int(200 * v ** 0.8)))
        out.alpha_composite(core.filter(ImageFilter.GaussianBlur(1.4 * s)))
    wire = tuple(int(a + (b - a) * v ** 0.6) for a, b in zip((176, 158, 130), (255, 240, 212)))
    ImageDraw.Draw(out).line([x0, cy, x1, cy], fill=wire + (255,), width=int((1.3 + 0.9 * v) * s))
    return out.resize((w, h), Image.LANCZOS)


def string_strip():
    return strip([string(f / (LEVEL_FRAMES - 1.0)) for f in range(LEVEL_FRAMES)])


def bridge(n, w=G.STR_W, h=G.STR_H):
    """The brass bridge at divider n: left of it the string sounds, right of it the bed with the string at rest."""
    x = int(round(G.string_stop(n)))
    out = Image.new("RGBA", (w, h))
    out.paste(bed(w, h).crop((x, 0, w, h)), (x, 0))
    d = ImageDraw.Draw(out)
    d.rectangle([x + 4, 4, x + 6, h - 4], fill=(0, 0, 0, 110))                           # its shadow on the bed
    d.rounded_rectangle([x - 3, 2, x + 3, h - 3], radius=2, fill=BRASS + (255,))
    d.line([x - 2, 3, x - 2, h - 4], fill=BRASS_HI + (255,))
    d.line([x + 3, 4, x + 3, h - 4], fill=BRASS_LO + (255,))
    d.line([x - 2, h // 2, x + 2, h // 2], fill=(255, 236, 200, 255))                    # where the string crosses it
    return out


def bridge_strip():
    return strip([bridge(n) for n in range(1, G.DIVS + 1)])


def field():
    """The inside of the string window: a dark cabinet, each manual's caption, the eight beds, the masters' / 1."""
    x0, y0, x1, y1 = G.LAMP_GLASS
    w, h = x1 - x0, y1 - y0
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    u, v = xx / w - 0.5, yy / h - 0.5
    shade = 1.0 - 1.1 * (u * u + v * v)
    rgb = np.stack([13 * shade + 3, 9 * shade + 2, 7 * shade + 2], -1)
    im = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB").convert("RGBA")
    im.putalpha(Image.new("L", im.size, 236))                 # a little of the rendered glass shows through
    one = bed()
    for m, rows in enumerate(G.STR_ROWS):
        text(im, (12, G.STR_CAPTION[m]), "MANUAL " + "AB"[m], 22, (196, 142, 84), "lm", track=2.0)
        if m == 0:
            text(im, (w - 12, G.STR_CAPTION[m]), "LONGER = LOWER", 22, (120, 90, 58), "rm", "medium", track=1.0)
        for j, top in enumerate(rows):
            im.paste(one, (G.STR_X - x0, top - y0))
            if j == 0:
                text(im, (G.STR_VALUE[0] - x0 + G.STR_VALUE[1] / 2, top - y0 + G.STR_H / 2), "/ 1", 26, (150, 110, 68), "mm", "bold")
    return im


# ---- the step lights ----------------------------------------------------------------------------------------------
def step_strip():
    """Five frames: none lit, then the first to the fourth light of a row."""
    w = G.STEP_X[3] - G.STEP_X[0] + 2 * STEP_PAD
    frames = [Image.new("RGBA", (w, STEP_H))]
    s = 4
    for k in range(4):
        im = Image.new("RGBA", (w * s, STEP_H * s))
        cx, cy = (STEP_PAD + G.STEP_X[k] - G.STEP_X[0]) * s, (STEP_H / 2 - 2) * s
        halo = Image.new("RGBA", im.size)
        ImageDraw.Draw(halo).ellipse([cx - 22 * s, cy - 20 * s, cx + 22 * s, cy + 20 * s], fill=GLOW + (190,))
        im.alpha_composite(halo.filter(ImageFilter.GaussianBlur(6 * s)))
        r = G.STEP_R * s
        lens = Image.new("RGBA", im.size)
        dl = ImageDraw.Draw(lens)
        dl.ellipse([cx - r, cy - r * G.CT, cx + r, cy + r * G.CT], fill=(255, 150, 60, 255))
        dl.ellipse([cx - r * 0.6, cy - r * 0.62, cx + r * 0.45, cy + r * 0.3], fill=(255, 226, 170, 255))
        im.alpha_composite(lens.filter(ImageFilter.GaussianBlur(1.6 * s)))
        frames.append(im.resize((w, STEP_H), Image.LANCZOS))
    return strip(frames)


# ---- small pictures of the choices ------------------------------------------------------------------------------
def _rand(i):
    x = (i * 2654435761 + 12345) & 0xffffffff
    x ^= x >> 16; x = (x * 0x7feb352d) & 0xffffffff; x ^= x >> 15
    return (x & 0xffff) / 32767.5 - 1


def curve_icon(ys, size, colour, steps=False):
    s = 4
    im = Image.new("RGBA", (size * s, size * s))
    d = ImageDraw.Draw(im)
    n = len(ys)
    lo, hi = min(min(ys), 0), max(max(ys), 1e-6)
    pad = 8 * s
    pts = [(pad + i * (size * s - 2 * pad) / (n - 1), size * s - pad - (y - lo) / (hi - lo) * (size * s - 2 * pad)) for i, y in enumerate(ys)]
    if steps:
        pts = [q for a, b in zip(pts, pts[1:]) for q in (a, (b[0], a[1]))] + [pts[-1]]
    d.line(pts, fill=colour + (255,), width=int(2.2 * s), joint="curve")
    return im.resize((size, size), Image.Resampling.LANCZOS)


def icons(kind, size, colour):
    """A film strip of pictures, one per choice of the parameter `kind`."""
    f = []
    if kind == "lshape":
        m = 64
        tri = lambda p: 4 * p if p < 0.25 else 2 - 4 * p if p < 0.75 else 4 * p - 4
        f = [curve_icon([math.sin(2 * math.pi * i / m) for i in range(m + 1)], size, colour),
             curve_icon([tri(i / m) for i in range(m + 1)], size, colour),
             curve_icon([1 - 2 * ((2 * i / m) % 1) for i in range(m + 1)], size, colour),
             curve_icon([1.0 if (2 * i / m) % 1 < 0.5 else -1.0 for i in range(m + 1)], size, colour),
             curve_icon([_rand(k + 3) for k in range(7)], size, colour, steps=True),
             curve_icon([sum(math.sin(2 * math.pi * (a * i / m + b)) * c for a, b, c in ((1, .1, .6), (2.3, .4, .3), (3.7, .7, .2))) for i in range(m + 1)], size, colour)]
    elif kind == "ftype":
        m = 48
        lp = lambda u: (1 + 0.7 * math.exp(-((u - 0.5) / 0.08) ** 2)) / math.sqrt(1 + (u / 0.55) ** 8)
        f = [curve_icon([0.5] * 3, size, tuple(int(c * 0.5) for c in colour)),
             curve_icon([lp(i / m) for i in range(m + 1)], size, colour),
             curve_icon([math.exp(-((i / m - 0.5) / 0.13) ** 2) for i in range(m + 1)], size, colour)]
    return strip(f)


# ---- the Sounds mode tile ------------------------------------------------------------------------------------------
def tile_art(w=810, h=330):
    """Background for the Sounds mode tile: the eight strings sounding, each to its bridge, on ember running into oxblood."""
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    u, v = xx / w, yy / h
    a, b, c = (np.array(k, np.float32) for k in ((176, 74, 22), (118, 34, 30), (250, 170, 70)))
    rgb = a[None, None, :] * (1 - u)[:, :, None] + b[None, None, :] * u[:, :, None]
    rgb = rgb * (1 - 0.42 * v)[:, :, None] + c[None, None, :] * (0.30 * (1 - u) * (1 - v))[:, :, None]
    im = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB").convert("RGBA")
    glow = Image.new("RGBA", im.size)
    d = ImageDraw.Draw(glow)
    rows = [(1, 0.8), (2, 1.0), (3, 0.8), (4, 0.7), (1, 0.6), (2, 0.9), (5, 0.7), (6, 0.8)]
    ends = []
    for i, (n, lv) in enumerate(rows):
        y = 34 + i * (h - 68) / 7.0
        x = 40 + (w - 110) * (0.16 + 0.84 * math.log2(n) / math.log2(8))
        d.rectangle([30, y - 2 - 7 * lv, x, y + 2 + 7 * lv], fill=(255, 190, 110, int(150 * lv)))
        ends.append((x, y))
    im.alpha_composite(glow.filter(ImageFilter.GaussianBlur(6)))
    d = ImageDraw.Draw(im)
    for x, y in ends:
        d.line([30, y, w - 30, y], fill=(96, 44, 26, 255), width=2)
        d.line([30, y, x, y], fill=(255, 238, 206, 255), width=3)
        d.rounded_rectangle([x - 5, y - 15, x + 5, y + 15], radius=3, fill=BRASS_HI + (255,), outline=BRASS_LO + (255,))
    d.rectangle([22, 18, 30, h - 18], fill=BRASS_HI + (255,), outline=BRASS_LO + (255,))
    return im.convert("RGB")
