#!/usr/bin/env bash
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
build_dir="${BUILD_DIR:-$root/build}"
mode="${1:-station}"
if (( $# > 0 )); then shift; fi
case "$mode" in
    station|simulator|tests) ;;
    *) echo "Usage: $0 [station|simulator|tests] [arguments...]" >&2; exit 2 ;;
esac
if [[ ! -x "$build_dir/station" || ! -x "$build_dir/simulator" ]]; then "$root/build.sh"; fi
if [[ "$mode" == tests ]]; then
    exec ctest --test-dir "$build_dir" --output-on-failure "$@"
fi
exec "$build_dir/$mode" "$@"
