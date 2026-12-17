#!/usr/bin/env python3
"""Writes a plain 256x256 PNG icon (two plugs joined by a cord) using only the standard library."""
import struct, sys, zlib

N = 256
BG, FG, ACC = (32, 36, 44), (230, 233, 238), (232, 163, 61)

def px(x, y):
    # rounded square background
    r = 40
    cx = min(max(x, r), N - 1 - r); cy = min(max(y, r), N - 1 - r)
    if (x - cx) ** 2 + (y - cy) ** 2 > r * r:
        return (0, 0, 0, 0)
    # two sockets
    for sx in (74, 182):
        if (x - sx) ** 2 + (y - 128) ** 2 < 26 ** 2:
            return FG + (255,)
    # cord: a sagging curve between them
    t = (x - 74) / 108.0
    if 0 <= t <= 1 and abs(y - (128 + 46 * 4 * t * (1 - t))) < 5:
        return ACC + (255,)
    return BG + (255,)

rows = b"".join(b"\x00" + bytes(c for x in range(N) for c in px(x, y)) for y in range(N))

def chunk(tag, data):
    c = struct.pack(">I", len(data)) + tag + data
    return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", N, N, 8, 6, 0, 0, 0)) \
      + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b"")
open(sys.argv[1], "wb").write(png)
