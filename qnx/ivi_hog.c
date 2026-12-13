/*
 * ivi_hog - Best-Effort Infotainment CPU Stress Generator (SCHED_OTHER prio 10)
 *
 * Saturates spare CPU cores to demonstrate that QNX OS 8.0's SCHED_FIFO
 * priority-60 edrd sampler maintains deterministic 100 Hz capture with zero drops.
 */
#include "edr_abi.h"

#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static volatile int g_running = 1;

static void on_sig(int sig) {
    (void)sig;
    g_running = 0;
}

static void *burn_worker(void *arg) {
    (void)arg;
    struct sched_param sp;
    memset(&sp, 0, sizeof(sp));
    sp.sched_priority = 10;
    pthread_setschedparam(pthread_self(), SCHED_OTHER, &sp);

    volatile uint64_t x = 0x9e3779b97f4a7c15ull;
    while (g_running) {
        x = x * 6364136223846793005ull + 1442695040888963407ull;
    }
    return NULL;
}

int main(int argc, char **argv) {
    int nthreads = (argc > 1) ? atoi(argv[1]) : 4;
    if (nthreads < 1) nthreads = 1;
    if (nthreads > 16) nthreads = 16;

    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);

    int fd = shm_open(EDR_SHM_NAME, O_RDWR, 0666);
    edr_shm_bus_t *bus = NULL;
    if (fd >= 0) {
        bus = mmap(NULL, sizeof(edr_shm_bus_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (bus == MAP_FAILED) bus = NULL;
    }
    if (bus) bus->ivi_load_active = (uint32_t)nthreads;

    fprintf(stdout, "ivi_hog: spawning %d SCHED_OTHER prio-10 CPU burners\n", nthreads);
    fflush(stdout);

    pthread_t th[16];
    for (int i = 0; i < nthreads; ++i) pthread_create(&th[i], NULL, burn_worker, NULL);
    for (int i = 0; i < nthreads; ++i) pthread_join(th[i], NULL);

    if (bus) bus->ivi_load_active = 0;
    return 0;
}
