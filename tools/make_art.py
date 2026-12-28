#!/usr/bin/env python3
"""Draw Wren's MPC page artwork into vst/build/skin/.../Plugin Skins/.

    tools/make_art.sh          (runs this in Docker, where Pillow is)

Since 1.0 the page is mockup C, "Neon with the characters": each pad is a bird on a wire, colored by
the kind of chord. This draws the background (everything printed: header, wires, pad numbers, labels,
rules, footer), the knobs' filmstrips, a bird filmstrip per pad with a frame per chord class, the
SUS, COLOR and FLIP cells' filmstrips, Learn, and since 1.1 the Arp tab's background and Hold. What it
shares with Frank's page is tools/neon.py, and the Sounds mode tile and Track Edit icon in Plugin
Skins/browser_images/ are tools/crew_art.py's.
Positions come from tools/layout.py, shared with the page definition. Shapes are drawn at SS times
size and scaled down for antialiasing.
"""
import math
import os
import sys

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from crew_art import soundsmode, trackedit  # noqa: E402
from layout import *  # noqa: E402,F401,F403
from neon import (CRT, GROUND, HAIR, INK, INK_2, LINE, LIT, ON, SS, bezier, clear_strip, crt, footer, header,  # noqa: E402
                  knob_strip, label, oswald, rect, s, shrink, text)

OUT = sys.argv[1] if len(sys.argv) > 1 else "/w/vst/build/skin/Sample Found - VST - Wren/Plugin Skins"

BODY = "M6 30Q2 14 16 9Q28 4 40 10Q50 14 58 26L76 34L58 37Q48 46 30 45Q12 44 6 30Z"
WING = "M28 24Q42 20 54 30Q42 38 28 24Z"
CREST = "M12 11Q6 2 12 -4Q14 3 21 6Z"
BEAK, OPEN_BEAK = "M6 22L-9 19L5 29Z", "M5 19L-9 12L6 23ZM6 24L-8 26L6 29Z"


def wire(x, y):
    """The wire's height at page x, on a row whose top is y: a shallow curve, lowest in the middle."""
    t = (x - PAD_X0) / (4 * PAD_PITCH)
    return y + 85 + 14 * t * (1 - t)


def bird_mask(p):
    """Pad p's bird, in its frame, as a mask: sixteen of one family, by facing, size, crest and beak."""
    c = p % 4
    fx = (-1 if p in (2, 5, 7, 11, 12) else 1) * (1.12 if p % 3 == 0 else 1)
    fy = abs(fx)
    feet_x = PAD_W // 2 + (-6, 8, 2, -8)[(p * 7) % 4] - BIRD_X
    feet_y = 86 + 3 * math.sin(math.pi * (c + .5) / 4) - BIRD_Y
    at = lambda x, y: ((feet_x + fx * (x - 34)) * SS, (feet_y + fy * (y - 56)) * SS)
    m = Image.new("L", (BIRD_W * SS, BIRD_H * SS), 0)
    d = ImageDraw.Draw(m)
    r = 1.75 * fy * SS
    for x in (28, 38):
        (x0, y0), (x1, y1) = at(x, 44), at(x, 56)
        d.rounded_rectangle([x0 - r, y0 - r, x1 + r, y1 + r], radius=r, fill=255)
    for path in ([CREST] if p % 4 == 1 else []) + [BODY, BEAK if p % 5 else OPEN_BEAK]:
        for shape in bezier(path):
            d.polygon([at(*q) for q in shape], fill=255)
    inner = Image.new("L", m.size, 0)
    d = ImageDraw.Draw(inner)
    ex, ey = at(16, 21)
    d.ellipse([ex - 3.4 * fy * SS, ey - 3.4 * fy * SS, ex + 3.4 * fy * SS, ey + 3.4 * fy * SS], fill=255)
    d.polygon([at(*q) for q in bezier(WING)[0]], fill=255)
    box = m.getbbox()
    if box[0] == 0 or box[1] == 0 or box[2] == m.width or box[3] == m.height:
        sys.exit("pad %d's bird leaves its frame: %s of %s" % (p + 1, box, m.size))
    return m, inner


