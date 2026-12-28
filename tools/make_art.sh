#!/bin/bash
# Draw the page artwork (tools/make_art.py) in Docker, with the fonts in fonts/. The image is built
# once and cached.
set -euo pipefail
cd "$(dirname "$0")/.."
docker build -q -t render-art -f tools/art.Dockerfile tools >/dev/null
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD":/w -w /w render-art python3 tools/make_art.py
