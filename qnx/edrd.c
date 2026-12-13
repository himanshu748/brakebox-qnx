/*
 * edrd - QNX OS 8.0 Automotive Event Data Recorder (UN R160 EDR) Resource Manager
 *
 * Exposes /dev/edr via resmgr_attach(), consumes 100 Hz ADAS telemetry from
 * /dev/shmem/brakebox_bus on a SCHED_FIFO priority-60 SIGEV_PULSE timer,
 * seals tamper-evident CRC32 + SHA-256 hash-chained freeze frames (-5.0s..+0.5s),
 * and refuses writes to sealed records with EROFS.
 */
#include "edr_core.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/iofunc.h>
#include <sys/mman.h>
#include <sys/neutrino.h>
#include <sys/resmgr.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define EDR_PULSE_CODE (_PULSE_CODE_MINAVAIL + 1)

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static edr_vault_t     g_vault;
static edr_shm_bus_t  *g_bus = NULL;
static volatile int    g_running = 1;
static char            g_vault_dir[256] = "/var/edr";

static uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static void persist_latest_record(const edr_freeze_record_t *rec) {
    mkdir(g_vault_dir, 0755);
    char path[320];
    snprintf(path, sizeof(path), "%s/event-%03u.edr", g_vault_dir, rec->header.event_id);
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0444);
    if (fd >= 0) {
        ssize_t unused = write(fd, rec, sizeof(*rec));
        (void)unused;
        fsync(fd);
        close(fd);
    }
}

static int read_bus_sample(edr_sample_t *out) {
    if (!g_bus) return -1;
    for (int tries = 0; tries < 8; ++tries) {
        uint32_t s1 = g_bus->seq;
        if (s1 & 1u) continue;
        __sync_synchronize();
        edr_sample_t tmp = g_bus->latest;
        __sync_synchronize();
        uint32_t s2 = g_bus->seq;
        if (s1 == s2 && s1 > 0) {
            *out = tmp;
            return 0;
        }
    }
    return -1;
}

static void *sampler_thread(void *arg) {
    (void)arg;
    struct sched_param sp;
    memset(&sp, 0, sizeof(sp));
    sp.sched_priority = 60;
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);

    int chid = ChannelCreate(0);
    int coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);

    struct sigevent ev;
    SIGEV_PULSE_INIT(&ev, coid, 60, EDR_PULSE_CODE, 0);

    timer_t tid;
    if (timer_create(CLOCK_MONOTONIC, &ev, &tid) != 0) {
        perror("edrd: timer_create");
        return NULL;
    }

    struct itimerspec its;
    its.it_value.tv_sec = 0;
    its.it_value.tv_nsec = 10000000; /* 10 ms = 100 Hz */
    its.it_interval = its.it_value;
    timer_settime(tid, 0, &its, NULL);

    uint64_t expected_ns = now_ns() + 10000000ull;
    struct _pulse pulse;

    while (g_running) {
        int rcvid = MsgReceivePulse(chid, &pulse, sizeof(pulse), NULL);
        if (rcvid != 0 || pulse.code != EDR_PULSE_CODE) continue;

        uint64_t t_now = now_ns();
        int64_t err_ns = (int64_t)(t_now - expected_ns);
        if (err_ns < 0) err_ns = -err_ns;
        uint32_t jitter_us = (uint32_t)(err_ns / 1000ll);
        expected_ns = t_now + 10000000ull;

        edr_sample_t s;
        if (read_bus_sample(&s) != 0) {
            memset(&s, 0, sizeof(s));
            s.ts_ns = t_now;
        }

        pthread_mutex_lock(&g_lock);
        int sealed = edr_vault_ingest(&g_vault, &s, jitter_us);
        edr_freeze_record_t sealed_copy;
        if (sealed) {
            edr_vault_get_record(&g_vault, g_vault.record_count - 1u, &sealed_copy);
        }
        pthread_mutex_unlock(&g_lock);

        if (sealed) {
            persist_latest_record(&sealed_copy);
            fprintf(stdout, "edrd: SEALED UN R160 event #%u (samples=%u, dv=%d cm/s, peak=%d mm/s^2, crc=0x%08x)\n",
                    sealed_copy.header.event_id, sealed_copy.header.sample_count,
                    sealed_copy.header.delta_v_cmps, sealed_copy.header.peak_decel_mmps2,
                    sealed_copy.header.crc32);
            fflush(stdout);
        }
    }

    timer_delete(tid);
    ConnectDetach(coid);
    ChannelDestroy(chid);
    return NULL;
}

static int io_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb_raw) {
    iofunc_ocb_t *ocb = (iofunc_ocb_t *)ocb_raw;
    int sts;
    if ((sts = iofunc_read_verify(ctp, msg, ocb, NULL)) != EOK) return sts;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;

    edr_status_t st;
    pthread_mutex_lock(&g_lock);
    edr_vault_get_status(&g_vault, g_bus ? g_bus->scenario : 0, g_bus ? g_bus->ivi_load_active : 0, &st);
    pthread_mutex_unlock(&g_lock);

    char buf[512];
    int len = snprintf(buf, sizeof(buf),
        "ticks=%llu sealed=%u chain_valid=%u tamper_refused=%u jitter_p50_us=%u jitter_p99_us=%u jitter_max_us=%u speed_cmps=%d accel_mmps2=%d brake_bar_x10=%u aeb=%u\n",
        (unsigned long long)st.ticks_captured, st.sealed_records, st.chain_valid,
        st.tamper_attempts_refused, st.jitter_p50_us, st.jitter_p99_us, st.jitter_max_us,
        st.latest.speed_cmps, st.latest.accel_long_mmps2, st.latest.brake_bar_x10, st.latest.aeb_state);

    if (ocb->offset >= len) {
        _IO_SET_READ_NBYTES(ctp, 0);
        return EOK;
    }
    int avail = len - (int)ocb->offset;
    int nbytes = (int)msg->i.nbytes < avail ? (int)msg->i.nbytes : avail;
    MsgReply(ctp->rcvid, nbytes, buf + ocb->offset, (size_t)nbytes);
    ocb->offset += nbytes;
    return _RESMGR_NOREPLY;
}

