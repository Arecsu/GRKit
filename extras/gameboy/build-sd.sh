#!/usr/bin/env bash
# Build the local GRMod module only; the exact-image runtime is packaged separately.
set -euo pipefail
usage() { printf 'Usage: %s [--rom] cartridge.gb [--out directory]\n' "$0"; }
rom= out=.
while (( $# )); do
    case "$1" in
        -h|--help) usage; exit 0 ;;
        --rom) [[ $# -ge 2 && -z $rom ]] || { usage >&2; exit 2; }; rom=$2; shift ;;
        --out) [[ $# -ge 2 && -n $2 ]] || { usage >&2; exit 2; }; out=$2; shift ;;
        -*) usage >&2; exit 2 ;;
        *) [[ -z $rom ]] || { usage >&2; exit 2; }; rom=$1 ;;
    esac
    shift
done
[[ -f $rom ]] || { usage >&2; exit 2; }
output=$(realpath -m -- "$out")/GAMEBOY.GRM
if [[ -e $output || -L $output ]]; then printf 'Output already exists: %s\n' "$output" >&2; exit 2; fi
here=$(cd -- "$(dirname -- "$0")" && pwd)
root=$(cd -- "$here/../.." && pwd)
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
mod=$scratch/module
mkdir -p -- "$mod/text"
python3 "$here/verify-cartridge.py" "$rom" "$mod/cartridge.gb"
cp -r -- "$here/"{module.toml,gameboy.c,checkpoint.S,fullscreen.h,battery.h,dmg-audio.h,shim,vendor} "$mod/"
cp -r -- "$root/extras/apphost-probe/tiles" "$mod/"
for lang in en ja ko zh-Hans zh-Hant; do
    printf 'title = "Game Boy (Experimental)"\nrows = ["Off", "Run (MENU exits)"]\n' > "$mod/text/$lang.toml"
done
cat > "$mod/cartridge.S" <<'ASM'
.section .rodata
.balign 4
.global grkit_gameboy_rom, grkit_gameboy_rom_end
grkit_gameboy_rom:
.incbin "cartridge.gb"
grkit_gameboy_rom_end:
.balign 4
.global grkit_gameboy_save_id
grkit_gameboy_save_id:
ASM
python3 - "$mod/cartridge.gb" >> "$mod/cartridge.S" <<'PY'
from hashlib import sha256
from pathlib import Path
from struct import unpack
import sys
key, tag = unpack('>II', sha256(Path(sys.argv[1]).read_bytes()).digest()[:8])
print(f'.long {key:#x}, {tag:#x}')
PY
(cd -- "$mod"; cargo run --manifest-path "$root/Cargo.toml" --locked -q -p grkit-cli -- \
    module build --dir . --out "$scratch/GAMEBOY.GRM" --objects "$scratch/objects" \
    --clang "${CLANG:-clang}" --lld "${LLD:-ld.lld}")
mkdir -p -- "$(dirname -- "$output")"
cp -- "$scratch/GAMEBOY.GRM" "$output"
printf 'Experimental GRMod module: %s\n' "$output"
