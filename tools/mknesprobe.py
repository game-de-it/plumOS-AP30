#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors
"""Build an original NROM diagnostic cartridge with scrolling tiles and a pulse tone."""
import sys
from pathlib import Path

vrc7 = "--vrc7" in sys.argv[2:]

code = bytearray()
labels = {}
fixups = []

def emit(*values):
    code.extend(values)

def label(name):
    labels[name] = len(code)

def jump(opcode, target):
    emit(opcode, 0, 0)
    fixups.append((len(code) - 2, target, False))

def branch(opcode, target):
    emit(opcode, 0)
    fixups.append((len(code) - 1, target, True))

def load(value):
    emit(0xA9, value)

def store(address):
    emit(0x8D, address & 255, address >> 8)

def write(address, value):
    load(value)
    store(address)

label('reset')
emit(0x78, 0xD8, 0xA2, 0xFF, 0x9A)
write(0x2000, 0)
write(0x2001, 0)
for wait in ('vblank1', 'vblank2'):
    label(wait)
    emit(0x2C, 0x02, 0x20)
    branch(0x10, wait)
write(0x2006, 0x3F)
write(0x2006, 0)
for value in (0x0F, 0x12, 0x2A, 0x30):
    write(0x2007, value)
write(0x2006, 0x20)
write(0x2006, 0)
emit(0xA0, 4)
label('page')
emit(0xA2, 0)
label('tiles')
emit(0x8A, 0x29, 0x0F)
store(0x2007)
emit(0xE8)
branch(0xD0, 'tiles')
emit(0x88)
branch(0xD0, 'page')
if vrc7:
    for register, value in ((0x30, 0x12), (0x10, 0x70), (0x20, 0x17)):
        write(0x9010, register)
        write(0x9030, value)
else:
    write(0x4015, 1)
    write(0x4000, 0xBA)
    write(0x4002, 0xFD)
    write(0x4003, 0x08)
write(0x2005, 0)
write(0x2005, 0)
write(0x2000, 0x80)
write(0x2001, 0x0A)
label('wait')
jump(0x4C, 'wait')
label('nmi')
emit(0x48, 0xE6, 0, 0xA5, 0)
store(0x2005)
write(0x2005, 0)
write(0x4016, 1)
write(0x4016, 0)
if vrc7:
    write(0x9010, 0x10)
emit(0xAD, 0x16, 0x40, 0x29, 1, 0x09, 0x5E)
store(0x9030 if vrc7 else 0x4002)
emit(0x68, 0x40)
label('irq')
emit(0x40)
for offset, target, relative in fixups:
    address = labels[target]
    if relative:
        delta = address - (offset + 1)
        assert -128 <= delta <= 127
        code[offset] = delta & 255
    else:
        code[offset:offset + 2] = (0xC000 + address).to_bytes(2, 'little')
prg = code + bytes(16384 - 6 - len(code))
for vector in ('nmi', 'reset', 'irq'):
    prg.extend((0xC000 + labels[vector]).to_bytes(2, 'little'))
chr_data = bytearray(8192)
for tile in range(16):
    for y in range(8):
        chr_data[tile * 16 + y] = (0x81 >> (tile % 3)) if y in (0, 7) else 1 << (7 - (y + tile) % 8)
        chr_data[tile * 16 + y + 8] = ((0x3C << (tile % 2)) & 255) if (y + tile) % 4 == 0 else 0
flags = b'\x50\x50' if vrc7 else b'\x00\x00'
rom = b'NES\x1a\x01\x01' + flags + bytes(8) + prg + chr_data
output = Path(sys.argv[1])
if output.suffix == '.h':
    with output.open('w') as stream:
        stream.write('static const unsigned char probe_rom[] = {\n')
        for i in range(0, len(rom), 24):
            stream.write('    ' + ', '.join(str(x) for x in rom[i:i+24]) + ',\n')
        stream.write('};\n')
else:
    output.write_bytes(rom)
