#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Check and stage a single user-supplied cartridge for the DMG core."""
import sys
from pathlib import Path

MAX_ROM_BYTES = 4 << 20
# Standard DMG-compatible controllers provided by the pinned Peanut-GB core.
CARTRIDGE_TYPES = {0x00, 0x01, 0x02, 0x03, 0x05, 0x06, 0x08, 0x09,
                   0x0F, 0x10, 0x11, 0x12, 0x13, 0x19, 0x1A, 0x1B}


def validate(rom):
    if len(rom) < 0x150:
        raise ValueError("missing Game Boy cartridge header")
    if len(rom) > MAX_ROM_BYTES:
        raise ValueError("ROM exceeds 4 MiB; the 5 MiB module code limit includes the emulator")
    if rom[0x143] == 0xC0:
        raise ValueError("Game Boy Color-only cartridge; this core emulates the original Game Boy")
    if rom[0x147] not in CARTRIDGE_TYPES:
        raise ValueError(f"unsupported cartridge type 0x{rom[0x147]:02x}")
    if rom[0x148] > 7 or len(rom) != (0x8000 << rom[0x148]):
        raise ValueError("file length does not match a supported cartridge ROM size")
    if rom[0x149] > 5:
        raise ValueError(f"unsupported cartridge RAM size code 0x{rom[0x149]:02x}")
    if rom[0x14D] != -sum(byte + 1 for byte in rom[0x134:0x14D]) % 256:
        raise ValueError("invalid cartridge header checksum")


if __name__ == "__main__":
    try:
        with open(sys.argv[1], "rb") as inp:
            rom = inp.read(MAX_ROM_BYTES + 1)
        validate(rom)
        Path(sys.argv[2]).write_bytes(rom)
    except (OSError, ValueError) as error:
        sys.exit(f"Cartridge: {error}")
