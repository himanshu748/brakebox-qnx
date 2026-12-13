#!/usr/bin/env bash
set -euo pipefail

# Live verification against a running QNX OS 8.0 QEMU guest exposing cockpit_gw on :8090
BASE="${BRAKEBOX_URL:-http://127.0.0.1:8090}"

echo "=== 1. Baseline status (cruise) ==="
curl -fsS "$BASE/api/status" | tee /tmp/bb-status-1.json; echo

echo "=== 2. Trigger UN R160 impact crash scenario ==="
curl -fsS -X POST "$BASE/api/scenario/2"; echo
sleep 2

echo "=== 3. Verify sealed record & SHA-256 hash chain ==="
curl -fsS "$BASE/api/status" | tee /tmp/bb-status-2.json; echo
curl -fsS "$BASE/api/verify"; echo

echo "=== 4. Attempt tamper (must be refused with EROFS) ==="
curl -fsS -X POST "$BASE/api/tamper"; echo

echo "=== 5. Final status ==="
curl -fsS "$BASE/api/status"; echo
