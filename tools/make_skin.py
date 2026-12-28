#!/usr/bin/env python3
"""Write Wren's MPC page definition (TUI.json, Q-Links.json, version.xml) into vst/build/skin/.

    python3 tools/make_skin.py

The artwork is drawn by tools/make_art.py into the same folder; both read tools/layout.py, so the
controls MPC places here sit exactly over what the artwork prints. The format is the one Generate's
page proved on the One+ (tools/make_skin.py), read off Akai's own pages: the
Decimator for a knob and a page background, Electric for one Q-Link area per bank.

Two things here were new in 0.1 and proved on the device then:
- A pad is a Label with no knob, bound to that pad's voicing parameter: its value text is the
  chord's name, and a tap focuses it so the main wheel steps the voicing.
- A pad's chord class is a knob filmstrip with a frame per class, bound to a parameter the plugin
  sets itself, and it ignores touches so the pad above it takes them. It was a color bar until 1.0,
  and is a bird on a wire since.
Since 0.7 the header holds the SUS, COLOR and FLIP cells (Render versions): each a filmstrip of its
looks bound to a parameter the plugin sets, as a bird is, under a clear Button like Learn's that
takes the tap.
Since 1.1 there is a second tab, Arp: the same header, rows and birds, with the arp in the right column.
Two tabs in one page file were proved on the One+ by Generate 1.1.2's lane test, 2026-11-12.

MPC finds a page by its folder's name, "<vendor> - VST - <plugin name>", which is the plugin's own folder.
The page format's own keys are Akai's and British (colour, focussed, horizontallyCentred), and must
stay that way: they are field names, not prose.
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from layout import (ARP_DIALS, ARP_QLINK_BANKS, BIRD_H, BIRD_W, CELL_FRAMES, CELL_H, CELL_W, CHORD_EM, CLASSES, DIALS, FAMILIES, HOLD_BTN,  # noqa: E402
                    LEARN_BTN, LEARN_FRAMES, LEARN_STATUS, NAME_BOX, P_CELL0, P_CLASS0, P_FAM0, P_HOLD, P_LEARN, P_MAPROOT,
                    P_VOICE0, PAD_H, PAD_W, QLINK_BANKS, READOUT_EM, READOUTS, STATUS_EM, W, H, bird_box, cell_box, dial_box,
                    knob_frames, pad_box, strip_name)
from neon import GROUND, INK, live  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "vst", "build", "skin", "Sample Found - VST - Wren")
STOCK = "/usr/share/Akai/Content/Synths"
VERSION = "1.1.0.0"


def argb(hex_rgb):
    return "ff" + hex_rgb.lstrip("#").lower()


def bounds(x, y, w, h, focus="No", invalid="Show"):
    return {"version": 2, "acceptsHWFocus": focus, "showWhenDataModelInvalid": invalid,
            "whenVisible": "Always", "boundsType": "Absolute", "bounds": "%d %d %d %d" % (x, y, w, h),
            "additionalInvalidatingHandles": []}


def part(name, kind, data, box, focus="No"):
    return {"version": 2, "componentData": {"version": 1, "name": name, "type": kind, "data": data},
            "handle remapping": {"version": 1, "map": []}, "bounds": bounds(*box, focus=focus)}


# A dial's focus frame draws no outline: Worn PK saw red boxes around every dial, 2026-11-12, and asked
# for them gone. The red is the Focus part's outline (e81f40, the only red on the page), which Akai's
# own knobs carry too, with the same Q-Link action; why every dial showed it at once is not known.
# The faint focus tint stays. Mutes and pads keep their outline.
def focus_frame(w, h, outline=True):
    return part("Focus", "Focus", {"version": 1, "backgroundColour": "19ffffff",
                                   "outlineColour": "ffe81f40" if outline else "00000000",
                                   "backgroundInset": 4.0, "outlineThickness": 1.0 if outline else 0.0}, (0, 0, w, h))


def value_label(box, em, style="SemiBold", align="horizontallyCentred"):
    """A live value. em is the mockup's size; the page file is given the line height (neon.py, live())."""
    return part("Value", "Label", {"version": 1,
                                   "textStyle": {"version": 1,
                                                 "font": {"version": 1, "name": "Titillium Web", "style": style, "height": live(em)},
                                                 "colour": argb(INK), "justification": align + " verticallyCentred",
                                                 "case": "Original"},
                                   "type": "Value", "handleName": "Data"}, box)


