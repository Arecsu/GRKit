#!/usr/bin/env bash
# Stage a local 1.21 SD runtime and its probe. Never writes to a card.
set -euo pipefail
profile=stock
if [[ ${1:-} == --grmod ]]; then profile=grmod; shift; fi
if [[ $# != 2 ]]; then
    printf 'Usage: %s [--grmod] /path/to/fwdc248b.bin new-output-directory\n' "$0" >&2
    exit 2
fi
input=$(realpath -- "$1")
output=$(realpath -m -- "$2")
if [[ -e "$output" || -L "$output" ]]; then
    printf 'Output already exists: %s\n' "$output" >&2
    exit 2
fi
here=$(cd -- "$(dirname -- "$0")" && pwd)
cd -- "$here/../.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
cli=(cargo run --locked -q -p grkit-cli --)
if [[ $profile == grmod ]]; then
    "${cli[@]}" grmod-probe --firmware "$input" --out "$scratch/runtime"
else
    "${cli[@]}" build --target gr4-1.21 --firmware "$input" --out "$scratch/runtime"
fi
"${cli[@]}" module build --dir "$here" --out "$scratch/APPPROBE.GRM"

mkdir -- "$output"
mkdir -p -- "$output/SCRIPT/GRKIT" "$output/GRKIT/MODULES"
cp -- "$scratch/runtime/sd/SCRIPT/STARTUP.TTL" "$output/SCRIPT/"
for name in CORE.BIN INSTALL.SH LOADER.TTL RESIDENT.TTL SCAN.SH; do
    cp -- "$scratch/runtime/sd/SCRIPT/GRKIT/$name" "$output/SCRIPT/GRKIT/"
done
cp -- "$scratch/APPPROBE.GRM" "$output/GRKIT/MODULES/"
printf 'SD test layout: %s\n' "$output"
