#!/usr/bin/env python3
"""Draws the ChatterGram application icon with the standard library only: the
spectrum of an OFDM signal, four equally strong carriers that overlap, each
one at its peak where all the others cross zero.

    python3 tools/make_icon.py                    # every icon in the repository
    python3 tools/make_icon.py icon.png 256       # one file, 256x256 pixels
    python3 tools/make_icon.py icon.png 256 ios   # full square, no transparency
"""

import json
import math
import os
import struct
import sys
import zlib

SIZE = 1024  # the design's own units
SS = 4       # supersampling per axis for anti-aliased edges

TOP = (18, 94, 110)   # deep teal
BOTTOM = (10, 38, 64) # navy
MARGIN = 60
RADIUS = 200

CARRIERS = [
    (255, 118, 97),   # coral
    (255, 196, 92),   # amber
    (130, 226, 140),  # green
    (94, 220, 240),   # cyan
]
SPACING = 124         # between carriers; also where each one crosses zero
BASE_Y = 690          # zero level
HEIGHT = 480
LEFT, RIGHT = 140, 884
STROKE = 27
FILL = 45 / 255       # opacity under each peak


# Android's adaptive icon: a 108 dp canvas that each phone crops to its own
# shape; only the central circle, 66 dp across, is sure to be visible.
ADAPTIVE_DP = 108
SAFE_RADIUS_DP = 33


def inside_rounded(x, y):
    lo, hi = MARGIN, SIZE - MARGIN
    if x < lo or x > hi or y < lo or y > hi:
        return False
    cx = min(max(x, lo + RADIUS), hi - RADIUS)
    cy = min(max(y, lo + RADIUS), hi - RADIUS)
    return (x - cx) ** 2 + (y - cy) ** 2 <= RADIUS ** 2


def centre(i):
    return SIZE / 2 + (i - (len(CARRIERS) - 1) / 2) * SPACING


def curve(i, x):
    """Height (y) of carrier i's spectrum, sin(pi u) / (pi u)."""
    u = math.pi * (x - centre(i)) / SPACING
    return BASE_Y - HEIGHT * (math.sin(u) / u if abs(u) > 1e-9 else 1.0)


def stroke_span(i, x):
    """Top and bottom of carrier i's line at x: everything within half the
    line's width of the curve, so it is equally thick on slopes and peaks."""
    r = STROKE / 2
    lo, hi = math.inf, -math.inf
    steps = 54
    for k in range(steps + 1):
        dx = -r + 2 * r * k / steps
        if LEFT <= x + dx <= RIGHT:
            y, h = curve(i, x + dx), math.sqrt(max(0.0, r * r - dx * dx))
            lo, hi = min(lo, y - h), max(hi, y + h)
    return lo, hi


def column(x):
    """What the carriers cover at x: (first y, last y, color, opacity), in
    drawing order: the areas under the peaks, then the lines."""
    spans = []
    for i, color in enumerate(CARRIERS):
        if abs(x - centre(i)) < SPACING:
            spans.append((curve(i, x), BASE_Y, color, FILL))
    for i, color in enumerate(CARRIERS):
        lo, hi = stroke_span(i, x)
        if lo < hi:
            spans.append((lo, hi, color, 1.0))
    return spans