def bird_strip(p):
    """A frame per chord class in CLASSES order; the plugin sets each pad's class parameter to the middle
    of its frame's share of the range. The last frame, before Learn, is the empty wire."""
    out = clear_strip((BIRD_W, BIRD_H), len(CLASSES))
    body, inner = bird_mask(p)
    for k, cls in enumerate(CLASSES):
        if cls in CLASS_COLOR:
            frame = shrink(body, CLASS_COLOR[cls], (BIRD_W, BIRD_H))
            frame.alpha_composite(shrink(inner, CRT, (BIRD_W, BIRD_H)))
            out.paste(frame, (0, k * BIRD_H))
    return out


def draw_cell(d, ox, k, frame):
    """Family k's cell (SUS, COLOR, FLIP) in one of its looks (layout.cell_state), at page x `ox`: the word and one
    square per version the family offers the held pad's chord. Idle, no pad held: dim. Held: in Wren's color. Playing:
    the cell filled, the step's square filled."""
    state, n, step = cell_state(frame)
    on = state == "playing"
    if state == "idle" and FAMILIES[k] == "FLIP":
        n = 3
    rect(d, (ox, 0, CELL_W, CELL_H), ACCENT if on else LIT)
    ink = ON if on else ACCENT if state == "held" else INK_2
    label(d, (ox + 14, 0, 90, CELL_H), FAMILIES[k], 20, ink)
    for q in range(n):
        rect(d, (ox + 90 + q * 16, 20, 12, 12), fill=ON if on and q == step else None, outline=LINE if state == "idle" else ink, width=2)


def section(d, name, y):
    rect(d, (BANK_X0 + 1, y, W - BANK_X0 - 1, 28), LIT)
    text(d, (BANK_X0 + 14, y, 300, 28), name, oswald(18), INK)
    rect(d, (BANK_X0, y + 28, W - BANK_X0, 1), HAIR)


def banks(d):
    """The first tab's right column: Chords, Play and Key."""
    for i, (name, y, ctls) in enumerate(BANKS):
        if i:
            rect(d, (BANK_X0, y - 1, W - BANK_X0, 1), LINE)
        section(d, name, y)
        for k, ctl in enumerate(ctls):
            if k and ctl:
                rect(d, (BANK_X0 + k * COL, y + 29, 1, 149), HAIR)
    for words, box in LABELS:
        label(d, box, words, 15, INK_2, "m")
    for i, (_, words, (_, y, _, h)) in enumerate(READOUTS):
        label(d, (READOUT_LABEL_X, y, 60, h), words, 15, INK_2)
        if i:
            rect(d, (READOUT_LABEL_X, y - 3, 226, 1), HAIR)


def arp(d):
    """The Arp tab's right column. Hold is a button of its own (hold_button)."""
    section(d, "Arp", ARP_Y)
    for k in range(1, 4):
        rect(d, (BANK_X0 + k * COL, ARP_Y + 29, 1, 230), HAIR)
    rect(d, (BANK_X0, ARP_Y + 259, W - BANK_X0, 1), LINE)
    for words, box in ARP_LABELS + [(HOLD_LINE, HOLD_LINE_BOX)]:
        label(d, box, words, 15, INK_2, "m")


def background(column):
    """A tab's background: all of it the same but the right column, which column draws."""
    img = Image.new("RGB", (W * SS, H * SS), GROUND)
    d = ImageDraw.Draw(img)
    header(d, "Wren", HEADER_LINE, HEADER_LINE_X)
    footer(d, FOOTER)
    for k in range(3):   # idle, under the live cells, so a cell MPC does not draw still reads as idle
        rect(d, (cell_box(k)[0] - 1, 0, 1, 52), LINE)
        draw_cell(d, cell_box(k)[0], k, 0)
    rect(d, (941, 0, 1, 52), LINE)

    rect(d, (PAD_X0 - 1, 52, 1, 536), LINE)
    crt(img, (PAD_X0, 53, 4 * PAD_PITCH, 535))
    for r, y in enumerate(ROW_Y):
        if r:
            rect(d, (0, y, PAD_X0 + 4 * PAD_PITCH, 1), LINE)
        xs = [PAD_X0 + i * 4 for i in range(PAD_PITCH + 1)]
        d.polygon([(x * SS, (wire(x, y) - 1.25) * SS) for x in xs] + [(x * SS, (wire(x, y) + 1.25) * SS) for x in reversed(xs)], fill=INK_2)
    for p in range(16):
        x, y, _, _ = pad_box(p)
        label(d, (x + 10, y + 4, 50, 22), "A%02d" % (p + 1), 15, INK_2)

    rect(d, (BANK_X0, 52, 1, 536), LINE)
    column(d)
    return img.resize((W, H), Image.LANCZOS)


