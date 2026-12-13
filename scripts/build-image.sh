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
mkdir -p "$OUT/local/snippets"
{
  for b in edrd adas_sim ivi_hog cockpit_gw; do
    echo "[perms=0755] brakebox/$b=$ROOT/qnx/$b"
  done
} > "$OUT/local/snippets/system_files.custom"

cd "$OUT"
mkqnximage --type=qemu --arch=x86_64 --ssh-ident=none --hostname=brakebox --build --noprompt --force
echo "Built QNX OS 8.0 x86_64 QEMU image in $OUT"
