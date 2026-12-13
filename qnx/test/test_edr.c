#include "../edr_core.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_sha256_known_vector(void) {
    /* FIPS 180-4 vector: SHA-256("abc") */
    uint8_t digest[32];
    const uint8_t expected[32] = {
        0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
        0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad
    };
    edr_sha256("abc", 3, digest);
    assert(memcmp(digest, expected, 32) == 0);
}

static void test_crc32_known_vector(void) {
    /* Standard IEEE 802.3 CRC32("123456789") == 0xCBF43926 */
    uint32_t crc = edr_crc32("123456789", 9);
    assert(crc == 0xCBF43926u);
}

static void test_ring_wrap_and_impact_seal(void) {
    edr_vault_t v;
    edr_vault_init(&v);

    /* Feed 620 normal cruise samples (wraps the 500-sample pre-event ring) */
    for (uint32_t i = 0; i < 620; ++i) {
        edr_sample_t s;
        memset(&s, 0, sizeof(s));
        s.ts_ns = (uint64_t)(i + 1u) * 10000000ull;
        s.speed_cmps = 2000;
        s.accel_long_mmps2 = 0;
        int sealed = edr_vault_ingest(&v, &s, 15u + (i % 40u));
        assert(sealed == 0);
    }
    assert(v.ring_count == EDR_PRE_SAMPLES);
    assert(v.record_count == 0);

    /* Inject UN R160 impact pulse (-14.5 m/s^2) */
    edr_sample_t impact;
    memset(&impact, 0, sizeof(impact));
    impact.ts_ns = 621ull * 10000000ull;
    impact.speed_cmps = 1900;
    impact.accel_long_mmps2 = -14500;
    impact.brake_bar_x10 = 1600;
    impact.aeb_state = EDR_AEB_FULL;
    impact.flags = 0x01u;
    assert(edr_vault_ingest(&v, &impact, 22u) == 0);
    assert(v.post_remaining == EDR_POST_SAMPLES);

    /* Feed 50 post-impact samples (+0.5 s) */
    int sealed_at = -1;
    for (uint32_t i = 0; i < EDR_POST_SAMPLES; ++i) {
        edr_sample_t post;
        memset(&post, 0, sizeof(post));
        post.ts_ns = (622ull + i) * 10000000ull;
        post.speed_cmps = 1900 - (int32_t)(i * 35u);
        if (post.speed_cmps < 0) post.speed_cmps = 0;
        post.accel_long_mmps2 = (i < 20) ? -12000 : 0;
        int sealed = edr_vault_ingest(&v, &post, 18u);
        if (sealed) sealed_at = (int)i;
    }
    assert(sealed_at == (int)(EDR_POST_SAMPLES - 1u));
    assert(v.record_count == 1);

    edr_freeze_record_t rec;
    assert(edr_vault_get_record(&v, 0, &rec) == 0);
    assert(rec.header.magic == EDR_MAGIC);
    assert(rec.header.event_id == 1);
    assert(rec.header.sample_count == EDR_FRAME_SAMPLES);
    assert(rec.header.peak_decel_mmps2 == -14500);
    assert(rec.header.delta_v_cmps < -1000);
    assert(rec.samples[0].ts_ns == 122ull * 10000000ull);
    assert(rec.samples[EDR_FRAME_SAMPLES - 1].ts_ns == 671ull * 10000000ull);
    assert(edr_vault_verify_chain(&v) == 1);

    /* Trigger a second event and verify SHA-256 hash chain linkage */
    assert(edr_vault_trigger(&v, EDR_TRIG_MANUAL, 700ull * 10000000ull) == 0);
    for (uint32_t i = 0; i < EDR_POST_SAMPLES; ++i) {
        edr_sample_t s;
        memset(&s, 0, sizeof(s));
        s.ts_ns = (701ull + i) * 10000000ull;
        edr_vault_ingest(&v, &s, 12u);
    }
    assert(v.record_count == 2);
    assert(edr_vault_verify_chain(&v) == 1);
    assert(memcmp(v.records[1].header.prev_hash, v.records[0].header.record_hash, 32) == 0);

    /* Tamper refusal counter + cryptographic tamper detection */
    assert(edr_vault_refuse_tamper(&v, 1) == -1);
    edr_status_t st;
    edr_vault_get_status(&v, EDR_SCENARIO_IMPACT_CRASH, 4, &st);
    assert(st.tamper_attempts_refused == 1);
    assert(st.chain_valid == 1);
    assert(st.jitter_p50_us > 0 && st.jitter_p99_us >= st.jitter_p50_us);

    /* Flip one bit in record 0 payload -> chain verification MUST fail */
    v.records[0].samples[10].speed_cmps ^= 1;
    assert(edr_vault_verify_chain(&v) == 0);
}

int main(void) {
    test_sha256_known_vector();
    test_crc32_known_vector();
    test_ring_wrap_and_impact_seal();
    printf("PASS: all BrakeBox EDR C11 unit tests passed (CRC32, SHA-256, UN R160 ring/seal, hash chain, tamper detection)\n");
    return 0;
}
