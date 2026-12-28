"""What Frank's and Wren's MPC pages share, in the site's Neon scheme: the colors, printed text, the
CRT ground, the knob filmstrip, the header and the footer. One file, the same in both repositories.

Settled 2026-12-28, from the mockup direction C, "Neon with the characters". Each plugin's own
drawing (Frank's body, Wren's birds) is in its tools/make_art.py. Everything takes page pixels and is
drawn at SS times size on img, then scaled down by the caller.
"""
import math
import os
import re

from PIL import Image, ImageChops, ImageDraw, ImageFont

from crew_art import CREW

FONTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "fonts")
SS = 4                                     # supersampling

GROUND, LIT = "#0a0814", "#1c182e"         # the page, and its header, footer and section bars
INK, INK_2 = "#f4f2ff", "#c5c3d0"
LINE, HAIR = "#454058", "#272338"
CRT, CRT_DIM = "#130f22", "#3a3452"
ON = "#120f20"                             # the ink printed on a bright shape
RED, BLUE, GREEN, TEAL, PLUM, ORANGE = "#ff7f6f", "#92adff", "#a6e36b", "#52ddf0", "#e39af8", "#ffb454"

# The page file's font height is most likely the whole line, as in JUCE, and Titillium Web's line is
# 1.521 times its em. Sizes here are ems, as the mockup drew them; live() gives the page file's number.
TITILLIUM_LINE = (1133 + 388) / 1000

def live(em):
    return round(em * TITILLIUM_LINE, 1)

# The current Sample Found icon, from samplefound.com: its bars, then its pad, on a 100 x 100 grid
SF_DARK, SF_BARS, SF_PAD = "#33302a", "#ecede9", "#ff87b9"
SF_BAR_BOXES = [(7.1, 46.1, 19.8, 77.4, 3), (29.6, 22.6, 42.3, 93, 2.8), (52.1, 55.9, 64.8, 83.2, 2.9)]
SF_PAD_BOX = (61.6, 7, 92.8, 38.2, 6.8)


def s(v):
    return int(round(v * SS))


def oswald(px):
    font = ImageFont.truetype(os.path.join(FONTS, "oswald-latin.woff2"), px * SS)
    return font


def plex(px):
    return ImageFont.truetype(os.path.join(FONTS, "ibm-plex-mono-500-latin.woff2"), px * SS)


def text(d, box, words, font, fill, align="l", spacing=0.0):
    """One line in box (x, y, w, h), centered on its height by the font's whole line, as a browser
    does. align l, m or r; spacing in em."""
    x, y, w, h = box
    asc, desc = font.getmetrics()
    base = (y + h / 2) * SS + (asc - desc) / 2
    gap = spacing * font.size
    total = font.getlength(words) + gap * len(words)
    cx = x * SS + (0 if align == "l" else (w * SS - total) / 2 if align == "m" else w * SS - total)
    if not gap:
        d.text((cx, base), words, font=font, fill=fill, anchor="ls")
        return
    for c in words:
        d.text((cx, base), c, font=font, fill=fill, anchor="ls")
        cx += font.getlength(c) + gap


def label(d, box, words, px, fill, align="l"):
    text(d, box, words, plex(px), fill, align, 0.02)


def rect(d, box, fill=None, outline=None, width=1):
    x, y, w, h = box
    d.rectangle([s(x), s(y), s(x + w) - 1, s(y + h) - 1], fill=fill, outline=outline, width=s(width) if outline else 0)


def rgb(c):
    return tuple(int(c[i:i + 2], 16) for i in (1, 3, 5))


def crt(img, box):
    """The screen's ground: lighter toward the middle, a dark line in every three pixels."""
    x, y, w, h = box
    dark = rgb(CRT)
    light = tuple(v * 0.93 + 255 * 0.07 for v in dark)
    rx, ry = w / 2 * math.sqrt(2), h * 0.6 * math.sqrt(2)
    tile = Image.new("RGB", (w, h))
    px = tile.load()
    for j in range(h):
        k = 0.84 if (h - 1 - j) % 3 == 0 else 1
        for i in range(w):
            t = min(1, math.hypot((i + .5 - w / 2) / rx, (j + .5 - h * 0.4) / ry) / 0.75)
            px[i, j] = tuple(int(round((a + (b - a) * t) * k)) for a, b in zip(light, dark))
    img.paste(tile.resize((w * SS, h * SS), Image.NEAREST), (s(x), s(y)))


