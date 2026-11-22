#!/usr/bin/env bash
# Stage the experimental DOOM app for the exact GRMod 1.21 camera.
set -euo pipefail
if (( $# != 3 )); then
    printf 'Usage: %s /path/to/GRMod/fwdc248b.bin doom1.wad[.gz] new-output-directory\n' "$0" >&2
    exit 2
fi
input=$(realpath -- "$1")
wad=$(realpath -- "$2")
output=$(realpath -m -- "$3")
if [[ -e "$output" || -L "$output" ]]; then printf 'Output already exists: %s\n' "$output" >&2; exit 2; fi
here=$(cd -- "$(dirname -- "$0")" && pwd)
cd -- "$here/../.."
engine=$PWD/target/doom-classic/puredoom
if [[ $(git -C "$engine" rev-parse HEAD) != 355cfbd16fac119718879239336ee2ea408886bd ]] ||
    ! git -C "$engine" diff --quiet HEAD --; then
    printf 'Run %s/build.sh to fetch the pinned engine source.\n' "$here" >&2
    exit 1
fi
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
mod=$scratch/module
mkdir -p -- "$mod/text"
python3 "$here/verify-wad.py" "$wad" "$mod/doom1.wad"
"$here/build-engine.sh" "$scratch/engine" "$mod/doom1.wad"
cp -- "$here/"{game.h,engine-session.h,fullscreen.h,camera.c} "$scratch/engine/"{engine-layout.h,engine-image.S} "$mod/"
cp -r -- extras/apphost-probe/tiles "$mod/"
for lang in en ja ko zh-Hans zh-Hant; do
    printf 'title = "DOOM (Experimental)"\nrows = ["Off", "Run (MENU exits)"]\n' > "$mod/text/$lang.toml"
done
printf '%s\n' '.section .rodata' '.balign 4' '.global grkit_doom_wad' 'grkit_doom_wad:' \
    ".incbin \"$mod/doom1.wad\"" > "$mod/wad.S"
cat > "$mod/module.toml" <<'TOML'
id = "DOOM"
version = 1
order = 95
sources = ["camera.c", "engine-image.S", "wad.S"]
tiles = ["tiles/idle.png", "tiles/run.png"]

[[settings]]
key = "RUN"
values = 2

[page]
setting = "RUN"
off_row = true

[[layers]]
paint = "camera_paint"
setting = "RUN"
order = 1100

[events]
handle = "camera_event"
on = ["setting_changed"]
TOML
cli=(cargo run --locked -q -p grkit-cli --)
"${cli[@]}" module build --dir "$mod" --out "$scratch/DOOM.GRM"
"${cli[@]}" grmod-probe --firmware "$input" --out "$scratch/runtime"
mkdir -- "$output"
mkdir -p -- "$output/SCRIPT/GRKIT" "$output/GRKIT/MODULES"
cp -- "$scratch/runtime/sd/SCRIPT/STARTUP.TTL" "$output/SCRIPT/"
for name in CORE.BIN INSTALL.SH LOADER.TTL RESIDENT.TTL SCAN.SH; do
    cp -- "$scratch/runtime/sd/SCRIPT/GRKIT/$name" "$output/SCRIPT/GRKIT/"
done
cp -- "$scratch/DOOM.GRM" "$output/GRKIT/MODULES/"
cp -- "$scratch/engine/OPL-LICENSE" "$output/GRKIT/DOOMOPL.TXT"
printf 'Experimental SD layout: %s\n' "$output"
