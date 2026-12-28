#!/usr/bin/env python3
"""Put the page together as MPC would draw it, for a look before a device test.

    docker run ... render-art python3 tools/preview.py <Plugin Skins dir> <out.png> [<values> <font dir> [<tab>]]

With no values the knobs are spread over their sweep and the birds over the classes. <values> is a file
of "parameter|name|text|value" lines, as the plugin reports them, and <font dir> holds Titillium Web's
400, 600 and 700 (titillium-web-latin-<weight>-normal.woff2), for the text MPC writes.
<tab> is the tab to draw, 1 unless given.
"""
import json
import os
import re
import sys

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from neon import TITILLIUM_LINE  # noqa: E402

SKIN, OUT = sys.argv[1], sys.argv[2]
values = {}
if len(sys.argv) > 3:
    for line in open(sys.argv[3]):
        k, _, words, v = line.rstrip("\n").split("|")
        values[int(k)] = (words, float(v))
WEIGHT = {"Regular": 400, "SemiBold": 600, "Bold": 700}

# read from the page file itself, so what is seen is what MPC is told
page = json.load(open(os.path.join(SKIN, "TUI.json")))["pageData"]
tab = page["tabs"][int(sys.argv[5]) - 1 if len(sys.argv) > 5 else 0]["componentName"]
defs = {c["key"]: c["value"] for c in page["componentDefinitions"]["localComponentDefinitions"]}
img = Image.open(os.path.join(SKIN, defs[tab]["backgroundData"]["focussed"]["image"])).convert("RGBA")
d = ImageDraw.Draw(img)
box = lambda c: [int(v) for v in c["bounds"]["bounds"].split()]
for placed in defs[tab]["componentsData"]:
    x, y, _, _ = box(placed)
    param = int(re.search(r"\d+", placed["handle remapping"]["map"][0]["value"]).group())
    words, v = values.get(param, ("", ((param * 37) % 100) / 100 if not values else 0))
    for c in defs[placed["componentData"]["type"]]["componentsData"]:
        kind, data = c["componentData"]["type"], c["componentData"]["data"]
        cx, cy, w, h = box(c)
        if kind == "Knob":
            strip = Image.open(os.path.join(SKIN, data["filmStrip"])).convert("RGBA")
            f = min(data["numFrames"] - 1, int(v * data["numFrames"]))
            img.alpha_composite(strip.crop((0, f * h, w, (f + 1) * h)), (x + cx, y + cy))
        elif kind == "Button":
            img.alpha_composite(Image.open(os.path.join(SKIN, data["onImage" if v >= .5 else "offImage"])).convert("RGBA"), (x + cx, y + cy))
        elif kind == "Label" and words and len(sys.argv) > 4:
            style = data["textStyle"]
            font = ImageFont.truetype(os.path.join(sys.argv[4], "titillium-web-latin-%d-normal.woff2" % WEIGHT[style["font"]["style"]]),
                                      style["font"]["height"] / TITILLIUM_LINE)
            asc, desc = font.getmetrics()
            wide = font.getlength(words)
            left = x + cx + ((w - wide) / 2 if "horizontallyCentred" in style["justification"] else 0)
            if wide > w:
                print("wider than its box: %s, %.0f of %d" % (words, wide, w))
            d.text((left, y + cy + h / 2 + (asc - desc) / 2), words, font=font, fill="#" + style["colour"][2:], anchor="ls")
img.convert("RGB").save(OUT)
print("wrote", OUT)
