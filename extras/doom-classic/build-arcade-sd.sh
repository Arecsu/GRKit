#!/usr/bin/env bash
# Combine the two exact-image SD apps. Keep user ROMs local.
set -euo pipefail
if (( $# != 4 )); then
    printf 'Usage: %s /path/to/GRMod/fwdc248b.bin doom1.wad[.gz] cartridge.gb new-output-directory\n' "$0" >&2
    exit 2
fi
firmware=$(realpath -- "$1")
wad=$(realpath -- "$2")
rom=$(realpath -- "$3")
out=$(realpath -m -- "$4")
if [[ -e "$out" || -L "$out" ]]; then printf 'Output already exists: %s\n' "$out" >&2; exit 2; fi
here=$(cd -- "$(dirname -- "$0")" && pwd)
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
"$here/build-sd.sh" "$firmware" "$wad" "$scratch/layout"
"$here/../gameboy/build-sd.sh" --rom "$rom" --out "$scratch/layout/GRKIT/MODULES"
python3 - "$scratch/layout/GRKIT/MODULES" <<'PY'
import struct
import sys
from pathlib import Path
files = sorted(Path(sys.argv[1]).glob('*.GRM'))
assert {p.name for p in files} == {'DOOM.GRM', 'GAMEBOY.GRM'}
code_bytes = rw_bytes = 0
for p in files:
    magic, version, abi, ident, revision, code, data, bss = struct.unpack_from('<III8sIIII', p.read_bytes())
    if magic != 0x4d4b5247:
        sys.exit(f'Not a GRM: {p}')
    print(f'{p.name}: {code:,} read-only bytes, {data + bss:,} script bytes')
    code_bytes += code
    rw_bytes += data + bss
# Leave room for shared tables in the nominal 256 KiB plan.
if code_bytes > 10 * 1024**2 or rw_bytes > 240 * 1024:
    sys.exit('Combined layout exceeded reserved code/BSS budgets')
PY
"$here/test-sd.sh" "$scratch/layout"
"$here/../gameboy/test-sd.sh" --layout "$scratch/layout"
mv -- "$scratch/layout" "$out"
printf 'Combined experimental SD layout: %s\n' "$out"
