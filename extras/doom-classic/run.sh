#!/usr/bin/env bash
# Run the desktop build with an isolated config (no access to ~/.doomrc).
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
work=$(cd -- "$here/../.." && pwd)/target/doom-classic
if [[ ! -x "$work/doom" ]]; then
    printf 'Run %s/build.sh first.\n' "$here" >&2
    exit 1
fi
export DOOMWADDIR=${DOOMWADDIR:-"$work/puredoom"}
config=$(mktemp -d)
trap 'rm -rf -- "$config"' EXIT
"$work/doom" -config "$config/doom.cfg" "$@"
