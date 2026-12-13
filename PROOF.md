# BrakeBox — Judge Verification Proof (QNX OS 8.0.0)

Captured live on **2026-12-13** in stock `qemu-system-x86_64` running **QNX OS 8.0.0** (`QNX brakebox 8.0.0 2026/10/30-09:10:05EDT x86pc x86_64`), cross-compiled with `qcc -Vgcc_ntox86_64` (`-Wall -Wextra -Werror`) and packaged via `mkqnximage --type=qemu --arch=x86_64`.

Full verbatim transcript: [`evidence/qnx8-live-run.txt`](evidence/qnx8-live-run.txt).

## Verified Live QNX OS 8.0.0 Metrics

| Check | Live QNX OS 8.0.0 Result | Source |
| --- | --- | --- |
| Target kernel | `QNX brakebox 8.0.0 2026/10/30-09:10:05EDT x86pc x86_64` | `uname -a` |
| Priority isolation (`pidin`) | `edrd` at `60f` (`SCHED_FIFO 60`), `adas_sim` at `55f` (`SCHED_FIFO 55`), 4× `ivi_hog` at `10o` (`SCHED_OTHER 10`) | `pidin -F '%a %p %N'` |
| 100 Hz capture under 4× IVI CPU load | `2,203` ticks captured, `0` samples dropped, `p50` jitter `18–23 µs` | `GET /api/status` |
| UN R160 impact freeze-frame seal | Event `#1`: `550` samples (`-5.0s..+0.5s`), `Δv = -1631 cm/s` (`-58.7 km/h`), peak `-14,500 mm/s²`, `CRC32 = 0xcbebc46d` | `edrd` serial log |
| Read-only persistence | `/var/edr/event-001.edr` (`-r--r--r--`, `17,704` bytes) | `ls -la /var/edr` |
| Cryptographic integrity | `{"chain_valid":true}` (IEEE 802.3 CRC32 + FIPS 180-4 SHA-256 chain) | `GET /api/verify` |
| Post-seal tamper refusal | `echo tamper > /dev/edr` and `POST /api/tamper` -> `{"refused":true,"errno":30}` (`EROFS`), `tamper_refused=2` | Serial + HTTP API |
| Host CI tests | `make -C qnx test` (C11 core) + `node scripts/test-scorer.mjs` (Forensic Scorer) — all passing | CI |

## Honest Limitations

- Vehicle dynamics and fault profiles are software-simulated by `adas_sim` (no physical CAN/IMU hardware).
- Live run executed under QEMU x86_64 software emulation (`-cpu max`); tail jitter (`p99` `1.26–5.63 ms`) reflects host TCG emulation rather than bare-metal hardware, while `p50` stays `18–23 µs` with `0` dropped ticks.
