#!/usr/bin/env python3
"""Generate Rebble store listing icons at 80x80 and 144x144.

Same baseball design as the watch launcher icon (make_icon.py) but rendered
at the two sizes the Rebble app store expects. Outputs to the project root:
  icon_80.png   — small store icon
  icon_144.png  — large store icon / header image
"""
import os
from PIL import Image, ImageDraw

SS = 8          # supersample factor
WHITE   = (245, 245, 245, 255)
OUTLINE = (110, 110, 110, 255)
RED     = (198, 12, 38, 255)    # MLB red

HERE     = os.path.dirname(os.path.abspath(__file__))
PROJ_DIR = os.path.join(HERE, "..")


def seam_points(cx, cy, a, b, h, mirror):
    pts = []
    for i in range(61):
        v = (i / 60) * 2 - 1
        bulge = b * (1 - v * v)
        x = (cx + a - bulge) if mirror else (cx - a + bulge)
        y = cy + v * h
        pts.append((x, y))
    return pts


def draw_seam(d, pts, ss):
    d.line(pts, fill=RED, width=int(1.1 * ss), joint="curve")
    for i in range(4, len(pts) - 4, 9):
        x, y   = pts[i]
        px, py = pts[i - 3]
        nx, ny = pts[i + 3]
        tx, ty = nx - px, ny - py
        ln = (tx * tx + ty * ty) ** 0.5 or 1
        ox, oy = -ty / ln, tx / ln
        t = 2.4 * ss
        d.line([(x - ox * t, y - oy * t), (x + ox * t, y + oy * t)],
               fill=RED, width=max(2, int(0.6 * ss)))


def make_baseball(size):
    """Return a PIL Image of a baseball at `size`x`size`."""
    n   = size * SS
    img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d   = ImageDraw.Draw(img)
    cx  = cy = n // 2
    r   = n // 2 - SS
    d.ellipse([cx - r, cy - r, cx + r, cy + r],
              fill=WHITE, outline=OUTLINE, width=int(1.2 * SS))
    a, b, h = n * 0.33, n * 0.10, n * 0.42
    draw_seam(d, seam_points(cx, cy, a, b, h, mirror=False), SS)
    draw_seam(d, seam_points(cx, cy, a, b, h, mirror=True),  SS)
    return img.resize((size, size), Image.LANCZOS)


def main():
    for size, name in [(80, "icon_80.png"), (144, "icon_144.png")]:
        out = os.path.join(PROJ_DIR, name)
        img = make_baseball(size)
        img.save(out)
        print("wrote", out, img.size)


if __name__ == "__main__":
    main()
