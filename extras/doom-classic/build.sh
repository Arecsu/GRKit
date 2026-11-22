#!/usr/bin/env bash
# Build the pinned classic engine for desktop; the ARM object is for sizing only.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
root=$(cd -- "$here/../.." && pwd)
work="$root/target/doom-classic"
src="$work/puredoom"
rev=355cfbd16fac119718879239336ee2ea408886bd
mkdir -p -- "$work"
if [[ ! -d "$src/.git" ]]; then
    git clone -- https://github.com/Daivuk/PureDOOM.git "$src"
    git -C "$src" checkout --detach "$rev"
fi
if [[ $(git -C "$src" rev-parse HEAD) != "$rev" ]] || ! git -C "$src" diff --quiet HEAD --; then
    printf 'Expected clean PureDOOM checkout at %s: %s\n' "$rev" "$src" >&2
    exit 1
fi

read -r -a sdl_cflags <<< "$(pkg-config --cflags sdl3)"
read -r -a sdl_libs <<< "$(pkg-config --libs sdl3)"
common=(-std=gnu11 -O2 -fno-strict-aliasing -fwrapv
        -DDOOM_IMPLEMENT_PRINT -DDOOM_IMPLEMENT_MALLOC -DDOOM_IMPLEMENT_FILE_IO
        -DDOOM_IMPLEMENT_GETTIME -DDOOM_IMPLEMENT_EXIT -DDOOM_IMPLEMENT_GETENV)
"${CC:-cc}" "${common[@]}" -DDOOM_EXAMPLE_USE_SINGLE_HEADER -DSDL_MAIN_HANDLED \
    "${sdl_cflags[@]}" "$src/examples/SDL/sdl_example.c" "${sdl_libs[@]}" -lm -o "$work/doom"
"${CC:-cc}" -std=gnu11 -O2 -fno-strict-aliasing -fwrapv -isystem "$src" \
    "$here/smoke.c" "$here/game.c" -o "$work/doom-smoke"

# No libc options or SDL in this build. Section sizes measure this unlinked ARM
# build; they are not a lower bound and this object is not a GRM or firmware.
printf '#define DOOM_IMPLEMENTATION\n#include "PureDOOM.h"\n' | \
    "${CLANG:-clang}" --target=arm-none-eabi -march=armv7-a -mthumb -std=gnu11 -Oz \
    -fno-strict-aliasing -fwrapv -ffreestanding -isystem "$src" -x c -c -o "$work/puredoom-thumb.o" -
if command -v llvm-size >/dev/null 2>&1; then
    llvm-size "$work/puredoom-thumb.o"
fi
printf 'Desktop executable: %s\n' "$work/doom"
