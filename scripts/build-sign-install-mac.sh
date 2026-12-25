#!/usr/bin/env bash
set -euo pipefail
dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
case "${1:-}" in
  --help|-h)
    echo "Usage: $0 [extra CMake arguments] | --install-only /path/to/YodoVoxAC10.vst3-or.component"
    echo "Close the DAW first. Builds, tests, signs and installs for the current macOS user."
    ;;
  --install-only)
    [[ $# -eq 2 ]] || { echo "Provide exactly one bundle." >&2; exit 2; }
    bash "$dir/install.sh" "$2"
    ;;
  *)
    bash "$dir/build.sh" "$@"
    bash "$dir/install.sh"
    ;;
esac
