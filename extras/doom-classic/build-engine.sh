#!/usr/bin/env bash
# Build the heap-backed DOOM engine, independent of camera firmware.
set -euo pipefail
if (( $# != 2 )); then printf 'Usage: %s new-output-directory verified-doom1.wad\n' "$0" >&2; exit 2; fi
here=$(cd -- "$(dirname -- "$0")" && pwd)
root=$(cd -- "$here/../.." && pwd)
src=$root/target/doom-classic/puredoom/PureDOOM.h
out=$(realpath -m -- "$1")
mkdir -- "$out"
python3 - "$src" "$out/PureDOOM.h" <<'PY'
from pathlib import Path
import hashlib
import sys
source = Path(sys.argv[1]).read_bytes()
assert hashlib.sha256(source).hexdigest() == 'ec16ce721436bf3fa4c338320afedd56a93c0b563a94ebf283718503c71ca780'
# Keep the pointers to mutable animation state out of the RO segment.
old = b'static anim_t_wi_stuff* anims_wi_stuff['
assert source.count(old) == 1
source = source.replace(old, b'static anim_t_wi_stuff* volatile anims_wi_stuff[')
old = b'    id = addsfx(id, vol, steptable[pitch], sep);'
assert source.count(old) == 1
source = source.replace(old, b'''    switch (id) {
    case sfx_pistol: doom_pending_sfx = 1; break;
    case sfx_shotgn: doom_pending_sfx = 2; break;
    case sfx_doropn: doom_pending_sfx = 3; break;
    case sfx_itemup: doom_pending_sfx = 4; break;
    case sfx_posit1: case sfx_posit2: case sfx_posit3: doom_pending_sfx = 5; break;
    case sfx_plpain: case sfx_popain: doom_pending_sfx = 6; break;
    case sfx_podth1: case sfx_podth2: case sfx_podth3: doom_pending_sfx = 7; break;
    }
    id = addsfx(id, vol, steptable[pitch], sep);''')
Path(sys.argv[2]).write_bytes(source)
PY
cp -- "$here/"{game.c,game.h,music-opl.h} "$out/"
wad=$(realpath -- "$2")
# Build-time only: the original GENMIDI bank and scores stay in the supplied
# IWAD. Fetch immutable renderer sources; they are not needed on the camera.
tools=$root/target/doom-classic/music-tools
mkdir -p -- "$tools"
fetch_pin() {
    local dest=$1 url=$2 pin=$3
    if [[ ! -d "$dest/.git" ]]; then
        git init -q "$dest"
        git -C "$dest" fetch -q --depth 1 "$url" "$pin"
        git -C "$dest" checkout -q --detach FETCH_HEAD
    fi
    [[ $(git -C "$dest" rev-parse HEAD) == "$pin" ]]
    git -C "$dest" diff --quiet HEAD --
}
fetch_pin "$tools/chocolate" https://github.com/chocolate-doom/chocolate-doom.git 410d96855b5df5410ff591a90efeafa889119224
fetch_pin "$tools/emu8950" https://github.com/digital-sound-antiques/emu8950.git bf9f0112e5bcbbbbd598212514601f9c992fb673
printf '%s\n' '/* Host-only MIDI parser configuration. */' > "$out/config.h"
"${CC:-cc}" -O2 -ffunction-sections -fdata-sections $(sdl2-config --cflags) \
    -I"$out" -I"$tools/chocolate/src" -I"$tools/chocolate/opl" \
    "$here/capture-opl.c" "$tools/chocolate/src/"{mus2mid,midifile,memio}.c \
    -Wl,--gc-sections -o "$out/capture-opl"
python3 "$here/pack-music.py" "$wad" "$out/capture-opl" "$out"
python3 "$here/patch-opl-chip.py" "$tools/emu8950" "$out"
printf '%s\n' '.section .rodata' '.balign 4' '.global doom_opl_tracks, doom_opl_tracks_end' \
    'doom_opl_tracks:' ".incbin \"$out/music.opl\"" 'doom_opl_tracks_end:' > "$out/music-image.S"
cat > "$out/engine.ld" <<'LD'
SECTIONS {
 . = 0;
 .text : { *(.text*) *(.rodata*) . = ALIGN(4); }
 . = 0x10000000;
 .data : { *(.data*) . = ALIGN(8); }
 .bss : { *(.bss*) *(COMMON) . = ALIGN(16); }
 /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment*) }
}
LD
clang=${CLANG:-clang}
arm=(--target=arm-none-eabi -mcpu=cortex-a9)
options=(-mthumb -mfpu=vfpv3-d16 -mfloat-abi=softfp -std=gnu11 -Oz \
    -ffreestanding -fno-builtin -fno-strict-aliasing -fwrapv -fropi -frwpi \
    -fno-unwind-tables -fno-asynchronous-unwind-tables)
"$clang" "${arm[@]}" "${options[@]}" -DGAME_FREESTANDING -DGAME_OPL_SCORE \
    -Wno-parentheses -Wno-enum-compare -Wno-deprecated-non-prototype \
    -c "$out/game.c" -o "$out/game.o"
"$clang" "${arm[@]}" "${options[@]}" -O3 -c "$out/opl-chip.c" -o "$out/opl-chip.o"
"$clang" "${arm[@]}" -c "$out/music-image.S" -o "$out/music-image.o"
"$clang" "${arm[@]}" -c "$here/game-arm.S" -o "$out/platform.o"
"${LLD:-ld.lld}" --emit-relocs -e game_dispatch -T "$out/engine.ld" \
    -o "$out/engine.elf" "$out/"{game,platform,opl-chip,music-image}.o
python3 "$here/pack-engine.py" "$out/engine.elf" "$out"
