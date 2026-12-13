/*
 * adas_sim - QNX OS 8.0 100 Hz Vehicle Dynamics & ADAS Telemetry Producer
 *
 * Publishes speed, longitudinal/lateral acceleration, hydraulic brake pressure,
 * steering angle, throttle, and AEB state into /dev/shmem/brakebox_bus at
 * SCHED_FIFO priority 55.
 */
#include "edr_abi.h"

#include <fcntl.h>
#include <math.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

static volatile int g_running = 1;

static uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static void on_sig(int sig) {
    (void)sig;
    g_running = 0;
}

int main(void) {
    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);

    struct sched_param sp;
    memset(&sp, 0, sizeof(sp));
    sp.sched_priority = 55;
    sched_setscheduler(0, SCHED_FIFO, &sp);

    int fd = shm_open(EDR_SHM_NAME, O_RDWR | O_CREAT, 0666);
    if (fd < 0) {
        perror("adas_sim: shm_open");
        return 1;
    }
    ftruncate(fd, sizeof(edr_shm_bus_t));
    edr_shm_bus_t *bus = mmap(NULL, sizeof(edr_shm_bus_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (bus == MAP_FAILED) {
        perror("adas_sim: mmap");
        return 1;
    }

    bus->producer_pid = (uint32_t)getpid();
    double speed_mps = 20.0; /* 72 km/h */
    uint32_t last_scenario = EDR_SCENARIO_CRUISE;
    uint32_t scenario_tick = 0;

    fprintf(stdout, "adas_sim: publishing 100 Hz telemetry to %s (SCHED_FIFO 55)\n", EDR_SHM_NAME);
    fflush(stdout);

    struct timespec period = {0, 10000000}; /* 10 ms */
    while (g_running) {
        uint32_t sc = bus->scenario;
        if (sc != last_scenario) {
            last_scenario = sc;
            scenario_tick = 0;
            if (sc == EDR_SCENARIO_CRUISE || sc == EDR_SCENARIO_AEB_CUTIN || sc == EDR_SCENARIO_IMPACT_CRASH) {
                speed_mps = 20.0;
            }
        }
        scenario_tick++;

        edr_sample_t s;
        memset(&s, 0, sizeof(s));
        s.ts_ns = now_ns();

        double accel_mps2 = 0.0;
        double lat_mps2 = 0.15 * sin((double)scenario_tick * 0.04);
        double brake_bar = 0.0;
        double steer_deg = 1.2 * sin((double)scenario_tick * 0.04);
        uint8_t throttle = 24;
        uint8_t aeb = EDR_AEB_OFF;
        uint16_t flags = 0;

        if (sc == EDR_SCENARIO_CRUISE) {
            accel_mps2 = (20.0 - speed_mps) * 0.5;
            brake_bar = 0.0;
            throttle = 24;
        } else if (sc == EDR_SCENARIO_AEB_CUTIN) {
            if (scenario_tick < 40) {
                aeb = EDR_AEB_WARNING;
                accel_mps2 = -0.5;
                throttle = 0;
            } else if (scenario_tick < 260 && speed_mps > 1.0) {
                aeb = EDR_AEB_FULL;
                accel_mps2 = -6.5;
                brake_bar = 115.0;
                throttle = 0;
            } else {
                aeb = EDR_AEB_OFF;
                accel_mps2 = 0.0;
                brake_bar = 25.0;
                throttle = 0;
            }
        } else if (sc == EDR_SCENARIO_IMPACT_CRASH) {
            if (scenario_tick < 60) {
                aeb = EDR_AEB_FULL;
                accel_mps2 = -6.0;
                brake_bar = 130.0;
                throttle = 0;
            } else if (scenario_tick < 95) {
                aeb = EDR_AEB_FULL;
                accel_mps2 = -14.5; /* severe UN R160 impact pulse */
                brake_bar = 160.0;
                steer_deg = -18.5;
                lat_mps2 = -4.2;
                throttle = 0;
                flags = 0x01u;
            } else {
                aeb = EDR_AEB_OFF;
                accel_mps2 = 0.0;
                speed_mps = 0.0;
                brake_bar = 40.0;
                throttle = 0;
            }
        } else if (sc == EDR_SCENARIO_SENSOR_FAULT) {
            /* Hydraulic pressure claims 125 bar, but longitudinal decel stays ~0 */
            accel_mps2 = -0.2;
            brake_bar = 125.0;
            throttle = 0;
            aeb = EDR_AEB_PARTIAL;
            flags = 0x02u;
        }

        speed_mps += accel_mps2 * 0.01;
        if (speed_mps < 0.0) speed_mps = 0.0;

        s.speed_cmps = (int32_t)(speed_mps * 100.0);
        s.accel_long_mmps2 = (int32_t)(accel_mps2 * 1000.0);
        s.accel_lat_mmps2 = (int32_t)(lat_mps2 * 1000.0);
        s.brake_bar_x10 = (uint16_t)(brake_bar * 10.0);
        s.steer_deg_x10 = (int16_t)(steer_deg * 10.0);
        s.throttle_pct = throttle;
        s.aeb_state = aeb;
        s.flags = flags;

        bus->seq++;
        __sync_synchronize();
        bus->latest = s;
        bus->producer_ticks++;
        __sync_synchronize();
        bus->seq++;

        nanosleep(&period, NULL);
    }
    return 0;
}
