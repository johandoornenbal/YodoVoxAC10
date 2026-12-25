#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="${YODO_BUILD_DIR:-$root/build-mac}"
artifacts="$build_dir/YodoVoxAC10_artefacts/Release"
[[ "$(uname -s)" == Darwin && "$(uname -m)" == arm64 ]] || { echo "Requires native Apple Silicon macOS." >&2; exit 1; }
if [[ $# -gt 1 ]]; then echo "Usage: $0 [path to .vst3 or .component]" >&2; exit 2; fi
install_bundle() (
    set -euo pipefail
    local source="$1" kind="$2" base="$3" folder="$4"
    local name="YodoVoxAC10.$kind" dest="$folder/YodoVoxAC10.$kind"
    [[ -d "$source/Contents" && -f "$source/Contents/MacOS/YodoVoxAC10" ]] || {
        echo "Not a YodoVoxAC10 $base bundle: $source" >&2; exit 1; }
    mkdir -p "$folder"
    local staging installed=false
    staging="$(mktemp -d "$folder/.YodoVoxAC10-install.XXXXXX")"
    cleanup() {
        if [[ -e "$staging/previous" ]]; then
            if [[ ! -e "$dest" && ! -L "$dest" ]]; then
                mv "$staging/previous" "$dest" || { echo "Backup: $staging/previous" >&2; return; }
            elif [[ "$installed" != true ]]; then
                echo "Backup: $staging/previous" >&2; return
            fi
        fi
        rm -rf "$staging"
    }
    trap cleanup EXIT
    ditto "$source" "$staging/$name"
    codesign --force --deep --sign - "$staging/$name"
    codesign --verify --deep --strict "$staging/$name"
    if [[ -e "$dest" || -L "$dest" ]]; then mv "$dest" "$staging/previous"; fi
    mv "$staging/$name" "$dest"
    installed=true
    printf 'Installed %s: %s\n' "$base" "$dest"
)
vst_dir="${YODO_VST3_DIR:-$HOME/Library/Audio/Plug-Ins/VST3}"
au_dir="${YODO_AU_DIR:-$HOME/Library/Audio/Plug-Ins/Components}"
if [[ $# -eq 1 ]]; then
    case "$1" in
      *.vst3) install_bundle "$1" vst3 VST3 "$vst_dir";;
      *.component) install_bundle "$1" component AU "$au_dir";;
      *) echo "Expected .vst3 or .component bundle" >&2;exit 2;;
    esac
else
    install_bundle "$artifacts/VST3/YodoVoxAC10.vst3" vst3 VST3 "$vst_dir"
    install_bundle "$artifacts/AU/YodoVoxAC10.component" component AU "$au_dir"
fi
echo "Restart or rescan your DAW."
