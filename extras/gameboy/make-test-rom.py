# SPDX-License-Identifier: WTFPL
"""Build a tiny original Game Boy test ROM (no third-party code or data).

The test cartridge shows a four-shade pattern that scrolls with the d-pad;
A inverts the palette and Start selects a different palette. It also probes
MBC3 RAM and an invalid RTC register. The logo area is empty (no boot ROM).
"""
import argparse
from pathlib import Path


def build(variant="pattern"):
    code = bytearray(); labels = {}; fix = []
    def emit(*b): code.extend(b)
    def label(n): labels[n] = len(code)
    def jr(op, n): fix.append((len(code) + 1, n)); emit(op, 0)
    ORG = 0x150
    def ld16(op, value):          # ld r16,imm16 ; value may be a label
        emit(op, 0, 0)
        if isinstance(value, str): fix.append((len(code) - 2, ('abs', value)))
        else: code[-2:] = bytes([value & 255, value >> 8])
    emit(0xf3)                    # di
    ld16(0x31, 0xfffe)            # ld sp,fffe
    ld16(0x21, 0xa000)            # hl = cart RAM window
    ld16(0x11, 0x4000)            # de = bank select
    emit(0x3e, 0x0a, 0xea, 0, 0) # enable RAM
    emit(0x3e, 0x03, 0x12)       # select RAM bank 3
    emit(0x7e, 0xb7); jr(0x20, 'fault')  # bank starts at zero, including on reopen
    emit(0x36, 0x55)             # write a marker to bank 3
    emit(0xaf, 0x12, 0x7e, 0xb7); jr(0x20, 'fault')  # bank 0 stays zero
    emit(0x3e, 0x03, 0x12, 0x7e, 0xfe, 0x55); jr(0x20, 'fault')
    emit(0x3e, 0xff, 0x12, 0x36, 0x00, 0x7e, 0xfe, 0xff)  # invalid RTC bank
    jr(0x28, 'wait0')
    label('fault'); emit(0xd3)   # unreachable unless the RAM/RTC test failed
    label('wait0'); emit(0xf0, 0x44, 0xfe, 144); jr(0x38, 'wait0')   # wait LY>=144
    emit(0xaf, 0xe0, 0x40)        # LCDC=0 (off)
    ld16(0x21, 0x8000); ld16(0x11, 'tiles'); ld16(0x01, 64); emit(0xcd, 0, 0); fix.append((len(code) - 2, ('abs', 'copy')))
    ld16(0x21, 0x9800); ld16(0x11, 'map'); ld16(0x01, 1024); emit(0xcd, 0, 0); fix.append((len(code) - 2, ('abs', 'copy')))
    emit(0xaf, 0xe0, 0x42, 0xe0, 0x43)          # SCY=SCX=0
    emit(0x3e, 0xe4, 0xe0, 0x47)                # BGP
    emit(0x3e, 0x91, 0xe0, 0x40)                # LCD on, BG on, tiles at 8000
    label('main')
    label('vb'); emit(0xf0, 0x44, 0xfe, 144); jr(0x20, 'vb')         # wait LY==144
    emit(0x3e, 0x20, 0xe0, 0x00, 0xf0, 0x00, 0xf0, 0x00, 0x2f, 0xe6, 0x0f, 0x47)   # b = pressed d-pad
    emit(0xcb, 0x40); jr(0x28, 'nr'); emit(0xf0, 0x43, 0x3c, 0xe0, 0x43); label('nr')   # right: SCX++
    emit(0xcb, 0x48); jr(0x28, 'nl'); emit(0xf0, 0x43, 0x3d, 0xe0, 0x43); label('nl')   # left:  SCX--
    emit(0xcb, 0x50); jr(0x28, 'nu'); emit(0xf0, 0x42, 0x3d, 0xe0, 0x42); label('nu')   # up:    SCY--
    emit(0xcb, 0x58); jr(0x28, 'nd'); emit(0xf0, 0x42, 0x3c, 0xe0, 0x42); label('nd')   # down:  SCY++
    emit(0x3e, 0x10, 0xe0, 0x00, 0xf0, 0x00, 0x2f, 0x47)    # b = pressed buttons
    emit(0x3e, 0x1b, 0xcb, 0x40); jr(0x20, 'palette')         # A: inverted
    emit(0x3e, 0x39, 0xcb, 0x58); jr(0x20, 'palette')         # Start: rotated
    emit(0x3e, 0xe4)                                          # neither: normal
    label('palette'); emit(0xe0, 0x47)
    emit(0x3e, 0x30, 0xe0, 0x00)
    label('nvb'); emit(0xf0, 0x44, 0xfe, 144); jr(0x28, 'nvb')       # wait LY!=144
    jr(0x18, 'main')
    label('copy')                 # hl=dst de=src bc=len
    emit(0x1a, 0x22, 0x13, 0x0b, 0x78, 0xb1); jr(0x20, 'copy'); emit(0xc9)
    label('tiles')
    for lo, hi in [(0, 0), (0xff, 0), (0, 0xff), (0xff, 0xff)]: emit(*([lo, hi] * 8))
    label('map')
    for y in range(32):
        for x in range(32):
            ring = max(abs(x % 8 - 4), abs(y % 8 - 4))
            emit(ring & 3 if ring < 4 else (x + y) & 3)
    for at, target in fix:
        if isinstance(target, tuple):
            value = ORG + labels[target[1]]; code[at] = value & 255; code[at + 1] = value >> 8
        else:
            delta = labels[target] - (at + 1)
            if not -128 <= delta < 128: raise ValueError('jr range ' + target)
            code[at] = delta & 255
    rom = bytearray(0x8000)
    rom[0x100:0x104] = bytes([0x00, 0xc3, 0x50, 0x01])    # nop ; jp 0150
    rom[0x134:0x134 + 8] = b'GRKITEST'
    if variant == 'pattern':
        rom[0x147], rom[0x149] = 0x12, 3  # MBC3 + volatile RAM; 32 KiB RAM
    elif variant == 'battery':
        rom[0x147], rom[0x149] = 0x13, 3  # Pokémon Red's MBC3 + RAM + battery
        # Left-only pulse 2, increment a byte in RAM bank 3, then LCD-off HALT.
        code = bytes.fromhex('f3 3e 77 e0 24 3e 20 e0 25 3e 80 e0 16 3e f0 e0 17'
                             ' 3e 00 e0 18 3e 87 e0 19 3e 0a ea 00 00 3e 03 ea 00 40'
                             ' 21 00 a0 34 af e0 40 76 d3')
    elif variant == 'fault':
        code = bytes([0xd3])             # invalid/unused opcode
    elif variant == 'halt':
        code = bytes([0xf3, 0xaf, 0xe0, 0x40, 0x76, 0xd3])  # LCD off, HALT, no IRQ
    rom[0x150:0x150 + len(code)] = code
    check = 0
    for i in range(0x134, 0x14d): check = (check - rom[i] - 1) & 255
    rom[0x14d] = check
    return bytes(rom)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--variant', choices=('pattern', 'fault', 'halt', 'battery'), default='pattern')
    args = parser.parse_args()
    args.output.write_bytes(build(args.variant))
