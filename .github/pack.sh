#!/usr/bin/env bash
# One archive per plugin format, so people download only what their DAW uses:
#   pack.sh <folder of built plugins> <output folder> <name prefix> <zip|tar>
# makes <prefix>-VST3, -LV2, -AU, -AAX-unsigned, -Standalone (each with INSTALL.txt), for the formats that are there.
# (macOS uses tar: zip drops the permissions and symlinks that macOS bundles need.)
set -euo pipefail
src=$1; out=$(mkdir -p "$2" && cd "$2" && pwd); prefix=$3; kind=$4
cd "$src"
shopt -s nullglob
pack() {   # name, files...
    local name=$1; shift
    [[ $# -gt 0 ]] || return 0
    local extra=(); [[ -f INSTALL.txt ]] && extra=(INSTALL.txt)
    if [[ $kind == tar ]]; then tar -czf "$out/$prefix-$name.tar.gz" "$@" "${extra[@]}"
    else zip -qr "$out/$prefix-$name.zip" "$@" "${extra[@]}"; fi
    echo "packed $prefix-$name"
}
pack VST3 *.vst3
pack LV2 *.lv2
pack AU *.component
[[ -d AAX-unsigned ]] && pack AAX-unsigned AAX-unsigned
[[ -d Standalone ]] && pack Standalone Standalone
exit 0
