#!/usr/bin/env python3
"""Hold vst/engine.h to Render's own JavaScript, chord for chord.

    python3 tools/parity.py [path/to/render.html] [seeds per setting]

Generate's parity check has to compare distributions, because its C and its page draw from different
random number generators. This one does not: it replaces the page's Math.random with engine.h's
generator, runs the page's own generator code (copied out of render.html verbatim, from NOTE_NAMES to
the WAV encoder) in JavaScriptCore, runs engine.h compiled natively from the same seeds, and requires
every chord to match exactly: notes in order, letter name, roman numeral and class. So a port that
draws its random numbers in a different order fails here even when it sounds plausible.

Every setting the MPC can reach is covered: 9 scales, 7 genres, 3 sizes, 3 Deviations, 3 bass modes,
Voice-lead on and off, with the key and octave varied across the seeds. The only code here that is not
the page's is how the settings object is assembled, which mirrors gather() (root 60, as the page's
demo instrument has it) because gather() reads the page's controls.
"""
import json
import os
import random
import subprocess
import sys
import tempfile


def site_page():
    """The web page in a Sample Found checkout. It was render.html until 2026-12-27, when the app became Wren."""
    new, old = (os.path.join(os.path.dirname(__file__), n) for n in ("wren.html", "render.html"))
    return old if os.path.exists(old) and not os.path.exists(new) else new


HERE = os.path.dirname(os.path.abspath(__file__))
VST = os.environ.get("RENDER_ENGINE_DIR") or os.path.join(HERE, "..", "vst")
PAGE = sys.argv[1] if len(sys.argv) > 1 else site_page()
SEEDS = int(sys.argv[2]) if len(sys.argv) > 2 else 3
JSC = "/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Helpers/jsc"
DEVS, BASSES, CLASSES = ["tight", "balanced", "loose"], ["off", "root", "tone"], ["maj", "min", "dom", "sus", "aug", "dim"]

JS_DRIVER = r'''
let VL = false, X = 1;
const tgVoice = {_on: () => VL};
Math.random = function () {
  X ^= (X << 13); X >>>= 0; X ^= (X >>> 17); X ^= (X << 5); X >>>= 0;
  return (X >>> 8) / 16777216;
};
%(pickOne)s
%(engine)s
const CASES = %(cases)s, SCALE_KEYS = Object.keys(SCALES), GENRE_KEYS = Object.keys(GENRES);
const out = [];
for (const c of CASES) {
  const scale = SCALES[SCALE_KEYS[c[0]]], genre = GENRE_KEYS[c[1]], gen = GENRES[genre];
  VL = !!c[5]; X = c[8] >>> 0;
  const g = {scale, tonicMidi: 60 + c[6] + 12 * c[7], numNotes: c[2], genre, manual: false,
             deviation: %(devs)s[c[3]], bassMode: %(basses)s[c[4]], count: 16,
             isMinorish: scale[2] === 3, invert: gen.invert, register: gen.register || 0};
  out.push(rowChords(g, null).map(ch => [ch.midis, ch.letter, ch.roman, ch.quality]));
}
print(JSON.stringify(out));
'''

C_DRIVER = r'''
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
static const char *CLS[] = {"maj", "min", "dom", "sus", "aug", "dim"};
static void str(const char *s) {   /* JSON string; the names are ASCII plus the degree and o-slash signs */
    putchar('"'); for (; *s; s++) { if (*s == '"' || *s == '\\') putchar('\\'); putchar(*s); } putchar('"');
}
int main(void) {
    int sc, ge, sz, dv, bs, vl, key, oct; unsigned long seed; int first = 1;
    printf("[");
    while (scanf("%d %d %d %d %d %d %d %d %lu", &sc, &ge, &sz, &dv, &bs, &vl, &key, &oct, &seed) == 9) {
        eng_t e = {sc, ge, dv, bs, vl, sz, 60 + key + 12 * oct};
        uint32_t rng = (uint32_t)seed;
        eng_chord_t ch[16];
        row_chords(&e, &rng, ch);
        printf(first ? "[" : ",[");
        first = 0;
        for (int i = 0; i < 16; i++) {
            printf(i ? ",[[" : "[[");
            for (int k = 0; k < ch[i].n; k++) printf(k ? ",%d" : "%d", ch[i].midis[k]);
            printf("],");
            str(ch[i].letter); putchar(','); str(ch[i].roman); putchar(','); str(CLS[ch[i].cls]); putchar(']');
        }
        printf("]");
    }
    printf("]\n");
    return 0;
}
'''


def region(src, start, end):
    a = src.index(start)
    return src[a:src.index(end, a)]


def main():
    src = open(PAGE, encoding="utf-8").read()
    engine = region(src, "  const NOTE_NAMES=", "  /* ---------- WAV encode")
    pick = [l for l in src.splitlines() if l.strip().startswith("const pickOne=")]
    assert len(pick) == 1, "pickOne not found once in the page"

    rnd = random.Random(20260929)
    cases = []
    for sc in range(9):
        for ge in range(7):
            for sz in (3, 4, 5):
                for dv in range(3):
                    for bs in range(3):
                        for vl in (0, 1):
                            for s in range(SEEDS):
                                cases.append([sc, ge, sz, dv, bs, vl, rnd.randrange(12), rnd.randrange(5) - 2,
                                              rnd.randrange(1, 1 << 32)])

    with tempfile.TemporaryDirectory() as tmp:
        js = os.path.join(tmp, "page.js")
        with open(js, "w", encoding="utf-8") as f:
            f.write(JS_DRIVER % {"pickOne": pick[0], "engine": engine, "cases": json.dumps(cases),
                                 "devs": json.dumps(DEVS), "basses": json.dumps(BASSES)})
        page = json.loads(subprocess.check_output([JSC, js], text=True))
        c_src = os.path.join(tmp, "port.c")
        with open(c_src, "w") as f:
            f.write(C_DRIVER)
        exe = os.path.join(tmp, "port")
        subprocess.check_call(["cc", "-O2", "-std=gnu11", "-Wall", "-Wextra", "-I", VST, "-o", exe, c_src, "-lm"])
        feed = "\n".join(" ".join(map(str, c)) for c in cases) + "\n"
        port = json.loads(subprocess.run([exe], input=feed, capture_output=True, text=True, check=True).stdout)

    assert len(page) == len(port) == len(cases)
    bad = 0
    for c, a, b in zip(cases, page, port):
        for i, (x, y) in enumerate(zip(a, b)):
            if x != y:
                bad += 1
                if bad <= 8:
                    print("MISMATCH case %s pad %d:\n  page %s\n  port %s" % (c, i + 1, x, y))
    chords = 16 * len(cases)
    qual = {}
    for grid in page:
        for ch in grid:
            qual[ch[3]] = qual.get(ch[3], 0) + 1
    print("%d grids, %d chords compared: %d differ" % (len(cases), chords, bad))
    print("classes seen:", ", ".join("%s %d" % kv for kv in sorted(qual.items())))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
