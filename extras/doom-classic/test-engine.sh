#!/usr/bin/env bash
# Test launch/relaunch, movement, fire, and full-screen output of the packed ARM engine.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
root=$(cd -- "$here/../.." && pwd)
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
python3 "$here/verify-wad.py" "${1:-$root/target/doom-classic/puredoom/doom1.wad}" "$scratch/doom1.wad"
"$here/build-engine.sh" "$scratch/engine" "$scratch/doom1.wad"
cc=${CC:-cc}
opl=$root/target/doom-classic/music-tools/emu8950
"$cc" -O3 -DOPL_reset=ref_opl_reset -DOPL_writeReg=ref_opl_write \
    -c "$opl/emu8950.c" -o "$scratch/opl-ref.o"
"$cc" -O3 -fwrapv -I"$scratch/engine" "$here/test-opl.c" "$scratch/engine/opl-chip.c" \
    "$scratch/engine/music-image.S" "$scratch/opl-ref.o" "$opl/emuadpcm.c" \
    -Wl,-z,noexecstack -lm -o "$scratch/test-opl"
"$scratch/test-opl"
clang=${CLANG:-clang}
arm=(--target=arm-none-eabi -mcpu=cortex-a9 -marm)
(cd -- "$scratch"; printf '%s\n' '.section .rodata' '.balign 4' '.global test_wad' \
    'test_wad:' '.incbin "doom1.wad"' | "$clang" "${arm[@]}" -x assembler -c -o wad.o -)
"$clang" "${arm[@]}" -c "$scratch/engine/engine-image.S" -o "$scratch/image.o"
"$clang" "${arm[@]}" -std=gnu11 -O2 -ffreestanding -fno-builtin -fomit-frame-pointer \
    -I"$scratch/engine" -c "$here/smoke-engine.c" -o "$scratch/smoke.o"
"${LLD:-ld.lld}" -static --no-rosegment -e _start "$scratch/smoke.o" "$scratch/image.o" "$scratch/wad.o" -o "$scratch/smoke"
timeout 30s "${QEMU_ARM:-qemu-arm}" -cpu cortex-a9 "$scratch/smoke"
printf 'PASS: packed ARM DOOM rendered E1M1, moved, fired, and produced music and effects PCM at two writable-state addresses\n'
