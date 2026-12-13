#include "edr_core.h"
#include <stdlib.h>
#include <string.h>

/* --- IEEE 802.3 CRC32 --- */
uint32_t edr_crc32(const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= p[i];
        for (int b = 0; b < 8; ++b) {
            uint32_t mask = -(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

/* --- Standalone FIPS 180-4 SHA-256 --- */
static const uint32_t SHA256_K[64] = {
    0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
    0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
    0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
    0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
    0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
    0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
    0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
    0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
};

static inline uint32_t rotr32(uint32_t x, unsigned n) {
    return (x >> n) | (x << (32u - n));
}

typedef struct {
    uint32_t h[8];
    uint8_t  buf[64];
    size_t   buf_len;
    uint64_t total_len;
} sha256_ctx_t;

static void sha256_compress(sha256_ctx_t *c, const uint8_t block[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
        w[i] = ((uint32_t)block[i*4] << 24) | ((uint32_t)block[i*4+1] << 16) |
               ((uint32_t)block[i*4+2] << 8) | (uint32_t)block[i*4+3];
    }
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = rotr32(w[i-15], 7) ^ rotr32(w[i-15], 18) ^ (w[i-15] >> 3);
        uint32_t s1 = rotr32(w[i-2], 17) ^ rotr32(w[i-2], 19) ^ (w[i-2] >> 10);
        w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    uint32_t a=c->h[0], b=c->h[1], cc=c->h[2], d=c->h[3],
             e=c->h[4], f=c->h[5], g=c->h[6], hh=c->h[7];
    for (int i = 0; i < 64; ++i) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = hh + S1 + ch + SHA256_K[i] + w[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & cc) ^ (b & cc);
        uint32_t t2 = S0 + maj;
        hh = g; g = f; f = e; e = d + t1;
        d = cc; cc = b; b = a; a = t1 + t2;
    }
    c->h[0]+=a; c->h[1]+=b; c->h[2]+=cc; c->h[3]+=d;
    c->h[4]+=e; c->h[5]+=f; c->h[6]+=g; c->h[7]+=hh;
}

static void sha256_init(sha256_ctx_t *c) {
    c->h[0]=0x6a09e667u; c->h[1]=0xbb67ae85u; c->h[2]=0x3c6ef372u; c->h[3]=0xa54ff53au;
    c->h[4]=0x510e527fu; c->h[5]=0x9b05688cu; c->h[6]=0x1f83d9abu; c->h[7]=0x5be0cd19u;
    c->buf_len = 0;
    c->total_len = 0;
}

static void sha256_update(sha256_ctx_t *c, const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    c->total_len += len;
    while (len > 0) {
        size_t take = 64u - c->buf_len;
        if (take > len) take = len;
        memcpy(c->buf + c->buf_len, p, take);
        c->buf_len += take;
        p += take;
        len -= take;
        if (c->buf_len == 64u) {
            sha256_compress(c, c->buf);
            c->buf_len = 0;
        }
    }
}

static void sha256_final(sha256_ctx_t *c, uint8_t out[32]) {
    uint64_t bits = c->total_len * 8u;
    uint8_t pad = 0x80u;
    sha256_update(c, &pad, 1);
    uint8_t zero = 0;
    while (c->buf_len != 56u) sha256_update(c, &zero, 1);
    uint8_t len_be[8];
    for (int i = 7; i >= 0; --i) { len_be[i] = (uint8_t)(bits & 0xFFu); bits >>= 8; }
    sha256_update(c, len_be, 8);
    for (int i = 0; i < 8; ++i) {
        out[i*4]   = (uint8_t)(c->h[i] >> 24);
        out[i*4+1] = (uint8_t)(c->h[i] >> 16);
        out[i*4+2] = (uint8_t)(c->h[i] >> 8);
        out[i*4+3] = (uint8_t)(c->h[i]);
    }
}

void edr_sha256(const void *data, size_t len, uint8_t out[32]) {
    sha256_ctx_t c;
    sha256_init(&c);
    sha256_update(&c, data, len);
    sha256_final(&c, out);
}

static void compute_record_hash(const edr_freeze_record_t *rec, uint8_t out[32]) {
    sha256_ctx_t c;
    sha256_init(&c);
    sha256_update(&c, rec->header.prev_hash, 32);
    sha256_update(&c, &rec->header.magic, sizeof(rec->header.magic));
    sha256_update(&c, &rec->header.event_id, sizeof(rec->header.event_id));
    sha256_update(&c, &rec->header.trigger_reason, sizeof(rec->header.trigger_reason));
    sha256_update(&c, &rec->header.sample_count, sizeof(rec->header.sample_count));
    sha256_update(&c, &rec->header.trigger_ts_ns, sizeof(rec->header.trigger_ts_ns));
    sha256_update(&c, &rec->header.delta_v_cmps, sizeof(rec->header.delta_v_cmps));
    sha256_update(&c, &rec->header.peak_decel_mmps2, sizeof(rec->header.peak_decel_mmps2));
    sha256_update(&c, &rec->header.crc32, sizeof(rec->header.crc32));
    sha256_update(&c, rec->samples, (size_t)rec->header.sample_count * sizeof(edr_sample_t));
    sha256_final(&c, out);
}

void edr_vault_init(edr_vault_t *v) {
    memset(v, 0, sizeof(*v));
}

int edr_vault_trigger(edr_vault_t *v, uint32_t reason, uint64_t ts_ns) {
    if (v->post_remaining > 0 || v->record_count >= EDR_MAX_RECORDS) {
        return -1;
    }
    /* Copy pre-event ring in chronological order */
    uint32_t n = v->ring_count;
    uint32_t start = (v->ring_head + EDR_PRE_SAMPLES - n) % EDR_PRE_SAMPLES;
    for (uint32_t i = 0; i < n; ++i) {
        v->pending_samples[i] = v->ring[(start + i) % EDR_PRE_SAMPLES];
    }
    v->pending_count = n;
    v->post_remaining = EDR_POST_SAMPLES;
    v->pending_reason = reason;
    v->pending_trigger_ts = ts_ns;
    v->pending_start_speed = (n > 0) ? v->pending_samples[n - 1].speed_cmps : v->latest.speed_cmps;
    v->pending_peak_decel = (n > 0) ? v->pending_samples[n - 1].accel_long_mmps2 : 0;
    return 0;
}

static void seal_pending_record(edr_vault_t *v) {
    if (v->record_count >= EDR_MAX_RECORDS) return;
    edr_freeze_record_t *rec = &v->records[v->record_count];
    memset(rec, 0, sizeof(*rec));
    rec->header.magic = EDR_MAGIC;
    rec->header.event_id = v->record_count + 1u;
    rec->header.trigger_reason = v->pending_reason;
    rec->header.sample_count = v->pending_count;
    rec->header.trigger_ts_ns = v->pending_trigger_ts;

    int32_t end_speed = (v->pending_count > 0) ? v->pending_samples[v->pending_count - 1].speed_cmps : 0;
    rec->header.delta_v_cmps = end_speed - v->pending_start_speed;
    rec->header.peak_decel_mmps2 = v->pending_peak_decel;
    memcpy(rec->samples, v->pending_samples, (size_t)v->pending_count * sizeof(edr_sample_t));
    rec->header.crc32 = edr_crc32(rec->samples, (size_t)v->pending_count * sizeof(edr_sample_t));
    memcpy(rec->header.prev_hash, v->chain_tip, 32);
    compute_record_hash(rec, rec->header.record_hash);
    rec->header.sealed = 1u;

    memcpy(v->chain_tip, rec->header.record_hash, 32);
    v->record_count++;
}

int edr_vault_ingest(edr_vault_t *v, const edr_sample_t *s, uint32_t jitter_us) {
    v->latest = *s;
    v->ticks_captured++;

    /* Track jitter histogram */
    v->jitter_us[v->jitter_head] = jitter_us;
    v->jitter_head = (v->jitter_head + 1u) % EDR_JITTER_SAMPLES;
    if (v->jitter_count < EDR_JITTER_SAMPLES) v->jitter_count++;
    if (jitter_us > v->jitter_max_us) v->jitter_max_us = jitter_us;

    /* Push into circular pre-event ring */
    v->ring[v->ring_head] = *s;
    v->ring_head = (v->ring_head + 1u) % EDR_PRE_SAMPLES;
    if (v->ring_count < EDR_PRE_SAMPLES) v->ring_count++;

    /* Auto-trigger on UN R160 severe deceleration if not already capturing */
    if (v->post_remaining == 0 && v->record_count < EDR_MAX_RECORDS) {
        if (s->accel_long_mmps2 <= -EDR_IMPACT_ACCEL_MMPS2 || (s->flags & 0x01u)) {
            edr_vault_trigger(v, EDR_TRIG_DECEL, s->ts_ns);
            return 0;
        }
    }

    /* Append post-event samples and seal when +0.5s completes */
    if (v->post_remaining > 0) {
        if (v->pending_count < EDR_FRAME_SAMPLES) {
            v->pending_samples[v->pending_count++] = *s;
        }
        if (s->accel_long_mmps2 < v->pending_peak_decel) {
            v->pending_peak_decel = s->accel_long_mmps2;
        }
        v->post_remaining--;
        if (v->post_remaining == 0) {
            seal_pending_record(v);
            return 1;
        }
    }
    return 0;
}

int edr_vault_verify_chain(const edr_vault_t *v) {
    uint8_t expected_prev[32];
    memset(expected_prev, 0, 32);
    for (uint32_t i = 0; i < v->record_count; ++i) {
        const edr_freeze_record_t *rec = &v->records[i];
        if (rec->header.magic != EDR_MAGIC || rec->header.sealed != 1u) return 0;
        if (rec->header.sample_count > EDR_FRAME_SAMPLES) return 0;
        if (memcmp(rec->header.prev_hash, expected_prev, 32) != 0) return 0;
        uint32_t crc = edr_crc32(rec->samples, (size_t)rec->header.sample_count * sizeof(edr_sample_t));
        if (crc != rec->header.crc32) return 0;
        uint8_t hash[32];
        compute_record_hash(rec, hash);
        if (memcmp(hash, rec->header.record_hash, 32) != 0) return 0;
        memcpy(expected_prev, hash, 32);
    }
    return 1;
}

int edr_vault_refuse_tamper(edr_vault_t *v, uint32_t event_id) {
    (void)event_id;
    v->tamper_attempts_refused++;
    return -1;
}

static int cmp_u32(const void *a, const void *b) {
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return (x > y) - (x < y);
}

void edr_vault_get_status(const edr_vault_t *v, uint32_t scenario, uint32_t ivi_load, edr_status_t *out) {
    memset(out, 0, sizeof(*out));
    out->ticks_captured = v->ticks_captured;
    out->samples_dropped = v->samples_dropped;
    out->sealed_records = v->record_count;
    out->capture_active = (v->post_remaining > 0) ? 1u : 0u;
    out->tamper_attempts_refused = v->tamper_attempts_refused;
    out->chain_valid = (uint32_t)edr_vault_verify_chain(v);
    out->jitter_max_us = v->jitter_max_us;
    out->current_scenario = scenario;
    out->ivi_load_active = ivi_load;
    out->latest = v->latest;

    if (v->jitter_count > 0) {
        uint32_t tmp[EDR_JITTER_SAMPLES];
        memcpy(tmp, v->jitter_us, (size_t)v->jitter_count * sizeof(uint32_t));
        qsort(tmp, v->jitter_count, sizeof(uint32_t), cmp_u32);
        out->jitter_p50_us = tmp[(v->jitter_count - 1u) * 50u / 100u];
        out->jitter_p99_us = tmp[(v->jitter_count - 1u) * 99u / 100u];
    }
}

int edr_vault_get_record(const edr_vault_t *v, uint32_t index, edr_freeze_record_t *out) {
    if (index >= v->record_count) return -1;
    *out = v->records[index];
    return 0;
}
