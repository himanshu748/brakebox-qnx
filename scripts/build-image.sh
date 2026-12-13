#!/usr/bin/env bash
set -euo pipefail

if [ -z "${QNX_HOST:-}" ]; then
  if [ -f "$HOME/qnx800/qnxsdp-env.sh" ]; then
    # shellcheck disable=SC1091
    source "$HOME/qnx800/qnxsdp-env.sh"
  else
    echo "ERROR: QNX SDP 8.0 environment not found. Source ~/qnx800/qnxsdp-env.sh first." >&2
    exit 1
  fi
fi

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
make -C "$ROOT/qnx" qnx

OUT="$ROOT/build-qnx"
mkdir -p "$OUT/local/files"
cp "$ROOT/qnx/edrd" "$ROOT/qnx/adas_sim" "$ROOT/qnx/ivi_hog" "$ROOT/qnx/cockpit_gw" "$OUT/local/files/"

cd "$OUT"
mkqnximage --type=qemu --arch=x86_64 --build --noprompt
echo "Built QNX OS 8.0 x86_64 QEMU image in $OUT"