def render(size, full_square=False):
    """Rows of pixels, RGBA, or RGB for a full square."""
    n = size * SS
    if full_square:  # the tile's inside, without its margin and corners
        coords = [MARGIN + (k + 0.5) * (SIZE - 2 * MARGIN) / n for k in range(n)]
    else:
        coords = [(k + 0.5) * SIZE / n for k in range(n)]
    columns = [column(x) for x in coords]
    rows = []
    for py in range(size):
        acc = [[0.0, 0.0, 0.0, 0] for _ in range(size)]
        for y in coords[py * SS:(py + 1) * SS]:
            t = min(1.0, max(0.0, (y - MARGIN) / (SIZE - 2 * MARGIN)))
            back = [a + (b - a) * t for a, b in zip(TOP, BOTTOM)]
            for k, x in enumerate(coords):
                if not full_square and not inside_rounded(x, y):
                    continue
                c = back
                for lo, hi, color, opacity in columns[k]:
                    if lo <= y <= hi:
                        c = [a + (b - a) * opacity for a, b in zip(c, color)]
                p = acc[k // SS]
                p[0] += c[0]
                p[1] += c[1]
                p[2] += c[2]
                p[3] += 1
        row = bytearray([0])  # PNG filter: none
        for r, g, b, count in acc:
            if count:
                row += bytes((round(r / count), round(g / count), round(b / count)))
            else:
                row += b"\0\0\0"
            if not full_square:
                row.append(round(255 * count / (SS * SS)))
        rows.append(bytes(row))
    return b"".join(rows)


def adaptive_frame():
    """The square of the design (left, top, side) that fills the adaptive
    canvas, so that the carriers just fit the safe circle."""
    points = []
    for i in range(len(CARRIERS)):
        for x in range(int(LEFT - STROKE), int(RIGHT + STROKE) + 1):
            lo, hi = stroke_span(i, x)
            if lo < hi:
                points += [(x, lo), (x, hi)]
    cx = SIZE / 2
    cy = (min(y for _, y in points) + max(y for _, y in points)) / 2
    radius = max(math.hypot(x - cx, y - cy) for x, y in points)
    side = radius * ADAPTIVE_DP / SAFE_RADIUS_DP
    return cx - side / 2, cy - side / 2, side


def render_foreground(size):
    """Rows of RGBA pixels: the carriers alone, on transparency."""
    n = size * SS
    left, top, side = adaptive_frame()
    columns = [column(left + (k + 0.5) * side / n) for k in range(n)]
    rows = []
    for py in range(size):
        acc = [[0.0, 0.0, 0.0, 0.0] for _ in range(size)]
        for sy in range(py * SS, (py + 1) * SS):
            y = top + (sy + 0.5) * side / n
            for k, spans in enumerate(columns):
                c = (0.0, 0.0, 0.0, 0.0)  # premultiplied by the opacity
                for lo, hi, color, opacity in spans:
                    if lo <= y <= hi:
                        over = (*(v * opacity for v in color), opacity)
                        c = [a * (1 - opacity) + b for a, b in zip(c, over)]
                p = acc[k // SS]
                for j in range(4):
                    p[j] += c[j]
        row = bytearray([0])  # PNG filter: none
        for r, g, b, a in acc:
            if a:
                row += bytes(min(255, round(v / a)) for v in (r, g, b))
                row.append(round(255 * a / (SS * SS)))
            else:
                row += b"\0\0\0\0"
        rows.append(bytes(row))
    return b"".join(rows)


def write_adaptive(res):
    """The layers of Android's adaptive icon (Android 8 and later)."""
    for density, scale in (("mdpi", 1), ("hdpi", 1.5), ("xhdpi", 2), ("xxhdpi", 3), ("xxxhdpi", 4)):
        size = round(ADAPTIVE_DP * scale)
        folder = os.path.join(res, f"drawable-{density}")
        os.makedirs(folder, exist_ok=True)
        write_png(os.path.join(folder, "ic_launcher_foreground.png"), size, raw=render_foreground(size))
    xml = {
        "drawable/ic_launcher_background.xml": f"""\
<shape xmlns:android="http://schemas.android.com/apk/res/android" android:shape="rectangle">
    <gradient
        android:angle="270"
        android:startColor="#{bytes(TOP).hex().upper()}"
        android:endColor="#{bytes(BOTTOM).hex().upper()}" />
</shape>
""",
        "mipmap-anydpi-v26/ic_launcher.xml": """\
<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">
    <background android:drawable="@drawable/ic_launcher_background" />
    <foreground android:drawable="@drawable/ic_launcher_foreground" />
    <monochrome android:drawable="@drawable/ic_launcher_foreground" />
</adaptive-icon>
""",
    }
    for name, text in xml.items():
        path = os.path.join(res, name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w") as f:
            f.write('<?xml version="1.0" encoding="utf-8"?>\n<!-- Written by tools/make_icon.py -->\n' + text)
        print("wrote", path)


def write_png(path, size, full_square=False, raw=None):
    def chunk(kind, data):
        c = struct.pack(">I", len(data)) + kind + data
        return c + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    raw = raw or render(size, full_square)
    ihdr = struct.pack(">IIBBBBB", size, size, 8, 2 if full_square else 6, 0, 0, 0)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))
    print("wrote", path)


def write_all():
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    icons = os.path.join(root, "app", "icons")
    write_png(os.path.join(icons, "chattergram.png"), 1024)
    for size in (256, 512):
        write_png(os.path.join(icons, f"chattergram-{size}.png"), size)
    for res in ("app/android/res", "mobile/android/app/src/main/res"):
        for density, size in (("mdpi", 48), ("hdpi", 72), ("xhdpi", 96), ("xxhdpi", 144), ("xxxhdpi", 192)):
            write_png(os.path.join(root, res, f"mipmap-{density}", "ic_launcher.png"), size)
    write_adaptive(os.path.join(root, "mobile/android/app/src/main/res"))
    # iOS rounds the corners itself and doesn't allow transparency.
    ios = os.path.join(root, "mobile/ios/Runner/Assets.xcassets/AppIcon.appiconset")
    with open(os.path.join(ios, "Contents.json")) as f:
        images = json.load(f)["images"]
    for name, size in sorted({(i["filename"], round(float(i["size"].split("x")[0]) * int(i["scale"][0])))
                              for i in images if "filename" in i}):
        write_png(os.path.join(ios, name), size, full_square=True)


if __name__ == "__main__":
    if len(sys.argv) > 1:
        write_png(sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else SIZE, sys.argv[3:] == ["ios"])
    else:
        write_all()
