#ifndef BRAKEBOX_EDR_ABI_H
#define BRAKEBOX_EDR_ABI_H

#include <stdint.h>

#ifdef __QNX__
#include <devctl.h>
#else
#ifndef __DIOF
#define __DIOF(c, n, t) ((uint32_t)(0x40000000u | ((uint32_t)(c) << 8) | (uint32_t)(n)))
#define __DIOT(c, n, t) ((uint32_t)(0x80000000u | ((uint32_t)(c) << 8) | (uint32_t)(n)))
#define __DIOTF(c, n, t) ((uint32_t)(0xC0000000u | ((uint32_t)(c) << 8) | (uint32_t)(n)))
#define __DION(c, n)    ((uint32_t)(0x00000000u | ((uint32_t)(c) << 8) | (uint32_t)(n)))
#endif
#endif

#define EDR_DEV_PATH        "/dev/edr"
#define EDR_SHM_NAME        "/brakebox_bus"
#define EDR_MAGIC           0x45445231u /* "EDR1" */
#define EDR_SAMPLE_HZ       100u
#define EDR_PRE_SAMPLES     500u        /* -5.0 s @ 100 Hz (UN R160) */
#define EDR_POST_SAMPLES    50u         /* +0.5 s @ 100 Hz */
#define EDR_FRAME_SAMPLES   (EDR_PRE_SAMPLES + EDR_POST_SAMPLES)
#define EDR_MAX_RECORDS     8u
#define EDR_JITTER_SAMPLES  1024u

/* UN R160 impact trigger thresholds */
#define EDR_IMPACT_ACCEL_MMPS2  8000    /* >= 8.0 m/s^2 (~0.82 g) */
#define EDR_IMPACT_DV_CMPS      222     /* >= 8.0 km/h delta-v */

typedef enum {
    EDR_AEB_OFF = 0,
    EDR_AEB_WARNING = 1,
    EDR_AEB_PARTIAL = 2,
    EDR_AEB_FULL = 3
} edr_aeb_state_t;

typedef enum {
    EDR_SCENARIO_CRUISE = 0,
    EDR_SCENARIO_AEB_CUTIN = 1,
    EDR_SCENARIO_IMPACT_CRASH = 2,
    EDR_SCENARIO_SENSOR_FAULT = 3
} edr_scenario_t;

typedef enum {
    EDR_TRIG_NONE = 0,
    EDR_TRIG_DECEL = 1,
    EDR_TRIG_DELTA_V = 2,
    EDR_TRIG_MANUAL = 3
} edr_trigger_reason_t;

typedef struct {
    uint64_t ts_ns;
    int32_t  speed_cmps;        /* 2000 = 20.00 m/s = 72.0 km/h */
    int32_t  accel_long_mmps2;  /* negative = deceleration */
    int32_t  accel_lat_mmps2;
    uint16_t brake_bar_x10;     /* 1200 = 120.0 bar */
    int16_t  steer_deg_x10;     /* tenths of a degree */
    uint8_t  throttle_pct;      /* 0..100 */
    uint8_t  aeb_state;         /* edr_aeb_state_t */
    uint16_t flags;             /* bit 0: impact pulse, bit 1: sensor fault */
} edr_sample_t;

typedef struct {
    uint32_t magic;
    uint32_t event_id;
    uint32_t trigger_reason;
    uint32_t sample_count;
    uint64_t trigger_ts_ns;
    int32_t  delta_v_cmps;
    int32_t  peak_decel_mmps2;
    uint32_t crc32;
    uint32_t sealed;
    uint8_t  prev_hash[32];
    uint8_t  record_hash[32];
} edr_freeze_header_t;

typedef struct {
    edr_freeze_header_t header;
    edr_sample_t        samples[EDR_FRAME_SAMPLES];
} edr_freeze_record_t;

typedef struct {
    volatile uint32_t seq;           /* even = stable, odd = writer active */
    uint32_t          scenario;      /* edr_scenario_t */
    uint64_t          producer_ticks;
    uint32_t          producer_pid;
    uint32_t          ivi_load_active;
    edr_sample_t      latest;
} edr_shm_bus_t;

typedef struct {
    uint64_t ticks_captured;
    uint64_t samples_dropped;
    uint32_t sealed_records;
    uint32_t capture_active;
    uint32_t tamper_attempts_refused;
    uint32_t chain_valid;
    uint32_t jitter_p50_us;
    uint32_t jitter_p99_us;
    uint32_t jitter_max_us;
    uint32_t current_scenario;
    uint32_t ivi_load_active;
    edr_sample_t latest;
} edr_status_t;

#define _DCMD_EDR           0x45 /* 'E' */
#define DCMD_EDR_GET_STATUS     __DIOF(_DCMD_EDR, 1, edr_status_t)
#define DCMD_EDR_TRIGGER        __DION(_DCMD_EDR, 2)
#define DCMD_EDR_GET_RECORD     __DIOTF(_DCMD_EDR, 3, edr_freeze_record_t)
#define DCMD_EDR_VERIFY_CHAIN   __DIOF(_DCMD_EDR, 4, uint32_t)
#define DCMD_EDR_SET_SCENARIO   __DIOT(_DCMD_EDR, 5, uint32_t)
#define DCMD_EDR_ATTEMPT_TAMPER __DIOT(_DCMD_EDR, 6, uint32_t)

#endif /* BRAKEBOX_EDR_ABI_H */
