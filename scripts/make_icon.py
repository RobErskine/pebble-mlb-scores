#!/usr/bin/env python3
"""Generate the app launcher icon: a baseball with red stitched seams.

Rendered at 8x and downsampled for clean anti-aliasing. A medium-gray outline
keeps it legible on a light launcher background; the white ball + red seams pop
on a dark one. Output: resources/images/menu_icon.png (28x28).
"""
import os

from PIL import Image, ImageDraw

SIZE = 25                   # Pebble caps menuIcon at 25x25
SS = 8                      # supersample factor
N = SIZE * SS
WHITE = (245, 245, 245, 255)
OUTLINE = (110, 110, 110, 255)
RED = (198, 12, 38, 255)    # MLB red

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "resources", "images", "menu_icon.png")


def seam_points(cx, cy, a, b, h, mirror):
    """Curve x(y) = cx -/+ a +/- b*(1-v^2): a ')' (or mirrored '(') seam."""
    pts = []
    steps = 60
    for i in range(steps + 1):
        v = (i / steps) * 2 - 1          # -1 .. 1
        bulge = b * (1 - v * v)
        if not mirror:
            x = cx - a + bulge           # left seam ')'
        else:
            x = cx + a - bulge           # right seam '('
        y = cy + v * h
        pts.append((x, y))
    return pts


def draw_seam(d, pts):
    d.line(pts, fill=RED, width=int(1.1 * SS), joint="curve")
    # Stitch ticks: short perpendicular dashes every few points.
    for i in range(4, len(pts) - 4, 9):
        x, y = pts[i]
        px, py = pts[i - 3]
        nx, ny = pts[i + 3]
        tx, ty = (nx - px), (ny - py)            # tangent
        ln = (tx * tx + ty * ty) ** 0.5 or 1
        ox, oy = -ty / ln, tx / ln               # normal
        t = 2.4 * SS
        d.line([(x - ox * t, y - oy * t), (x + ox * t, y + oy * t)],
               fill=RED, width=max(2, int(0.6 * SS)))


def write_icon():
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    cx = cy = N // 2
    r = N // 2 - SS  # 1px margin after downscale
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=WHITE,
              outline=OUTLINE, width=int(1.2 * SS))

    # a = seam distance from center at top/bottom; b = inward bulge at the middle;
    # h = seam half-height. Keeps both seams in the outer thirds (a gentle ')'/'(').
    a, b, h = N * 0.33, N * 0.10, N * 0.42
    draw_seam(d, seam_points(cx, cy, a, b, h, mirror=False))
    draw_seam(d, seam_points(cx, cy, a, b, h, mirror=True))

    small = img.resize((SIZE, SIZE), Image.LANCZOS)
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    small.save(OUT)
    # Upscaled preview of the final 25px icon (nearest = see real pixels).
    small.resize((SIZE * 8, SIZE * 8), Image.NEAREST).save(
        os.path.join(HERE, "icon_preview.png"))
    print("wrote", OUT, small.size)


if __name__ == "__main__":
    write_icon()
