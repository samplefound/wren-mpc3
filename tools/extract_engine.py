#!/usr/bin/env python3
"""Read Render's chord tables out of render.html into vst/engine_data.h.

    python3 tools/extract_engine.py [path/to/render.html]

The page is the authority on how chords are made, so its tables are never copied by hand: this runs
the page's own SCALES, GENRES, QUAL and OPEN definitions in JavaScriptCore (the engine Safari and the
iPad run) and writes them out as C. The functions that use them are ported by hand in vst/engine.h
and held to the page chord for chord by tools/parity.py.

It refuses rather than guesses: a table shape it does not recognize, a genre whose name would sort
differently from the page's own list, or a voicing style engine.h does not implement all stop it.
"""
import json
import os
import subprocess
import sys
import tempfile


def site_page():
    """The web page in a Sample Found checkout. It was render.html until 2026-12-27, when the app became Wren."""
    new, old = (os.path.join(os.path.dirname(__file__), n) for n in ("wren.html", "render.html"))
    return old if os.path.exists(old) and not os.path.exists(new) else new


HERE = os.path.dirname(os.path.abspath(__file__))
PAGE = sys.argv[1] if len(sys.argv) > 1 else site_page()
DST = os.path.join(HERE, "..", "vst", "engine_data.h")
JSC = "/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Helpers/jsc"


def region(src, start, end):
    """The page's own text from the line starting `start` up to the line starting `end`."""
    a = src.index(start)
    b = src.index(end, a)
    return src[a:b]


def page_tables(src):
    """The page's tables, evaluated by the page's own code."""
    js = (region(src, "  const NOTE_NAMES=", "  function midiToName(")
          + region(src, "  const QUAL={", "  function realizeSteps(")
          + region(src, "  const OPEN={", "  /* The demo instrument has three zones")
          + region(src, "  const RANGE_LO=", "  function fitRange(")
          + "print(JSON.stringify({scales: SCALES, genres: GENRES, qual: QUAL, open: Object.keys(OPEN),"
            " range: [RANGE_LO, RANGE_HI, BASS_FLOOR]}));\n")
    with tempfile.NamedTemporaryFile("w", suffix=".js", delete=False) as f:
        f.write(js)
    try:
        return json.loads(subprocess.check_output([JSC, f.name], text=True))
    finally:
        os.unlink(f.name)


def main():
    src = open(PAGE, encoding="utf-8").read()
    t = page_tables(src)
    quals = list(t["qual"])
    opens = t["open"]
    assert opens == ["closed", "drop2", "wide"], "engine.h implements closed, drop2 and wide; the page has %s" % opens
    scales = t["scales"]
    assert all(len(s) == 7 for s in scales.values()), "every scale must be 7 notes; engine.h assumes it"
    genres = t["genres"]
    names = [g["name"] for g in genres.values()]
    assert names == sorted(names), "the page sorts genres by name at render; the dial follows key order, so they must agree"
    for key, g in genres.items():
        for f in ("major", "minor", "core", "color", "size", "sizeFloor", "bass", "invert", "register", "open"):
            assert f in g, "genre %s has no %s" % (key, f)
        assert g["bass"] in ("off", "root", "tone"), g["bass"]
        assert max(len(g["major"]), len(g["minor"])) <= 6 and all(len(p) <= 4 for p in g["major"] + g["minor"])

    q = lambda name: quals.index(name)
    out = ["/* Written by tools/extract_engine.py from render.html. Do not edit: change the page and rerun. */",
           "#define ENG_SCALES_N %d" % len(scales),
           "static const char *const ENG_SCALE_NAME[ENG_SCALES_N] = {%s};" % ", ".join('"%s"' % n for n in scales),
           "static const int8_t ENG_SCALE[ENG_SCALES_N][7] = {%s};" % ", ".join("{%s}" % ", ".join(map(str, s)) for s in scales.values()),
           "",
           "/* QUAL, in the page's key order; a pool refers to these by index. */",
           "enum { %s, ENG_QUALS_N };" % ", ".join("Q_" + n.upper() for n in quals),
           "static const char *const ENG_QUAL_KEY[ENG_QUALS_N] = {%s};" % ", ".join('"%s"' % n for n in quals),
           "static const uint8_t ENG_QUAL_N[ENG_QUALS_N] = {%s};" % ", ".join(str(len(t["qual"][n]["steps"])) for n in quals),
           "static const int8_t ENG_QUAL_STEPS[ENG_QUALS_N][5] = {%s};" % ", ".join(
               "{%s}" % ", ".join(map(str, t["qual"][n]["steps"])) for n in quals),
           "",
           "enum { OPEN_CLOSED, OPEN_DROP2, OPEN_WIDE };",
           "enum { BASS_OFF, BASS_ROOT, BASS_TONE };",
           "#define ENG_RANGE_LO %d" % t["range"][0],
           "#define ENG_RANGE_HI %d" % t["range"][1],
           "#define ENG_BASS_FLOOR %d" % t["range"][2],
           "",
           "typedef struct {",
           "    const char *name;",
           "    uint8_t nmajor, nminor, majlen[6], minlen[6];",
           "    int8_t major[6][4], minor[6][4];",
           "    uint8_t ncore, ncolor, core[3], color[3];",
           "    uint8_t size, size_floor, bass, invert, nopen, open[3];",
           "    int8_t reg;",
           "} genre_t;",
           "#define ENG_GENRES_N %d" % len(genres),
           "static const genre_t ENG_GENRE[ENG_GENRES_N] = {"]

    def progs(ps):
        return "{%s}" % ", ".join("{%s}" % ", ".join(map(str, p)) for p in ps)

    for key, g in genres.items():
        out.append('    {"%s", %d, %d, {%s}, {%s}, %s, %s, %d, %d, {%s}, {%s}, %d, %d, %d, %d, %d, {%s}, %d},  /* %s */' % (
            g["name"], len(g["major"]), len(g["minor"]),
            ", ".join(str(len(p)) for p in g["major"]), ", ".join(str(len(p)) for p in g["minor"]),
            progs(g["major"]), progs(g["minor"]),
            len(g["core"]), len(g["color"]),
            ", ".join("Q_" + c.upper() for c in g["core"]), ", ".join("Q_" + c.upper() for c in g["color"]),
            g["size"], 1 if g["sizeFloor"] else 0, ("off", "root", "tone").index(g["bass"]), 1 if g["invert"] else 0,
            len(g["open"]), ", ".join("OPEN_" + o.upper() for o in g["open"]), g["register"] or 0, key))
    out.append("};")
    with open(DST, "w", encoding="utf-8") as f:
        f.write("\n".join(out) + "\n")
    print("wrote %s: %d scales, %d qualities, %d genres" % (os.path.relpath(DST), len(scales), len(quals), len(genres)))


if __name__ == "__main__":
    main()
