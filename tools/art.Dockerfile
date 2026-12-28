# The image tools/make_art.sh draws the page artwork in: Python with Pillow, pinned so a rebuild
# draws the same pixels. Pillow 12.3 reads the site's WOFF2 fonts and their variable axes directly.
FROM python:3.11-slim
RUN pip install --no-cache-dir --root-user-action=ignore pillow==12.3.0
