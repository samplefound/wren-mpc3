#!/bin/bash
# Package Wren for a release: build and test it with vst/build.sh, then zip the plugin folder into dist/, with a
# SHA-256 checksum beside it. Nothing is committed, tagged or uploaded.
#   tools/package.sh                 refuses a working tree with uncommitted changes
#   tools/package.sh --allow-dirty   packages it anyway, for a dry run
# The zip holds one folder, "Sample Found - VST - Wren", which goes in "VST2 Plugins" on a drive of a stock MPC
# (MPC OS 3.10.1 or later). That shape and the zip's name are what the Open MPC catalog reads (docs/CATALOG.md in
# open-mpc/mpc-vst-plugins), and it reads a release only when the zip is the one zip there. The version is declared
# twice in the source, and the two have to agree.
set -euo pipefail
cd "$(dirname "$0")/.."
SKIN="Sample Found - VST - Wren"
VST2="vst/build/VST2 Plugins"

[ "${1:-}" = "--allow-dirty" ] || [ -z "$(git status --porcelain)" ] ||
  { git status --short; echo "uncommitted changes: commit them first, or pass --allow-dirty for a dry run"; exit 1; }

# "0.3.0.0" and "0.3.0" both name 0.3; "0.1.3.0" names 0.1.3.
norm() { local v=$1; while [[ $v =~ ^[0-9]+\.[0-9]+(\.[0-9]+)*\.0$ ]]; do v=${v%.0}; done; echo "$v"; }
# The comment on PLUG_VERSION has to open with the dotted version; anything after it is free.
V_C=$(sed -nE 's|^#define PLUG_VERSION[[:space:]]+[0-9]+[[:space:]]*/\*[[:space:]]*([0-9]+(\.[0-9]+)+).*|\1|p' vst/render_vst.c)
V_SKIN=$(sed -nE 's/^VERSION = "([0-9.]+)"$/\1/p' tools/make_skin.py)
VERSION=$(norm "$V_C")
if [ -z "$V_C" ] || [ "$(norm "$V_SKIN")" != "$VERSION" ]; then
  echo "the version is declared twice and the two do not agree:"
  echo "  vst/render_vst.c     the comment on PLUG_VERSION: ${V_C:-(not found)}"
  echo "  tools/make_skin.py   VERSION: ${V_SKIN:-(not found)}"
  exit 1
fi
V_FULL=$VERSION; while [[ $V_FULL != *.*.* ]]; do V_FULL=$V_FULL.0; done   # the catalog wants X.Y.Z
ZIP="Wren-$V_FULL-mpc-sdk.zip"
echo "== packaging $ZIP"

# The page tools write into the page folder without clearing it, so a file a later version stopped
# making would still be there and go out in the zip. The folder is build output, all of it remade below.
rm -rf "vst/build/skin/$SKIN"
vst/build.sh
for f in "vst/build/skin/$SKIN/version.xml" "vst/build/skin/$SKIN/Plugin Skins/TUI.json" \
         "$VST2/$SKIN/plugin.json" "$VST2/$SKIN/VST/render-arm32.so" "$VST2/$SKIN/VST/render-arm64.so" "$VST2/$SKIN/Plugin Skins/TUI.json"; do
  [ -f "$f" ] || { echo "the build did not write $f"; exit 1; }
done
# A stock MPC reads this version, not the two above.
grep -q "\"version\": \"$V_C\"" "$VST2/$SKIN/plugin.json" || { echo "plugin.json does not say $V_C"; exit 1; }

echo "== zipping"
STAGE=dist/.stage
rm -rf "$STAGE" "dist/$ZIP" "dist/$ZIP.sha256"
mkdir -p "$STAGE"
cp -Rp "$VST2/$SKIN" "$STAGE/"
cp -p LICENSE.md "$STAGE/$SKIN/"   # the zip travels by itself, so the license goes in it
find "$STAGE" -name .DS_Store -delete
(cd "$STAGE" && zip -q -X -r "../$ZIP" "$SKIN")
rm -rf "$STAGE"
(cd dist && shasum -a 256 "$ZIP" > "$ZIP.sha256" && shasum -a 256 -c "$ZIP.sha256")
unzip -l "dist/$ZIP"
echo "upload the zip in dist/ and its .sha256 with the release"