def learn_button(look):
    """Learn: "new", solid, the one lit thing on the page until something is learned; "learned", an outline;
    "on", in the page's brightest ink while Wren listens for pads 1 to 8."""
    _, _, w, h = LEARN_BTN
    img = Image.new("RGB", (w * SS, h * SS), {"new": ACCENT, "learned": GROUND, "on": INK}[look])
    d = ImageDraw.Draw(img)
    if look == "learned":
        rect(d, (0, 0, w, h), outline=ACCENT, width=2)
    text(d, (0, 0, w, h), "Learning" if look == "on" else "Learn", oswald(28), ACCENT if look == "learned" else ON, "m")
    return img.resize((w, h), Image.LANCZOS)


def hold_button(on):
    _, _, w, h = HOLD_BTN
    img = Image.new("RGB", (w * SS, h * SS), ACCENT if on else GROUND)
    d = ImageDraw.Draw(img)
    rect(d, (0, 0, w, h), outline=ACCENT, width=2)
    text(d, (0, 0, w, h), "Hold", oswald(34), ON if on else ACCENT, "m")
    return img.resize((w, h), Image.LANCZOS)


def learn_strip():
    _, _, w, h = LEARN_BTN
    img = Image.new("RGB", (w, h * LEARN_FRAMES))
    new, learned = learn_button("new"), learn_button("learned")
    for k in range(LEARN_FRAMES):
        img.paste(learned if k else new, (0, k * h))
    return img


def cell_strip(k):
    """Family k's cell, every look stacked as a filmstrip of CELL_FRAMES frames; the plugin sets the cell's look
    parameter to the middle of its frame's share (render_vst.c)."""
    img = Image.new("RGB", (CELL_W, CELL_H * CELL_FRAMES))
    for frame in range(CELL_FRAMES):
        f = Image.new("RGB", (CELL_W * SS, CELL_H * SS))
        draw_cell(ImageDraw.Draw(f), 0, k, frame)
        img.paste(f.resize((CELL_W, CELL_H), Image.LANCZOS), (0, frame * CELL_H))
    return img


def main():
    os.makedirs(os.path.join(OUT, "browser_images"), exist_ok=True)   # lower case, exact: MPC's file system is case-sensitive
    art = {"bg.png": background(banks), "bg_arp.png": background(arp), "hold_on.png": hold_button(True), "hold_off.png": hold_button(False),
           "browser_images/soundsmode.png": soundsmode("Wren"), "browser_images/trackedit.png": trackedit("Wren"),
           "learn.png": learn_strip(), "learn_on.png": learn_button("on"),
           "learn_tap.png": Image.new("RGBA", LEARN_BTN[2:], (0, 0, 0, 0)), "cell_tap.png": Image.new("RGBA", (CELL_W, CELL_H), (0, 0, 0, 0))}
    for k, fam in enumerate(FAMILIES):
        art["cell_%s.png" % fam.lower()] = cell_strip(k)
    for dial in {strip_name(dl): dl for dl in DIALS + ARP_DIALS}.values():
        art[strip_name(dial)] = knob_strip(dial["size"], knob_frames(dial), ACCENT)
    for p in range(16):
        art["bird_%02d.png" % (p + 1)] = bird_strip(p)
    total = 0
    for name, im in art.items():
        im.save(os.path.join(OUT, name), optimize=True)
        total += im.width * im.height * 4
        print("  %-30s %4d x %-5d %7d bytes" % (name, im.width, im.height, os.path.getsize(os.path.join(OUT, name))))
    print("  decoded, at four bytes a pixel: %.1f MB" % (total / 1e6))


if __name__ == "__main__":
    main()
