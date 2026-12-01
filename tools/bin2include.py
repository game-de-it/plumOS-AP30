#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors
"""Embed a small core-B binary into the application that loads it."""
import sys
from pathlib import Path

image = Path(sys.argv[1]).read_bytes()
with Path(sys.argv[2]).open('w') as output:
    output.write('static const unsigned char vrc7_core_b_image[] = {\n')
    for start in range(0, len(image), 24):
        output.write('    ' + ', '.join(map(str, image[start:start + 24])) + ',\n')
    output.write('};\n')
