#!/usr/bin/env bash
# Link the built SD module with the real installer parser, then run the ADJ app
# in Cortex-A9 emulation with test callbacks instead of camera firmware.
set -euo pipefail
if (( $# != 1 )); then printf 'Usage: %s SD-layout-directory\n' "$0" >&2; exit 2; fi
here=$(cd -- "$(dirname -- "$0")" && pwd)
root=$(cd -- "$here/../.." && pwd)
layout=$(realpath -- "$1")
[[ -f $layout/GRKIT/MODULES/DOOM.GRM ]]
grep -q 'if modulewords > 65536 goto reject' "$layout/SCRIPT/GRKIT/LOADER.TTL"
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
cp -- "$layout/GRKIT/MODULES/DOOM.GRM" "$scratch/DOOM.GRM"
clang=${CLANG:-clang}
arm=(--target=arm-none-eabi -mcpu=cortex-a9 -marm -mfloat-abi=soft)
(cd -- "$scratch"; printf '%s\n' '.section .rodata' '.balign 4' '.global package, package_end' \
    'package:' '.incbin "DOOM.GRM"' 'package_end:' | "$clang" "${arm[@]}" -x assembler -c -o grm.o -)
"$clang" "${arm[@]}" -std=gnu11 -O2 -ffreestanding -fno-builtin -fomit-frame-pointer \
    -DGRMOD_PROBE_OCCUPIED_END=1 -I"$root/runtime" -I"$root/runtime/sdk" \
    -c "$here/smoke-grm.c" -o "$scratch/smoke.o"
"${LLD:-ld.lld}" -static -e _start "$scratch/smoke.o" "$scratch/grm.o" -o "$scratch/smoke"
timeout 30s "${QEMU_ARM:-qemu-arm}" -cpu cortex-a9 "$scratch/smoke"
printf 'PASS: DOOM.GRM rejected a failed allocation, rendered full-screen, took input, freed memory on close, and restarted in ARM emulation\n'
