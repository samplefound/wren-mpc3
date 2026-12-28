"""Where everything on Wren's MPC page sits, in MPC's plugin area (1280 x 628).

One file, read by both tools/make_art.py (which draws the background, the knobs, the birds and the
cells) and tools/make_skin.py (which tells MPC where the live controls go), so the printed artwork
and the controls on top of it cannot drift apart. Since 1.0 the page is mockup C, "Neon with the
characters" (Worn PK, 2026-12-28; mockups/plugin-pages/, make/pages.py wren()), and the
numbers here are that mockup's. Since 1.1 there are two tabs: the second has the same header, rows and
birds, with the arp in the right column (Worn PK's pick, 2026-12-28; mpc-dev, mockups/wren-arp/, b()).
"""
from neon import BLUE, GREEN, INK, ORANGE, PLUM, RED, TEAL

W, H = 1280, 628
ACCENT = BLUE                              # Wren's bright color

# One per chord class, in the order the birds' filmstrip carries them: the bird's color. The sixth,
# "none", is a pad before Learn, when it has no chord: no bird on the wire.
CLASSES = ["maj", "min", "dom", "sus", "aug", "none"]
CLASS_COLOR = {"maj": RED, "min": TEAL, "dom": PLUM, "sus": ORANGE, "aug": GREEN}

# SUS, COLOR and FLIP, three touch cells in the header (Worn PK, 2026-12-15): 159 wide, a rule after each.
FAMILIES = ["SUS", "COLOR", "FLIP"]
CELL_X0, CELL_PITCH, CELL_W, CELL_H = 461, 160, 159, 52

def cell_box(k):
    """Family k's cell (0 SUS, 1 COLOR, 2 FLIP) as x, y, w, h."""
    return (CELL_X0 + k * CELL_PITCH, 0, CELL_W, CELL_H)

# A cell's look is a filmstrip the plugin picks a frame of (render_vst.c, cell_frame): 0 no pad held; 1 to 5 a pad held,
# 0 to 4 versions in the family for its chord; then, playing step s of n, 6 for n 1, 7 and 8 for n 2, 9 to 11 for n 3,
# 12 to 15 for n 4. A family never offers the chord dealt, so n is 3 or 4 in practice.
CELL_FRAMES = 16

def cell_state(frame):
    """A frame's look: ("idle", 4, None), ("held", n, None) or ("playing", n, s), s counted from 0. Idle draws four
    squares, three on FLIP, as the mockup does (make_art.py)."""
    if frame == 0:
        return ("idle", 4, None)
    if frame <= 5:
        return ("held", frame - 1, None)
    k = frame - 6
    for n in range(1, 5):
        if k < n:
            return ("playing", n, k)
        k -= n
    raise ValueError(frame)

HEADER_LINE, HEADER_LINE_X = "Finds a voice for every chord.", 146
FOOTER = "Record the instrument's track to keep the chords you like. Change Pad Perform's key, scale or octave and Learn again."

# The pads, laid out like the hardware: A13 to A16 across the top, A01 to A04 along the bottom, each
# row on a wire of its own with its dial in the left column. A pad's touch area is its whole cell.
PAD_X0, PAD_PITCH = 136, 156
ROW_Y = [53, 186, 320, 454]                # the top of each row, page row 0 first
PAD_W, PAD_H = 156, 133
CHORD_EM = 28                              # the chord's live name
NAME_BOX = (2, 92, PAD_W - 4, 36)          # in the pad

def pad_box(p):
    """Pad p (0 = A01) as x, y, w, h. Page row 0 is the top row, hardware row 3."""
    r, c = 3 - p // 4, p % 4
    return (PAD_X0 + c * PAD_PITCH, ROW_Y[r], PAD_W, PAD_H)

# A bird's frame: over the wire and clear of the pad's number and name.
BIRD_X, BIRD_Y, BIRD_W, BIRD_H = 14, 16, 130, 77

def bird_box(p):
    x, y, _, _ = pad_box(p)
    return (x + BIRD_X, y + BIRD_Y, BIRD_W, BIRD_H)

# The banks on the right: a section each, four even columns of 130 (Worn PK, 2026-11-12), so the knobs
# sit evenly spaced. VALUE_EM is what "Lo-fi / Boom Bap" fits a column at.
BANK_X0, COL = 760, 130
BANKS = [
    ("Chords", 53, [(4, "GENRE"), (5, "SIZE"), (6, "DEVIATION"), (7, "BASS")]),
    ("Play", 232, [(8, "HUMANIZE"), (9, "STRUM"), (10, "DIRECTION"), (11, "VOICE-LEAD")]),
    ("Key", 411, [None, None, None, (14, "OCTAVE")]),
]
VALUE_EM, ROW_VALUE_EM = 17, 18
ROW_KNOB, BANK_KNOB = 64, 68
KNOB_FRAMES = 127                          # as Akai's own knobs have
ARP_KNOB, ARP_KNOB_FRAMES = 100, 101       # its strip stays under 10,160 px, the tallest an MPC has drawn (Frank's 1.6)
ARP_VALUE_EM = 16                          # "As Played Reverse" fits a column at 16, not at 17