static int io_write(resmgr_context_t *ctp, io_write_t *msg, RESMGR_OCB_T *ocb) {
    (void)ctp; (void)msg; (void)ocb;
    /* Sealed EDR vault refuses direct overwrite attempts */
    pthread_mutex_lock(&g_lock);
    edr_vault_refuse_tamper(&g_vault, 0);
    pthread_mutex_unlock(&g_lock);
    return EROFS;
}

static int io_devctl(resmgr_context_t *ctp, io_devctl_t *msg, RESMGR_OCB_T *ocb) {
    int sts;
    if ((sts = iofunc_devctl_default(ctp, msg, ocb)) != _RESMGR_DEFAULT) return sts;

    void *data = _DEVCTL_DATA(msg->i);
    int nbytes = 0;

    pthread_mutex_lock(&g_lock);
    switch (msg->i.dcmd) {
    case DCMD_EDR_GET_STATUS: {
        edr_status_t *st = (edr_status_t *)data;
        edr_vault_get_status(&g_vault, g_bus ? g_bus->scenario : 0, g_bus ? g_bus->ivi_load_active : 0, st);
        nbytes = (int)sizeof(*st);
        sts = EOK;
        break;
    }
    case DCMD_EDR_TRIGGER:
        sts = (edr_vault_trigger(&g_vault, EDR_TRIG_MANUAL, now_ns()) == 0) ? EOK : EBUSY;
        break;
    case DCMD_EDR_GET_RECORD: {
        edr_freeze_record_t *rec = (edr_freeze_record_t *)data;
        uint32_t idx = rec->header.event_id;
        if (edr_vault_get_record(&g_vault, idx, rec) == 0) {
            nbytes = (int)sizeof(*rec);
            sts = EOK;
        } else {
            sts = ENOENT;
        }
        break;
    }
    case DCMD_EDR_VERIFY_CHAIN: {
        uint32_t *ok = (uint32_t *)data;
        *ok = (uint32_t)edr_vault_verify_chain(&g_vault);
        nbytes = (int)sizeof(*ok);
        sts = EOK;
        break;
    }
    case DCMD_EDR_SET_SCENARIO: {
        uint32_t *sc = (uint32_t *)data;
        if (g_bus) g_bus->scenario = *sc;
        sts = EOK;
        break;
    }
    case DCMD_EDR_ATTEMPT_TAMPER: {
        uint32_t *eid = (uint32_t *)data;
        edr_vault_refuse_tamper(&g_vault, *eid);
        sts = EROFS;
        break;
    }
    default:
        sts = ENOTTY;
        break;
    }
    pthread_mutex_unlock(&g_lock);

    memset(&msg->o, 0, sizeof(msg->o));
    msg->o.nbytes = nbytes;
    if (sts != EOK) return sts;
    return _RESMGR_PTR(ctp, &msg->o, sizeof(msg->o) + (size_t)nbytes);
}

static void on_sig(int sig) {
    (void)sig;
    g_running = 0;
}

int main(int argc, char **argv) {
    if (argc > 1) {
        snprintf(g_vault_dir, sizeof(g_vault_dir), "%s", argv[1]);
    }
    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);

    edr_vault_init(&g_vault);

    int shm_fd = shm_open(EDR_SHM_NAME, O_RDWR | O_CREAT, 0666);
    if (shm_fd < 0) {
        perror("edrd: shm_open");
        return 1;
    }
    if (ftruncate(shm_fd, sizeof(edr_shm_bus_t)) != 0) {
        perror("edrd: ftruncate");
        return 1;
    }
    g_bus = mmap(NULL, sizeof(edr_shm_bus_t), PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
    if (g_bus == MAP_FAILED) {
        perror("edrd: mmap");
        return 1;
    }

    dispatch_t *dpp = dispatch_create();
    if (!dpp) {
        perror("edrd: dispatch_create");
        return 1;
    }

    resmgr_attr_t rattr;
    memset(&rattr, 0, sizeof(rattr));
    rattr.nparts_max = 1;
    rattr.msg_max_size = (unsigned)(sizeof(io_devctl_t) + sizeof(edr_freeze_record_t) + 64);

    resmgr_connect_funcs_t cfuncs;
    resmgr_io_funcs_t      ifuncs;
    iofunc_attr_t          iattr;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &cfuncs, _RESMGR_IO_NFUNCS, &ifuncs);
    ifuncs.read   = io_read;
    ifuncs.write  = io_write;
    ifuncs.devctl = io_devctl;
    iofunc_attr_init(&iattr, S_IFCHR | 0666, NULL, NULL);

    int id = resmgr_attach(dpp, &rattr, EDR_DEV_PATH, _FTYPE_ANY, 0, &cfuncs, &ifuncs, &iattr);
    if (id == -1) {
        perror("edrd: resmgr_attach");
        return 1;
    }

    pthread_t th;
    pthread_create(&th, NULL, sampler_thread, NULL);

    fprintf(stdout, "edrd: attached %s (SCHED_FIFO 60, 100 Hz SIGEV_PULSE, vault=%s)\n",
            EDR_DEV_PATH, g_vault_dir);
    fflush(stdout);

    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    while (g_running) {
        ctp = dispatch_block(ctp);
        if (!ctp) break;
        dispatch_handler(ctp);
    }

    pthread_join(th, NULL);
    return 0;
}