def bezier(d):
    """An SVG path of M, L, H, V, Q and Z, absolute, as a list of polygons."""
    out, pts, cur = [], [], (0, 0)
    for op, args in re.findall(r"([MLHVQZ])([^MLHVQZ]*)", d):
        n = [float(v) for v in re.findall(r"-?\d*\.?\d+", args)]
        if op == "Z":
            out.append(pts)
            pts = []
        elif op == "H":
            pts.extend((v, cur[1]) for v in n)
        elif op == "V":
            pts.extend((cur[0], v) for v in n)
        elif op == "Q":
            for i in range(0, len(n), 4):
                (x0, y0), (x1, y1, x2, y2) = pts[-1], n[i:i + 4]
                for k in range(1, 17):
                    t = k / 16
                    pts.append(((1 - t) ** 2 * x0 + 2 * t * (1 - t) * x1 + t * t * x2,
                                (1 - t) ** 2 * y0 + 2 * t * (1 - t) * y1 + t * t * y2))
        else:
            pts.extend(zip(n[::2], n[1::2]))
        if pts:
            cur = pts[-1]
    if pts:
        out.append(pts)
    return out


def clear_strip(size, frames):
    return Image.new("RGBA", (size[0], size[1] * frames), (0, 0, 0, 0))


def shrink(shape, color, size):
    """A drawn mask (L, at SS times size) as a flat color with soft edges and no dark fringe."""
    out = Image.new("RGBA", size, color)
    out.putalpha(shape.resize(size, Image.LANCZOS))
    return out


def knob_strip(size, frames, color):
    """The whole knob, that many frames from -135 to +135 degrees, on transparency: its track, the arc
    up to its value, the face and the pointer."""
    big, c, r = size * SS, size * SS / 2, size / 2
    w = max(4, size * .07)
    out = clear_strip((size, size), frames)

    def mask(draw):
        m = Image.new("L", (big, big), 0)
        draw(ImageDraw.Draw(m))
        return m


    ring = [c - (r - 1) * SS, c - (r - 1) * SS, c + (r - 1) * SS - 1, c + (r - 1) * SS - 1]

    def arc(a, b):
        return mask(lambda d: d.arc(ring, a - 90, b - 90, fill=255, width=s(w)))

    track = shrink(arc(-135, 135), LINE, (size, size))
    face = mask(lambda d: d.ellipse([c - r * .7 * SS, c - r * .7 * SS, c + r * .7 * SS - 1, c + r * .7 * SS - 1], fill=255))
    for i in range(frames):
        a = -135 + 270 * i / (frames - 1)
        ux, uy = math.sin(math.radians(a)), -math.cos(math.radians(a))
        hw = max(4, size * .065) / 2 * SS
        r0, r1 = r * .2 * SS, r * .62 * SS
        hand = mask(lambda d: d.polygon([(c + ux * q - uy * e, c + uy * q + ux * e)
                                         for q, e in ((r0, hw), (r1, hw), (r1, -hw), (r0, -hw))], fill=255))
        lit = ImageChops.lighter(arc(-135, max(a, -134)), ImageChops.subtract(face, hand))
        frame = track.copy()
        frame.alpha_composite(shrink(lit, color, (size, size)))
        frame.alpha_composite(shrink(hand, ON, (size, size)))
        out.paste(frame, (0, i * size))
    return out


def crew_symbol(d, name, x, y, size, color, ground):
    """The crew symbol on its whole 100 x 100 grid, size pixels wide, its holes in the ground's color."""
    for fill, shapes in (color, CREW[name]["shapes"]), (ground, CREW[name].get("holes", [])):
        for shape in shapes:
            d.polygon([(s(x) + float(a) * size * SS / 100, s(y) + float(b) * size * SS / 100)
                       for a, b in (p.split() for p in shape.split("|"))], fill=fill)


def header(d, name, line, line_x):
    """52 pixels tall: the crew symbol, the name, their line, then Sample Found and its icon."""
    rect(d, (0, 0, 1280, 52), LIT)
    rect(d, (0, 52, 1280, 1), LINE)
    rect(d, (0, 0, 52, 52), CREW[name]["dark"])
    crew_symbol(d, name, 8, 8, 36, CREW[name]["bright"], CREW[name]["dark"])
    text(d, (68, 0, 100, 52), name, oswald(32), INK)
    label(d, (line_x, 1, 330, 52), line, 15, INK_2)
    text(d, (1040, 0, 176, 52), "Sample Found", oswald(23), INK, "r")
    rect(d, (1228, 0, 52, 52), SF_DARK)
    k = 52 / 100 * .76
    for boxes, color in ((SF_BAR_BOXES, SF_BARS), ([SF_PAD_BOX], SF_PAD)):
        for a, b, a2, b2, r in boxes:
            d.rounded_rectangle([(1228 + 6.24 + a * k) * SS, (6.24 + b * k) * SS, (1228 + 6.24 + a2 * k) * SS, (6.24 + b2 * k) * SS],
                                radius=r * k * SS, fill=color)


def footer(d, words):
    rect(d, (0, 588, 1280, 1), LINE)
    rect(d, (0, 589, 1280, 39), LIT)
    label(d, (16, 588, 1248, 40), words, 15, INK_2)