# Every dial: VST parameter, knob size and center, and its live value's box (x, y, w, h) and size.
DIALS = [dict(param=r, size=ROW_KNOB, cx=68, cy=ROW_Y[r] + 45, well=(2, ROW_Y[r] + 88, 132, 32), em=ROW_VALUE_EM) for r in range(4)]
LABELS = []                                # (text, box)
for _, y, ctls in BANKS:
    for k, ctl in enumerate(ctls):
        if ctl:
            x = BANK_X0 + k * COL
            DIALS.append(dict(param=ctl[0], size=BANK_KNOB, cx=x + COL // 2, cy=y + 93, well=(x, y + 132, COL, 34), em=VALUE_EM))
            LABELS.append((ctl[1], (x, y + 34, COL, 22)))

# The Arp tab: its four dials in the banks' columns, then Hold, a button on no Q-Link bank.
P_ARP, P_RATE, P_OCTS, P_GATE, P_HOLD = 72, 73, 74, 75, 76
ARP_Y, ARP_DIALS, ARP_LABELS = 53, [], []
for k, (param, words) in enumerate([(P_ARP, "PATTERN"), (P_RATE, "RATE"), (P_OCTS, "OCTAVES"), (P_GATE, "GATE")]):
    x = BANK_X0 + k * COL
    ARP_DIALS.append(dict(param=param, size=ARP_KNOB, cx=x + COL // 2, cy=ARP_Y + 130, well=(x, ARP_Y + 196, COL, 34), em=ARP_VALUE_EM))
    ARP_LABELS.append((words, (x, ARP_Y + 44, COL, 22)))
HOLD_BTN = (BANK_X0 + 12, ARP_Y + 284, 496, 90)
HOLD_LINE, HOLD_LINE_BOX = "Hold keeps a chord playing after you let go.", (BANK_X0 + 12, ARP_Y + 392, 496, 22)

def knob_frames(dial):
    return ARP_KNOB_FRAMES if dial["size"] == ARP_KNOB else KNOB_FRAMES

def dial_box(dial):
    """The live control: from the knob's top to the value box's foot, as wide as the box."""
    x, y, w, h = dial["well"]
    top = dial["cy"] - dial["size"] // 2
    return (x, top, w, y + h - top)

def strip_name(dial):
    """The knob's filmstrip for a dial: one per knob size."""
    return "knob_%d.png" % dial["size"]

# Parameters past the dials: each pad's voicing (its chord name is that parameter's value, and a
# tap then the main wheel steps it) and each pad's chord class (the bird's color, set by the plugin).
P_VOICE0, P_CLASS0 = 15, 31
P_SCALE, P_KEY, P_OCT, P_LEARN, P_MAPROOT = 12, 13, 14, 47, 48
# since 0.7, after 0.6's fifty, and before 1.1's arp: each pad's version (saved, never on the page), the cells' taps and their looks
P_VER0, P_FAM0, P_CELL0, NPARAMS = 50, 66, 69, 77

# The Key section: Learn, its progress under it, and Key, Scale and Bank, read-outs Learn fills in
# (Worn PK's pick, 2026-11-22), Bank showing the note pad 1 sends on the bank the pads are read from.
# Learn's look before and after it is learned is a filmstrip on the learned layout's own parameter,
# whose 0 is "nothing learned" and whose real notes start well past the first of LEARN_FRAMES.
LEARN_BTN = (772, 452, 140, 64)
LEARN_FRAMES = 16
LEARN_STATUS = (764, 528, 156, 40)
STATUS_EM, READOUT_EM = 20, 22
READOUTS = [(P_KEY, "KEY", (978, 447, 168, 40)), (P_SCALE, "SCALE", (978, 493, 168, 40)), (P_MAPROOT, "BANK", (978, 539, 168, 40))]
READOUT_LABEL_X = 924

# The Q-Link banks, in bank order: the four Q-Links step through these, each a column of MPC's 4 x 4
# grid counted from the bottom row up (13, 9, 5, 1 is the first). The pads are left off: they are
# reached by touch. The Key bank holds Octave alone: Key and Scale are read-outs and Learn a button.
QLINK_BANKS = [((4, 58, 128, 524), [0, 1, 2, 3])] + [
    ((764, y + 4, 512, 170), [c[0] for c in ctls if c]) for _, y, ctls in BANKS]
# The Arp tab's: the rows first, as on the first tab, then the arp.
ARP_QLINK_BANKS = [QLINK_BANKS[0], ((764, ARP_Y + 34, 512, 220), [dl["param"] for dl in ARP_DIALS])]
