#!/usr/bin/env bash
set -euo pipefail
[[ "$(uname -s)" == Darwin ]] || { echo "Requires macOS." >&2; exit 1; }
vst="${YODO_VST3_DIR:-$HOME/Library/Audio/Plug-Ins/VST3}/YodoVoxAC10.vst3"
au="${YODO_AU_DIR:-$HOME/Library/Audio/Plug-Ins/Components}/YodoVoxAC10.component"
echo "Quit your DAW before uninstalling."
for path in "$vst" "$au"; do
    if [[ -e "$path" || -L "$path" ]]; then
        rm -rf -- "$path"; echo "Removed $path"
    else
        echo "Not installed: $path"
    fi
done
