#!/bin/bash
# Build Render for MPC OS standalone after testing it offline. Generate's build, renamed.
#   vst/build/VST2 Plugins/Sample Found - VST - Wren/   MPC OS 3.10.1's official route: copy this
#                                     folder into "VST2 Plugins" at the root of an MPC drive. It holds
#                                     plugin.json, version.xml, VST/render-arm32.so (MPC One+, Live II
#                                     and the other 32-bit units), VST/render-arm64.so (Live III, XL)
#                                     and the page.
#   vst/build/skin/                   the page: definition (tools/make_skin.py) and artwork (tools/make_art.sh)
# Needs Docker. Uses gcc:12 for the offline test (ASan + UBSan), arm32v7/gcc:12 for the armhf plugin
# and gcc:12 on linux/arm64 for the 64-bit one; both keep the glibc requirement under the device's 2.39.
# ALSA is opened at run time (render_vst.c, alsa_load), so the plugin links only libc, libm,
# libpthread and libdl, which is all Akai's validate.py allows.
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
U="$(id -u):$(id -g)"
CFLAGS="-O2 -std=gnu11 -Wall -Wextra -Wno-unused-parameter -fPIC -fvisibility=hidden"
SKIN="Sample Found - VST - Wren"
VERSION=$(sed -nE 's|^#define PLUG_VERSION[[:space:]]+[0-9]+[[:space:]]*/\*[[:space:]]*([0-9]+(\.[0-9]+)+).*|\1|p' render_vst.c)
[ -n "$VERSION" ] || { echo "no version on PLUG_VERSION's comment in render_vst.c"; exit 1; }

# Parity holds the committed engine to Render's own JavaScript, chord for chord. It needs a copy of
# render.html (a Sample Found checkout, or RENDER_HTML pointing at the page saved from
# https://samplefound.com/apps/wren) and macOS's JavaScriptCore; without them it is skipped, and the
# build still uses the committed tables. The tables are refreshed only on purpose, with
# tools/extract_engine.py: new tables renumber every Rows position, so saved projects would come back
# on different chords. If the page's tables change and nobody refreshes them, parity fails here.
# The page was render.html until 2026-12-27, when the web app became Wren.
APPS="$PWD/../tools"
if [ -z "${RENDER_HTML:-}" ]; then
  RENDER_HTML="$APPS/wren.html"
  [ -f "$RENDER_HTML" ] || RENDER_HTML="$APPS/render.html"
fi
JSC=/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Helpers/jsc
if [ -f "$RENDER_HTML" ] && [ -x "$JSC" ]; then
  echo "== parity with render.html"
  python3 ../tools/parity.py "$RENDER_HTML"
else
  echo "== parity skipped: no render.html at $RENDER_HTML (set RENDER_HTML) or no JavaScriptCore"
fi

# 0.6's own source, for the offline test's check that with no version set 0.7 plays exactly what 0.6 did (git
# 17a3451, the last build before Render versions). Without that commit (a fresh clone of a rewritten history) the
# check is skipped and the test says so.
OLD06=17a3451
OLD_SO=""
rm -rf build/v0.6
if git -C .. cat-file -e "$OLD06:vst/render_vst.c" 2>/dev/null; then
  mkdir -p build/v0.6
  for f in render_vst.c engine.h engine_data.h; do git -C .. show "$OLD06:vst/$f" > "build/v0.6/$f"; done
  OLD_SO=build/render-0.6-test.so
else
  echo "== no git commit $OLD06 here: the comparison with 0.6 is skipped"
fi

echo "== offline test"
docker run --rm -u "$U" -v "$PWD":/w -w /w gcc:12 bash -euc "
  SAN='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all'
  gcc \$SAN -std=gnu11 -Wall -Wextra -Wno-unused-parameter -fPIC -fvisibility=hidden -DHOST_TEST \
      -shared -o build/render-test.so render_vst.c -lm -lpthread
  if [ -n '$OLD_SO' ]; then
    gcc \$SAN -std=gnu11 -Wall -Wextra -Wno-unused-parameter -fPIC -fvisibility=hidden -DHOST_TEST \
        -shared -o '$OLD_SO' build/v0.6/render_vst.c -lm -lpthread
  fi
  gcc \$SAN -std=gnu11 -Wall -Wextra -o build/host_test host_test.c -ldl -lm
  ASAN_OPTIONS=detect_leaks=1 ./build/host_test ./build/render-test.so $OLD_SO
