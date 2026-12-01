#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors
"""Pack the BMP glyphs in a BDF font into fixed 32-byte, sector-aligned records."""
from pathlib import Path
import struct
import sys

source, target = map(Path, sys.argv[1:])
records = bytearray(65536 * 32)
count = 0
for glyph in source.read_text(encoding='utf-8').split('STARTCHAR ')[1:]:
    metrics, bitmap = glyph.split('BITMAP\n', 1)
    fields = {parts[0]: parts[1:] for parts in map(str.split, metrics.splitlines()) if parts}
    cp = int(fields['ENCODING'][0])
    if not 128 <= cp < 65536:
        continue
    w, h, x, y = map(int, fields['BBX'])
    advance = int(fields['DWIDTH'][0])
    if not (0 < advance <= 32 and 0 <= w <= 16 and 0 <= h <= 16 and w * h <= 208):
        continue
    packed = bytearray(26)
    rows = bitmap.split('ENDCHAR', 1)[0].splitlines()
    for row, line in enumerate(rows):
        bits = int(line, 16)
        for column in range(w):
            pixel = row * w + column
            if bits & (1 << (4 * len(line) - 1 - column)):
                packed[pixel // 8] |= 0x80 >> (pixel & 7)
    offset = cp * 32
    records[offset:offset + 32] = struct.pack('<BBBBbb', advance, w, h, 0, x, y) + packed
    count += 1
target.write_bytes(b'JPF1' + bytes(508) + records)
print(f'{target}: {count} Unicode glyphs')
