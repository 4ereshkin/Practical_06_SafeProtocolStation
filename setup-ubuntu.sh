#!/usr/bin/env bash
set -euo pipefail
if ! command -v apt-get >/dev/null; then
    echo "This installer requires Ubuntu/Debian (apt-get)." >&2
    exit 1
fi
privilege=()
if (( EUID != 0 )); then privilege=(sudo); fi
"${privilege[@]}" apt-get update
packages=(build-essential cmake git qt6-base-dev libgl1-mesa-dev fonts-dejavu-core)

"${privilege[@]}" apt-get install -y "${packages[@]}"
echo "Dependencies installed. Next: ./build.sh"
