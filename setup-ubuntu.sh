#!/usr/bin/env bash
set -euo pipefail
export DEBIAN_FRONTEND=noninteractive NEEDRESTART_MODE=a
apt_options=(-o Acquire::Retries=1 -o Acquire::http::Timeout=30 -o Acquire::https::Timeout=30 -o DPkg::Lock::Timeout=120)
if ! command -v apt-get >/dev/null; then
    echo "This installer requires Ubuntu/Debian (apt-get)." >&2
    exit 1
fi
privilege=()
if (( EUID != 0 )); then privilege=(sudo env DEBIAN_FRONTEND=noninteractive NEEDRESTART_MODE=a); fi
"${privilege[@]}" apt-get "${apt_options[@]}" update
packages=(build-essential cmake git qt6-base-dev libgl1-mesa-dev fonts-dejavu-core)

"${privilege[@]}" apt-get "${apt_options[@]}" install -y "${packages[@]}"
echo "Dependencies installed. Next: ./build.sh"
