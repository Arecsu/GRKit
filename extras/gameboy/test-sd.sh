#!/usr/bin/env bash
# Build homebrew fixtures and run relocated GAMEBOY.GRM against an emulated ARM host.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
root=$(cd -- "$here/../.." && pwd)
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
clang=${CLANG:-clang}
arm=(--target=arm-none-eabi -mcpu=cortex-a9 -marm -mfloat-abi=soft)
"$clang" "${arm[@]}" -std=gnu11 -O2 -ffreestanding -fno-builtin -fomit-frame-pointer \
    -DGRMOD_PROBE_OCCUPIED_END=1 -I"$root/runtime" -I"$root/runtime/sdk" \
    -c "$here/smoke-grm.c" -o "$scratch/smoke.o"

if (( $# )); then
    if [[ $# != 2 || $1 != --layout ]]; then printf 'Usage: %s [--layout SD-directory]\n' "$0" >&2; exit 2; fi
    cp -- "$2/GRKIT/MODULES/GAMEBOY.GRM" "$scratch/"
    (cd -- "$scratch"; printf '%s\n' '.section .rodata' '.balign 4' \
        '.global package, package_end, test_variant' 'test_variant: .word 3' \
        'package:' '.incbin "GAMEBOY.GRM"' 'package_end:' | \
        "$clang" "${arm[@]}" -x assembler -c -o grm.o -)
    "${LLD:-ld.lld}" -static -e _start "$scratch/smoke.o" "$scratch/grm.o" -o "$scratch/smoke"
    timeout 30s "${QEMU_ARM:-qemu-arm}" -cpu cortex-a9 "$scratch/smoke"
    printf 'PASS: bundled cartridge rendered and exited in ARM/QEMU\n'
    exit 0
fi

python3 - "$here" <<'PY'
from pathlib import Path
import runpy
import sys

here = Path(sys.argv[1])
rom = runpy.run_path(str(here / 'make-test-rom.py'))['build']()
validate = runpy.run_path(str(here / 'verify-cartridge.py'))['validate']
validate(rom)


def check_bad(data, diagnostic):
    try:
        validate(data)
    except ValueError as exc:
        assert diagnostic in str(exc), str(exc)
    else:
        raise AssertionError(f'accepted invalid ROM ({diagnostic})')


def modify(offset, value):
    return rom[:offset] + bytes([value]) + rom[offset + 1:]


check_bad(rom[:0x14f], 'missing')
check_bad(rom[:-1], 'length')
check_bad(rom + bytes(4 << 20), 'exceeds')
check_bad(modify(0x143, 0xc0), 'Color-only')
check_bad(modify(0x147, 0xff), 'cartridge type')
check_bad(modify(0x148, 0xff), 'length')
check_bad(modify(0x149, 0xff), 'RAM size')
check_bad(modify(0x14d, rom[0x14d] ^ 1), 'checksum')
print('PASS: ROM validator accepts synthetic DMG and rejects invalid headers and lengths')
PY

for name in pattern fault halt battery; do
    variant=$scratch/$name
    mkdir -- "$variant"
    rom="$variant/homebrew test.gb"
    python3 "$here/make-test-rom.py" --variant "$name" "$rom"
    if [[ $name == pattern ]]; then
        # Test the enlarged code allowance with a valid 4 MiB banked ROM.
        python3 - "$rom" <<'PY'
from pathlib import Path
import sys

path = Path(sys.argv[1])
rom = bytearray(path.read_bytes().ljust(4 << 20, b'\0'))
rom[0x148] = 7
rom[0x14d] = -sum(b + 1 for b in rom[0x134:0x14d]) % 256
path.write_bytes(rom)
PY
        "$here/build-sd.sh" --rom "$rom" --out "$variant"
        id=0
    else
        "$here/build-sd.sh" "$rom" --out "$variant"
        case $name in fault) id=1;; halt) id=2;; battery) id=4;; esac
    fi
    (cd -- "$variant"; printf '%s\n' '.section .rodata' '.balign 4' \
        '.global package, package_end, test_variant' "test_variant: .word $id" \
        'package:' '.incbin "GAMEBOY.GRM"' 'package_end:' | \
        "$clang" "${arm[@]}" -x assembler -c -o grm.o -)
    "${LLD:-ld.lld}" -static -e _start "$scratch/smoke.o" "$variant/grm.o" -o "$variant/smoke"
    if timeout 30s "${QEMU_ARM:-qemu-arm}" -cpu cortex-a9 "$variant/smoke"; then
        printf 'PASS: %s cartridge in ARM/QEMU\n' "$name"
    else
        code=$?
        printf 'FAIL: %s cartridge ARM/QEMU smoke exited %s\n' "$name" "$code" >&2
        exit "$code"
    fi
done
