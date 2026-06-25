#!/usr/bin/env python3
"""Fetch + rasterize the 30 MLB team logos into tiny PNGs for the watch.

MLB only publishes SVG logos, which Pebble can't render. ESPN serves raster
PNGs per team, so we pull those, downscale, and composite onto a white chip so
each logo stays legible on both the normal (white) and highlighted (colored)
MenuLayer rows. Output is named by MLB team id so the C side maps id -> resource.

Run once from the project root:  python3 scripts/fetch_logos.py
Bundled output (committed): resources/images/logos/<mlbId>.png  (30 px square)
"""
import os
import sys
import urllib.request

from PIL import Image

from make_icon import write_icon

# (MLB Stats API team id, ESPN logo code). ESPN code == MLB abbreviation
# lowercased, except White Sox (chw, not cws).
TEAMS = [
    (108, "laa"), (109, "ari"), (110, "bal"), (111, "bos"), (112, "chc"),
    (113, "cin"), (114, "cle"), (115, "col"), (116, "det"), (117, "hou"),
    (118, "kc"),  (119, "lad"), (120, "wsh"), (121, "nym"), (133, "oak"),
    (134, "pit"), (135, "sd"),  (136, "sea"), (137, "sf"),  (138, "stl"),
    (139, "tb"),  (140, "tex"), (141, "tor"), (142, "min"), (143, "phi"),
    (144, "atl"), (145, "chw"), (146, "mia"), (147, "nyy"), (158, "mil"),
]

SIZE = 26  # final chip is SIZE x SIZE px (matches LOGO_PX in main.c)
LOGO_URL = "https://a.espncdn.com/i/teamlogos/mlb/500/{code}.png"

HERE = os.path.dirname(os.path.abspath(__file__))
OUT_DIR = os.path.join(HERE, "..", "resources", "images", "logos")


def fetch(url):
    req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
    with urllib.request.urlopen(req, timeout=20) as r:
        return r.read()


def make_chip(png_bytes):
    """Downscale the source logo to fit inside SIZE, centered on a white chip."""
    from io import BytesIO
    src = Image.open(BytesIO(png_bytes)).convert("RGBA")
    pad = 2
    target = SIZE - 2 * pad
    src.thumbnail((target, target), Image.LANCZOS)
    chip = Image.new("RGBA", (SIZE, SIZE), (255, 255, 255, 255))
    x = (SIZE - src.width) // 2
    y = (SIZE - src.height) // 2
    chip.paste(src, (x, y), src)
    return chip.convert("RGB")


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    ok, fail = 0, []
    for team_id, code in TEAMS:
        out = os.path.join(OUT_DIR, "%d.png" % team_id)
        try:
            chip = make_chip(fetch(LOGO_URL.format(code=code)))
            chip.save(out)
            ok += 1
            print("ok  %3d %-4s -> %s" % (team_id, code, out))
        except Exception as e:  # noqa: BLE001 - report and continue
            fail.append((team_id, code, str(e)))
            print("ERR %3d %-4s : %s" % (team_id, code, e), file=sys.stderr)

    write_icon()  # app launcher baseball icon (scripts/make_icon.py)

    print("\n%d ok, %d failed" % (ok, len(fail)))
    if fail:
        print("failed:", fail, file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