def filmstrip(strip, frames, box):
    return part("Knob", "Knob", {"version": 5, "knobType": "FilmStrip", "filmStrip": strip, "numFrames": frames,
                                 "invert": False, "dragOrientation": "Vertical", "handleName": "Data"}, box)


# Touching a knob banks the Q-Links to the bank holding its parameter, as Generate's do since 1.2.
# Without this action a touch focuses and turns the knob but leaves the Q-Links where they were,
# which 0.1 to 0.3.1 shipped. Akai's SDK, ui-reference.md 4.2 and 8.3. The pads are on no bank.
QLINK_ON_TOUCH = {"version": 1, "onAction": "Mouse Down", "handler": "Q-Link", "handleName": "Data", "additionalData": ""}


def component(key, parts, ignore_presses=False, actions=()):
    none = {"version": 1, "colour": "0", "image": ""}
    return {"key": key, "value": {"version": 4, "actions": list(actions),
                                  "backgroundData": {"version": 1, "focussed": none, "unfocussed": none},
                                  "ignoreMousePresses": ignore_presses, "disableCoarseDataWheel": False, "repeats": 1,
                                  "hideQLinkBounds": False, "componentsData": parts}}


def dial_key(dial):
    return "sfKnob%d_%d_%d" % (dial["size"], dial_box(dial)[2], dial["em"])


