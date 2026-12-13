#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/build-qnx"
if [ ! -d "$OUT/output" ]; then
  echo "ERROR: $OUT/output missing. Run ./scripts/build-image.sh first." >&2
  exit 1
fi

cd "$OUT"
exec qemu-system-x86_64 \
  -cpu max \
  -m 1024 -smp 2 \
  -kernel output/ifs.bin \
  -drive file=output/disk-qemu.vmdk,if=ide,format=vmdk \
  -netdev user,id=net0,hostfwd=tcp::8090-:8090,hostfwd=tcp::2222-:22 \
  -device virtio-net-pci,netdev=net0 \
  -object rng-random,filename=/dev/urandom,id=rng0 \
  -device virtio-rng-pci,rng=rng0 \
  -nographic
