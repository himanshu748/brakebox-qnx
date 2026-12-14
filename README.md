# BrakeBox — QNX OS 8.0 Automotive Event Data Recorder (UN R160 EDR)

**BrakeBox** is a real-time Automotive Event Data Recorder (UN R160 EDR) and mixed-criticality ADAS telemetry vault built natively for **QNX OS 8.0** for the **Automotive & Mobility** track of the QNX Global Hackathon.

## Verified Live on QNX OS 8.0.0 (2026-12-13)

- **Target:** `QNX brakebox 8.0.0 2026/10/30-09:10:05EDT x86pc x86_64` in stock `qemu-system-x86_64` (`mkqnximage --type=qemu --arch=x86_64`)
- **Mixed-criticality priority isolation:** `edrd` (`60f`, `SCHED_FIFO 60`) + `adas_sim` (`55f`, `SCHED_FIFO 55`) captured **`2,203` ticks with `0` dropped samples** (`p50` jitter `18–23 µs`) while 4× `ivi_hog` (`10o`, `SCHED_OTHER 10`) infotainment CPU burners saturated the guest.
- **UN R160 freeze-frame sealing:** Automatic severe-deceleration trigger sealed **Event `#1`** (`550` samples covering `-5.0s..+0.5s`, `Δv = -1631 cm/s`, peak `-14,500 mm/s²`, `CRC32 = 0xcbebc46d`) to read-only `/var/edr/event-001.edr` (`17,704` bytes).
- **Tamper-evident vault:** `GET /api/verify` returned `{"chain_valid":true}` (CRC32 + SHA-256 hash chain); both `echo tamper > /dev/edr` and `POST /api/tamper` were refused with `EROFS` (`errno: 30`, `tamper_refused: 2`).
- **Public Walkthrough Video (1:30):** https://youtu.be/YM_bAVTZfZY
- **Live Showcase:** https://himanshu748.github.io/brakebox-qnx/
- Full verbatim serial + HTTP API capture: [`evidence/qnx8-live-run.txt`](evidence/qnx8-live-run.txt) and [`PROOF.md`](PROOF.md).

## Architecture (Native QNX OS 8.0)

| Component | Source | QNX OS 8.0 Primitives | Role |
| --- | --- | --- | --- |
| **`edrd`** | `qnx/edrd.c`, `qnx/edr_core.c` | `resmgr_attach()`, `iofunc_*`, `devctl()`, `SIGEV_PULSE`, `MsgReceivePulse()`, `SCHED_FIFO 60`, `shm_open()`/`mmap()` | Exposes `/dev/edr`, samples 100 Hz ADAS telemetry, seals `-5.0s..+0.5s` UN R160 freeze frames with CRC32 + SHA-256 hash chaining, refuses direct writes / tamper attempts with `EROFS`. |
| **`adas_sim`** | `qnx/adas_sim.c` | `shm_open()`/`mmap()`, `SCHED_FIFO 55` | Lock-free seqlock 100 Hz vehicle dynamics producer (cruise, AEB cut-in, UN R160 impact pulse, brake-pressure vs. deceleration plausibility fault). |
| **`ivi_hog`** | `qnx/ivi_hog.c` | `SCHED_OTHER 10`, `pthread` | Best-effort infotainment CPU stress generator proving QNX 8.0 priority isolation under CPU saturation. |
| **`cockpit_gw`** | `qnx/cockpit_gw.c` | `devctl()` to `/dev/edr`, TCP socket | Lightweight HTTP/JSON gateway exposing `/api/status`, `/api/verify`, `/api/trigger`, `/api/tamper`, `/api/scenario/<0..3>`. |
| **Forensic Scorer & Cockpit** | `web/scorer.js`, `web/index.html` | Zero-dependency ES module + static HTML | On-device Welford cruise baseline + brake-decel plausibility & AEB near-miss scorer + SDV Digital Cockpit. |

## Build & Test (Host)

```sh
make -C qnx test
node scripts/test-scorer.mjs
```

## Build & Run on QNX OS 8.0 (x86_64 QEMU)

```sh
source ~/qnx800/qnxsdp-env.sh
./scripts/build-image.sh
./scripts/run.sh
```

Inside the QNX OS 8.0 guest:

```sh
/system/brakebox/edrd /var/edr &
/system/brakebox/adas_sim &
/system/brakebox/ivi_hog 4 &
/system/brakebox/cockpit_gw 8090 &
cat /dev/edr
```

Then from the host:

```sh
./scripts/verify-qnx.sh
```

## Honest Limitations

- Vehicle dynamics and sensor faults are generated in software by `adas_sim` (no physical CAN/IMU hardware).
- Live verification ran in stock QEMU x86_64 software emulation (`-cpu max`), so tail jitter (`p99` `1.26–5.63 ms`) reflects host TCG emulation rather than bare-metal silicon.

## License

MIT — see [`LICENSE`](LICENSE).
