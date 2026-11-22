#!/usr/bin/env bash
# Test the pinned engine using an exact shareware IWAD, raw or gzip-compressed.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
work=$(cd -- "$here/../.." && pwd)/target/doom-classic
if (( $# > 2 )); then
    printf 'Usage: %s [doom1.wad[.gz]] [frame.ppm]\n' "$0" >&2
    exit 2
fi
input=${1:-$work/puredoom/doom1.wad}
frame=${2:-$work/e1m1-memory.ppm}
if [[ $(git -C "$work/puredoom" rev-parse HEAD) != 355cfbd16fac119718879239336ee2ea408886bd ]] ||
    ! git -C "$work/puredoom" diff --quiet HEAD --; then
    printf 'Run %s/build.sh to prepare the pinned PureDOOM source.\n' "$here" >&2
    exit 1
fi
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
python3 "$here/verify-wad.py" "$input" "$scratch/doom1.wad"
if [[ ${GRKIT_DOOM_ARM:-0} == 1 ]]; then
    flags=(--target=arm-none-eabi -mcpu=cortex-a9 -mfpu=vfpv3-d16 -mfloat-abi=softfp
           -ffreestanding -fno-builtin -fno-strict-aliasing -fwrapv -fno-stack-protector -Oz)
    clang=${CLANG:-clang}
    "$clang" "${flags[@]}" -mthumb -DGAME_FREESTANDING -isystem "$work/puredoom" \
        -c "$here/game.c" -o "$scratch/game.o"
    "$clang" "${flags[@]}" -marm -c "$here/smoke-arm.c" -o "$scratch/smoke-arm.o"
    "$clang" "${flags[@]}" -c "$here/game-arm.S" -o "$scratch/platform.o"
    (cd -- "$scratch"; printf '%s\n' '.section .rodata' '.balign 4' '.global test_wad' \
        'test_wad:' '.incbin "doom1.wad"' | "$clang" --target=arm-none-eabi -mcpu=cortex-a9 \
        -x assembler -c -o wad.o -)
    "${LLD:-ld.lld}" -static -e _start "$scratch/game.o" "$scratch/platform.o" \
        "$scratch/smoke-arm.o" "$scratch/wad.o" -o "$scratch/doom-smoke-arm"
    timeout 30s "${QEMU_ARM:-qemu-arm}" -cpu cortex-a9 "$scratch/doom-smoke-arm" > "$frame"
    printf 'PASS: ARM Cortex-A9 emulation, E1M1, movement and fire; frame: %s\n' "$frame"
    exit 0
fi
# Add -m32 via CC_FLAGS on a multilib Linux x86 host to test the target word size.
read -r -a flags <<< "${CC_FLAGS:-}"
"${CC:-cc}" "${flags[@]}" -std=gnu11 -O2 -fno-strict-aliasing -fwrapv \
    -isystem "$work/puredoom" "$here/smoke.c" "$here/game.c" -o "$scratch/doom-smoke"
timeout 20s "$scratch/doom-smoke" "$scratch/doom1.wad" "$frame"
