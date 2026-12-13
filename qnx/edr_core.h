#ifndef BRAKEBOX_EDR_CORE_H
#define BRAKEBOX_EDR_CORE_H

#include "edr_abi.h"
#include <stddef.h>

typedef struct {
    edr_sample_t        ring[EDR_PRE_SAMPLES];
    uint32_t            ring_head;
    uint32_t            ring_count;

    uint32_t            post_remaining;
    uint32_t            pending_reason;
    uint64_t            pending_trigger_ts;
    int32_t             pending_start_speed;
    int32_t             pending_peak_decel;
    edr_sample_t        pending_samples[EDR_FRAME_SAMPLES];
    uint32_t            pending_count;

    edr_freeze_record_t records[EDR_MAX_RECORDS];
    uint32_t            record_count;
    uint8_t             chain_tip[32];

    uint64_t            ticks_captured;
    uint64_t            samples_dropped;
    uint32_t            tamper_attempts_refused;

    uint32_t            jitter_us[EDR_JITTER_SAMPLES];
    uint32_t            jitter_count;
    uint32_t            jitter_head;
    uint32_t            jitter_max_us;
    edr_sample_t        latest;
} edr_vault_t;

void     edr_vault_init(edr_vault_t *v);
uint32_t edr_crc32(const void *data, size_t len);
void     edr_sha256(const void *data, size_t len, uint8_t out[32]);

/* Ingest one 100 Hz telemetry sample; returns 1 if a freeze frame sealed on this tick. */
int      edr_vault_ingest(edr_vault_t *v, const edr_sample_t *s, uint32_t jitter_us);

/* Trigger an EDR capture manually (DCMD_EDR_TRIGGER). Returns 0 on success, -1 if already capturing or vault full. */
int      edr_vault_trigger(edr_vault_t *v, uint32_t reason, uint64_t ts_ns);

/* Verify CRC32 and SHA-256 hash chain across all sealed records. Returns 1 if valid, 0 if tampered. */
int      edr_vault_verify_chain(const edr_vault_t *v);

/* Attempt to mutate a sealed record; always refuses (-1, increments tamper counter). */
int      edr_vault_refuse_tamper(edr_vault_t *v, uint32_t event_id);

/* Compute jitter percentiles and populate edr_status_t. */
void     edr_vault_get_status(const edr_vault_t *v, uint32_t scenario, uint32_t ivi_load, edr_status_t *out);

/* Copy sealed record by 0-based index; returns 0 on success, -1 if out of range. */
int      edr_vault_get_record(const edr_vault_t *v, uint32_t index, edr_freeze_record_t *out);

#endif /* BRAKEBOX_EDR_CORE_H */
