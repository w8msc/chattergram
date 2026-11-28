#!/usr/bin/env python3
"""Draws the ChatterGram application icon (1024x1024 PNG) with the standard
library only: a rounded square with a row of orthogonal carriers under a
smooth spectral envelope.

    python3 tools/make_icon.py app/icons/chattergram.png
    python3 tools/make_icon.py app/icons/chattergram-256.png 256   # other sizes
"""

import math
import struct
import sys
import zlib

SIZE = 1024
SS = 3  # supersampling per axis for anti-aliased edges


def lerp(a, b, t):
    return a + (b - a) * t


def mix(c1, c2, t):
    return tuple(lerp(x, y, t) for x, y in zip(c1, c2))


TOP = (18, 94, 110)      # deep teal
BOTTOM = (10, 38, 64)    # navy
BAR_LOW = (255, 196, 92)  # amber
BAR_HIGH = (255, 244, 214)
MARGIN = 60
RADIUS = 200
CARRIERS = 13


def inside_rounded(x, y):
    lo, hi = MARGIN, SIZE - MARGIN
    if x < lo or x > hi or y < lo or y > hi:
        return False
    cx = min(max(x, lo + RADIUS), hi - RADIUS)
    cy = min(max(y, lo + RADIUS), hi - RADIUS)
    return (x - cx) ** 2 + (y - cy) ** 2 <= RADIUS ** 2


# Carrier bars: equal spacing, heights following a raised-cosine envelope.
left, right = 205, 819
pitch = (right - left) / (CARRIERS - 1)
bar_w = pitch * 0.46
base_y = 770
bars = []
for i in range(CARRIERS):
    x = left + i * pitch
    t = (i - (CARRIERS - 1) / 2) / ((CARRIERS - 1) / 2)
    env = 0.5 * (1 + math.cos(math.pi * t * 0.92))
    h = 120 + 420 * env
    bars.append((x - bar_w / 2, x + bar_w / 2, base_y - h))


def bar_at(x, y):
    if y > base_y:
        return None
    for x0, x1, top in bars:
        if x0 <= x <= x1 and y >= top:
            # Round the bar tops.
            r = (x1 - x0) / 2
            cx = (x0 + x1) / 2
            if y < top + r and (x - cx) ** 2 + (y - (top + r)) ** 2 > r * r:
                return None
            return (base_y - y) / (base_y - 230)
    return None


def envelope_at(x, y):
    """A thin glowing line over the bar tops."""
    if not (left - 40 <= x <= right + 40):
        return 0.0
    t = (x - (left + right) / 2) / ((right - left) / 2)
    env = 0.5 * (1 + math.cos(math.pi * max(-1.0, min(1.0, t)) * 0.92))
    ey = base_y - 120 - 420 * env - 34
    d = abs(y - ey)
    return max(0.0, 1.0 - d / 9.0)


def pixel(x, y):
    """RGBA for one sample point."""
    if not inside_rounded(x, y):
        return (0, 0, 0, 0)
    g = (y - MARGIN) / (SIZE - 2 * MARGIN)
    c = mix(TOP, BOTTOM, g)
    b = bar_at(x, y)
    if b is not None:
        c = mix(BAR_LOW, BAR_HIGH, min(1.0, max(0.0, b)))
    e = envelope_at(x, y)
    if e > 0 and b is None:
        c = mix(c, (190, 240, 255), e * 0.85)
    return (c[0], c[1], c[2], 255)


def render(size=SIZE):
    """Draws the SIZE x SIZE design at size x size pixels."""
    k = SIZE / size
    rows = []
    for py in range(size):
        row = bytearray([0])  # PNG filter: none
        for px in range(size):
            acc = [0.0, 0.0, 0.0, 0.0]
            for sy in range(SS):
                for sx in range(SS):
                    r, g, b, a = pixel((px + (sx + 0.5) / SS) * k, (py + (sy + 0.5) / SS) * k)
                    acc[0] += r * a
                    acc[1] += g * a
                    acc[2] += b * a
                    acc[3] += a
            n = SS * SS
            a = acc[3] / n
            if a > 0:
                row += bytes((round(acc[0] / acc[3]), round(acc[1] / acc[3]), round(acc[2] / acc[3]), round(a)))
            else:
                row += b"\0\0\0\0"
        rows.append(bytes(row))
    return b"".join(rows)


def write_png(path, raw, size=SIZE):
    def chunk(kind, data):
        c = struct.pack(">I", len(data)) + kind + data
        return c + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "chattergram.png"
    size = int(sys.argv[2]) if len(sys.argv) > 2 else SIZE
    write_png(out, render(size), size)
    print("wrote", out)