def dial_component(dial):
    """A knob, all of it a filmstrip, with its live value beneath it,
    bound later as "Data". The component spans the knob's top to the box's foot, the box's width."""
    x, top, w, h = dial_box(dial)
    size, (_, wy, _, wh) = dial["size"], dial["well"]
    return component(dial_key(dial), [
        focus_frame(w, h, outline=False),
        filmstrip(strip_name(dial), knob_frames(dial), (dial["cx"] - size // 2 - x, 0, size, size)),
        value_label((0, wy - top, w, wh), dial["em"]),
    ], actions=[QLINK_ON_TOUCH])


def pad_component():
    """The chord's name in the middle of the pad, over the whole cell's focus frame: a tap anywhere
    on the pad selects it, and the main wheel then steps that pad's voicing."""
    return component("sfPad", [focus_frame(PAD_W, PAD_H), value_label(NAME_BOX, CHORD_EM, "Bold")])


def learn_component():
    """Learn: a Button part bound to the Learn parameter. A tap turns it on and the plugin turns it off when
    the sweep is learned. Its off image is clear, since the look beneath (learn_look) says which off it is."""
    _, _, w, h = LEARN_BTN
    return component("sfLearn", [
        focus_frame(w, h),
        part("", "Button", {"version": 2, "onImage": "learn_on.png", "offImage": "learn_tap.png",
                            "buttonId": 1, "numButtonsInGroup": 1, "handleName": "Data", "gestureBehaviour": "Instant"},
             (0, 0, w, h)),
    ])


def learn_look():
    """Learn's look while it is not listening, on the learned layout's parameter: solid until something is
    learned, an outline after. Untouchable, so the button above takes the tap."""
    _, _, w, h = LEARN_BTN
    return component("sfLearnLook", [filmstrip("learn.png", LEARN_FRAMES, (0, 0, w, h))], ignore_presses=True)


def text_component(key, w, h, em, align="horizontallyCentred"):
    """A value's text alone, untouchable: Learn's progress, and the read-outs."""
    return component(key, [value_label((0, 0, w, h), em, align=align)], ignore_presses=True)


def bird_key(p):
    return "sfBird%d" % (p + 1)


def bird_component(p):
    """A pad's bird: one frame per chord class, the last with no bird. Each pad's bird is its own drawing."""
    return component(bird_key(p), [filmstrip("bird_%02d.png" % (p + 1), len(CLASSES), (0, 0, BIRD_W, BIRD_H))], ignore_presses=True)


def cell_key(k):
    return "sfCell" + FAMILIES[k].title()


def cell_component(k):
    """Since 0.7, a version cell's look: a filmstrip of its looks bound to a parameter the plugin sets, as a bird is, and
    untouchable, so the tap above it takes the touch."""
    return component(cell_key(k), [filmstrip("cell_%s.png" % FAMILIES[k].lower(), CELL_FRAMES, (0, 0, CELL_W, CELL_H))],
                     ignore_presses=True)


def tap_component():
    """Since 0.7, a version cell's tap: Learn's Button part over the whole cell, with clear images, since the look is
    the filmstrip beneath. A tap sends 1 and the plugin puts it back to 0, so every tap is a press. No focus frame: the
    cell is drawn as the mockup has it, and the focus tint would lighten it. On no Q-Link bank (Worn PK, 2026-12-15)."""
    return component("sfCellTap", [
        part("", "Button", {"version": 2, "onImage": "cell_tap.png", "offImage": "cell_tap.png",
                            "buttonId": 1, "numButtonsInGroup": 1, "handleName": "Data", "gestureBehaviour": "Instant"},
             (0, 0, CELL_W, CELL_H)),
    ])


def hold_component():
    """Since 1.1, the arp's Hold: on until tapped again, so its two pictures are its two states."""
    _, _, w, h = HOLD_BTN
    return component("sfHold", [
        part("", "Button", {"version": 2, "onImage": "hold_on.png", "offImage": "hold_off.png",
                            "buttonId": 1, "numButtonsInGroup": 1, "handleName": "Data", "gestureBehaviour": "Instant"},
             (0, 0, w, h)),
    ])


# Whether a tap on SUS, COLOR or FLIP, or since 1.1 on Hold, takes the screen's focus. The main wheel turns whatever has it, so with
# "Yes" (0.7 to 0.8) a tap took the wheel off the pad being voiced, which Worn PK found unintuitive on the Live III
# (2026-12-28). If an MPC then ignores the taps, put "Yes" back: nothing else changes with it.
TAP_FOCUS = "No"


def placed(name, kind, param, box, focus="Yes"):
    return {"version": 2, "componentData": {"version": 1, "name": name, "type": kind, "data": {"version": 1, "handleName": "Data"}},
            "handle remapping": {"version": 1, "map": [{"key": "Data", "value": "Parameter %d" % param}]},
            "bounds": bounds(*box, focus=focus, invalid="Hide")}


def page():
    _, _, sw, sh = LEARN_STATUS
    _, _, (_, _, rw, rh) = READOUTS[0]
    defs = list({dial_key(dl): dial_component(dl) for dl in DIALS + ARP_DIALS}.values()) + [pad_component(), learn_look(), learn_component(), hold_component(),
            text_component("sfStatus", sw, sh, STATUS_EM), text_component("sfReadout", rw, rh, READOUT_EM, "left")] + \
        [cell_component(k) for k in range(3)] + [tap_component()] + [bird_component(p) for p in range(16)]
    left, right, arp = [], [], []   # what both tabs share, then each tab's right column
    # since 0.7, the version cells in the header: each look first, then its tap on top of it, which takes the touch
    for k in range(3):
        left.append(placed("%sCell" % FAMILIES[k].title(), cell_key(k), P_CELL0 + k, cell_box(k), focus="No"))
    for k in range(3):
        left.append(placed(FAMILIES[k].title(), "sfCellTap", P_FAM0 + k, cell_box(k), focus=TAP_FOCUS))
    for dl in DIALS:
        (left if dl in DIALS[:4] else right).append(placed("P%d" % dl["param"], dial_key(dl), dl["param"], dial_box(dl)))
    for dl in ARP_DIALS:
        arp.append(placed("P%d" % dl["param"], dial_key(dl), dl["param"], dial_box(dl)))
    arp.append(placed("Hold", "sfHold", P_HOLD, HOLD_BTN, focus=TAP_FOCUS))
    right.append(placed("LearnLook", "sfLearnLook", P_MAPROOT, LEARN_BTN, focus="No"))
    right.append(placed("Learn", "sfLearn", P_LEARN, LEARN_BTN))
    right.append(placed("LearnStatus", "sfStatus", P_LEARN, LEARN_STATUS, focus="No"))
    for param, label, box in READOUTS:
        right.append(placed(label.title(), "sfReadout", param, box, focus="No"))
    # birds first, so each pad's own component sits on top of its bird and takes the touch
    for p in range(16):
        left.append(placed("Bird%d" % (p + 1), bird_key(p), P_CLASS0 + p, bird_box(p), focus="No"))
    for p in range(16):
        left.append(placed("Pad%d" % (p + 1), "sfPad", P_VOICE0 + p, pad_box(p)))
    for key, image, column in ("Wren", "bg.png", right), ("WrenArp", "bg_arp.png", arp):
        bg = {"version": 1, "colour": argb(GROUND), "image": image}
        defs.append({"key": key, "value": {"version": 4, "actions": [],
                                           "backgroundData": {"version": 1, "focussed": bg, "unfocussed": bg},
                                           "ignoreMousePresses": False, "disableCoarseDataWheel": False, "repeats": 1,
                                           "hideQLinkBounds": False, "componentsData": left + column}})
    return {"pageData": {
        "version": 1,
        "componentDefinitions": {
            "version": 2,
            "importFiles": [STOCK + "/Generic/Generic Knob Overlay.json", STOCK + "/Generic/Generic Menu Overlay.json"],
            "localComponentDefinitions": defs},
        "info": {"version": 1, "type": "CompleteDescription"},
        "tabs": [{"version": 3, "tabName": name, "fnKeyIndex": k, "fnKeySubIndex": 0,
                  "qlinkBoundsData": ["%d %d %d %d" % box for box, _ in banks],
                  "componentName": key, "initialSize": "0 0 %d %d" % (W, H), "scale": 1.0}
                 for k, (name, key, banks) in enumerate([("Wren", "Wren", QLINK_BANKS), ("Arp", "WrenArp", ARP_QLINK_BANKS)])]}}


def qlink_grid(banks):
    """Bank b is column b + 1 of MPC's 4 x 4 grid, which counts from the bottom row up, so its
    Q-Links top to bottom are 13, 9, 5, 1 for the first column, 14, 10, 6, 2 for the second."""
    grid = {"Q-Link %d" % n: -1 for n in range(1, 17)}
    for b, (_, params) in enumerate(banks):
        for row, p in enumerate(params):
            grid["Q-Link %d" % (13 + b - 4 * row)] = p
    return grid


def qlinks():
    return {"version": 4, "info": {"version": 1, "type": "CompleteDescription"},
            "Screen Mode Q-Links": {"version": 4, "map": [
                {"Tab": t + 1, "SubTab": 1, "Bank Direction": "Column", "Q-Links": qlink_grid(banks)}
                for t, banks in enumerate((QLINK_BANKS, ARP_QLINK_BANKS))]},
            "Program Mode Q-Links": {"Q-Link %d" % n: -1 for n in range(1, 17)}}


def main():
    os.makedirs(os.path.join(OUT, "Plugin Skins"), exist_ok=True)
    with open(os.path.join(OUT, "version.xml"), "w") as f:
        f.write("<?xml version='1.0' encoding='utf-8'?>\n<plugincontent version=\"1.0\">\n"
                "\t<identifier>samplefound.vst.render</identifier>\n\t<version>%s</version>\n"
                "</plugincontent>\n" % VERSION)
    for name, data in (("TUI.json", page()), ("Q-Links.json", qlinks())):
        with open(os.path.join(OUT, "Plugin Skins", name), "w") as f:
            json.dump(data, f, indent=4)
            f.write("\n")
    print("wrote", os.path.relpath(OUT))


if __name__ == "__main__":
    main()