"

# device_build <docker platform> <image> <output .so> <loader the build must name>
device_build() {
  echo "== device build ($1)"
  docker run --rm --platform "$1" -v "$PWD":/w -w /w "$2" bash -euc "
    apt-get update -qq >/dev/null && apt-get install -y -qq --no-install-recommends libasound2-dev >/dev/null 2>&1
    gcc $CFLAGS -shared -Wl,--no-undefined -o '$3' render_vst.c -ldl -lpthread -lm
    strip '$3'
    echo \"exported: \$(readelf --dyn-syms -W '$3' | grep -E ' GLOBAL .* [0-9]+ [A-Za-z]' | grep -v UND | awk '{print \$8}' | tr '\n' ' ')\"
    echo \"needs: \$(readelf -d '$3' | grep NEEDED | grep -o '\[.*\]' | tr '\n' ' ')\"
    echo \"highest glibc: \$(readelf -V '$3' | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1) (device has 2.39)\"
    chown -R $U build
  "
  # The rule Akai's validate.py applies: nothing beyond libc, libm, libpthread, libdl (and their loader).
  local bad
  bad=$(docker run --rm --platform "$1" -v "$PWD":/w -w /w "$2" readelf -d "$3" | grep NEEDED | grep -o '\[.*\]' |
        tr -d '[]' | grep -v -E '^(libc\.so\.6|libm\.so\.6|libpthread\.so\.0|libdl\.so\.2|librt\.so\.1|libgcc_s\.so\.1|'"$4"')$' || true)
  [ -z "$bad" ] || { echo "$3 needs a library MPC OS 3.10.1 does not promise: $bad"; exit 1; }
}
device_build linux/arm/v7 arm32v7/gcc:12 build/render-arm32.so 'ld-linux-armhf\.so\.3'
device_build linux/arm64 gcc:12 build/render-arm64.so 'ld-linux-aarch64\.so\.1'

rm -rf "build/skin/$SKIN"   # a clean page every build, as Generate's, so an image the page no longer uses cannot ride along
python3 ../tools/make_skin.py
../tools/make_art.sh

echo "== VST2 Plugins folder"
OUT="build/VST2 Plugins/$SKIN"
rm -rf "build/VST2 Plugins"
mkdir -p "$OUT/VST"
cp -Rp "build/skin/$SKIN/." "$OUT/"
cp -p build/render-arm32.so build/render-arm64.so "$OUT/VST/"
# name, manufacturer and uid must equal what the binary reports (PLUG_NAME, PLUG_VENDOR, PLUG_UID).
cat > "$OUT/plugin.json" <<EOF
{
  "name": "Wren",
  "manufacturer": "Sample Found",
  "version": "$VERSION",
  "format": "vst2",
  "kind": "instrument",
  "uid": "SFRn",
  "category": "Synth",
  "numInputs": 0,
  "numOutputs": 2,
  "file32": "VST/render-arm32.so",
  "file64": "VST/render-arm64.so",
  "license": "PolyForm Shield 1.0.0"
}
EOF
python3 - "$OUT" <<'PY'
import json, re, sys, pathlib
out = pathlib.Path(sys.argv[1])
p = json.loads((out / "plugin.json").read_text())
src = pathlib.Path("render_vst.c").read_text()
want = {"name": r'#define PLUG_NAME "([^"]+)"', "manufacturer": r'#define PLUG_VENDOR "([^"]+)"'}
for k, rx in want.items():
    v = re.search(rx, src).group(1)
    assert p[k] == v, f"plugin.json {k} {p[k]!r} != {v!r} in render_vst.c"
uid = int(re.search(r"#define PLUG_UID (0x[0-9a-fA-F]+)", src).group(1), 16)
assert int.from_bytes(p["uid"].encode(), "big") == uid, "plugin.json uid != PLUG_UID"
assert out.name == f'{p["manufacturer"]} - VST - {p["name"]}', "folder name != manufacturer - VST - name"
for k in ("file32", "file64"):
    assert (out / p[k]).is_file(), f"{p[k]} missing"
assert not (out / "version.xml").read_text().count("<uiversion>1<"), "uiversion 1 makes MPC refuse the plugin"
print("plugin.json agrees with the binary's name, vendor and uid; both builds present")
PY
find "build/VST2 Plugins" -type f | sort
shasum -a 256 build/render-arm32.so build/render-arm64.so
