# BrakeBox — Devpost Submission Copy (Automotive & Mobility)

**Tagline:** Real-time QNX OS 8.0 UN R160 Automotive Event Data Recorder (`/dev/edr`) and mixed-criticality ADAS telemetry vault with SHA-256 hash-chained freeze frames.

## Quick Links

- **GitHub Repository (MIT):** https://github.com/himanshu748/brakebox-qnx
- **Live Showcase & Digital Cockpit:** https://himanshu748.github.io/brakebox-qnx/
- **Public Walkthrough Video (1:30):** https://youtu.be/YM_bAVTZfZY
- **Verbatim QNX OS 8.0.0 Live Capture:** `evidence/qnx8-live-run.txt` · `PROOF.md`

## What It Does

Modern Software-Defined Vehicles (SDVs) consolidate safety-critical ADAS telemetry and best-effort infotainment onto shared SoCs, while **UN Regulation No. 160 (UN R160)** mandates tamper-evident pre/post-crash Event Data Recorder (EDR) freeze frames (`-5.0s..+0.5s`).

**BrakeBox** implements a native **QNX OS 8.0** mixed-criticality EDR stack:
- **`/dev/edr` Resource Manager (`qnx/edrd.c`, `qnx/edr_core.c`):** Uses `resmgr_attach()`, `iofunc_*`, `devctl()`, and a `SCHED_FIFO` priority-60 `SIGEV_PULSE` 100 Hz timer to capture a circular 500-sample pre-event ring (`-5.0s`) + 50-sample post-event tail (`+0.5s`) from `/dev/shmem/brakebox_bus`.
- **Tamper-Evident UN R160 Vault:** Seals each 550-sample freeze frame with IEEE 802.3 CRC32 + FIPS 180-4 SHA-256 hash chaining to read-only `/var/edr/event-NNN.edr` (`0444`), refusing direct `write()` and tamper `devctl()` calls with `EROFS` (`errno 30`).
- **Priority Isolation Proof (`qnx/adas_sim.c`, `qnx/ivi_hog.c`):** `adas_sim` (`SCHED_FIFO 55`) publishes 100 Hz vehicle dynamics via a lock-free seqlock in shared memory while 4× `ivi_hog` (`SCHED_OTHER 10`) infotainment CPU burners saturate the guest.
- **On-Device Forensic Scorer & SDV Digital Cockpit (`web/scorer.js`, `web/index.html`, `qnx/cockpit_gw.c`):** Zero-dependency unsupervised Welford cruise-envelope scorer plus brake-pressure vs. deceleration plausibility and AEB near-miss detection, backed by a QNX HTTP/JSON `devctl()` gateway.

## Feature → Code → Evidence → Video Timestamp

| Feature | Code | Verified QNX OS 8.0.0 Evidence (`2026-12-13`) | Video |
| --- | --- | --- | --- |
| `/dev/edr` resource manager + `SCHED_FIFO 60` `SIGEV_PULSE` | `qnx/edrd.c` | `QNX brakebox 8.0.0 x86pc x86_64`, `pidin` `60f edrd` / `55f adas_sim` / `10o ivi_hog ×4` | `0:00–0:12` |
| 100 Hz zero-drop capture under 4× IVI CPU load | `qnx/adas_sim.c`, `qnx/ivi_hog.c` | `2,203` ticks, `0` dropped, `p50` jitter `18–23 µs` (`GET /api/status`) | `0:12–0:24` |
| Automatic UN R160 impact seal + SHA-256 chain + `EROFS` | `qnx/edr_core.c` | Event `#1`: `550` samples, `Δv -1631 cm/s`, `CRC32 0xcbebc46d`, `chain_valid=true`, `errno 30` (`EROFS`) | `0:24–0:36` |
| On-device BrakeBox Forensic Scorer | `web/scorer.js` | Cruise baseline, AEB near-miss, brake-pressure vs. decel plausibility fault (`scripts/test-scorer.mjs`) | `0:36–0:46` |
| Live QNX OS 8.0.0 guest in QEMU | `scripts/run.sh`, `qnx/edrd.c` | Boot, `uname`, process startup, `pidin`, live event seal, `/var/edr/event-001.edr` | `0:46–1:12` |
| Verbatim QNX OS 8.0.0 serial & HTTP capture + Architecture | `evidence/qnx8-live-run.txt`, `PROOF.md` | Full guest boot, `pidin`, `/var/edr/event-001.edr` (`17,704 B`), host API checks | `1:12–1:30` |

## Honest Limitations

- Vehicle dynamics and fault profiles are software-simulated by `adas_sim` (no physical CAN/IMU hardware).
- Live verification ran in stock `qemu-system-x86_64 -cpu max` software emulation; tail jitter (`p99` `1.26–5.63 ms`) reflects host TCG emulation rather than bare-metal silicon, while `p50` remains `18–23 µs` with `0` dropped ticks.
