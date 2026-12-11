#include "qnx_scope_protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <time.h>

#ifdef __QNX__
#include <sys/neutrino.h>
#include <sys/netmgr.h>
#include <sys/procfs.h>
#include <fcntl.h>
#include <devctl.h>

static pthread_mutex_t g_nopi_mutex;
static sem_t g_low_start_sem;
static sem_t g_low_ready_sem;
static sem_t g_med_start_sem;

static int g_pi_chid = -1;
static volatile int32_t g_observed_low_prio = 12;

static void pin_to_cpu0_fifo(int prio, const char *name) {
    unsigned runmask = 0x1;
    ThreadCtl(_NTO_TCTL_RUNMASK, (void *)(uintptr_t)runmask);
    struct sched_param sp;
    memset(&sp, 0, sizeof(sp));
    sp.sched_priority = prio;
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
    pthread_setname_np(pthread_self(), name);
}

static void busy_wait_us(uint32_t us) {
    uint64_t target = scope_now_ns() + (uint64_t)us * 1000ULL;
    volatile uint64_t sink = 0;
    while (scope_now_ns() < target) {
        sink += 1;
    }
    (void)sink;
}

static int32_t read_self_effective_prio(void) {
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/as", getpid());
    int fd = open(path, O_RDONLY);
    if (fd >= 0) {
        procfs_status status;
        memset(&status, 0, sizeof(status));
        status.tid = gettid();
        if (devctl(fd, DCMD_PROC_TIDSTATUS, &status, sizeof(status), NULL) == EOK) {
            close(fd);
            return (int32_t)status.priority;
        }
        close(fd);
    }
    int policy = 0;
    struct sched_param sp;
    if (pthread_getschedparam(pthread_self(), &policy, &sp) == 0) {
        return (int32_t)sp.sched_priority;
    }
    return 12;
}

/* Medium-priority CPU-bound interferer (Priority 20, pinned to CPU 0) */
static void *pi_medium_thread(void *arg) {
    (void)arg;
    pin_to_cpu0_fifo(20, "qscope_med_p20");

    while (1) {
        sem_wait(&g_med_start_sem);
        scope_lab_cmd_t cmd;
        scope_state_get_lab_cmd(&cmd);
        uint32_t load_us = cmd.cpu_load_us > 0 ? cmd.cpu_load_us : 4500;
        busy_wait_us(load_us);
    }
    return NULL;
}

/* Low-priority resource holder for NO-PI mode (Priority 12, pinned to CPU 0) */
static void *pi_low_nopi_thread(void *arg) {
    (void)arg;
    pin_to_cpu0_fifo(12, "qscope_low_nopi");

    while (1) {
        sem_wait(&g_low_start_sem);
        pthread_mutex_lock(&g_nopi_mutex);
        /* Signal High(28) that Low(12) now owns the non-PI mutex */
        sem_post(&g_low_ready_sem);
        /* Short 180us critical section: preempted by Medium(20) because NO PI */
        busy_wait_us(180);
        g_observed_low_prio = read_self_effective_prio();
        pthread_mutex_unlock(&g_nopi_mutex);
    }
    return NULL;
}

/* Low-priority QNX IPC server for QNX PI GUARD mode (Priority 12 -> boosted to 28 by kernel!) */
static void *pi_low_qnx_server(void *arg) {
    (void)arg;
    pin_to_cpu0_fifo(12, "qscope_low_pi");

    uint32_t req = 0;
    while (1) {
        int rcvid = MsgReceive(g_pi_chid, &req, sizeof(req), NULL);
        if (rcvid <= 0) {
            continue;
        }
        /* QNX Neutrino has atomically boosted our effective priority to 28! */
        busy_wait_us(180);
        int32_t eff = read_self_effective_prio();
        g_observed_low_prio = eff;
        MsgReply(rcvid, EOK, &eff, sizeof(eff));
    }
    return NULL;
}

/* High-priority critical safety controller (Priority 28, pinned to CPU 0) */
static void *pi_high_thread(void *arg) {
    (void)arg;
    pin_to_cpu0_fifo(28, "qscope_high_p28");

    int coid = ConnectAttach(ND_LOCAL_NODE, 0, g_pi_chid, _NTO_SIDE_CHANNEL, 0);
    if (coid == -1) {
        perror("[QNX-Scope] PI Lab ConnectAttach failed");
        return NULL;
    }

    while (1) {
        scope_lab_cmd_t cmd;
        scope_state_get_lab_cmd(&cmd);

        if (cmd.mode == LAB_MODE_INVERSION_NO_PI) {
            /* 1. Wake Low(12) and wait until it deterministically owns g_nopi_mutex */
            sem_post(&g_low_start_sem);
            sem_wait(&g_low_ready_sem);

            /* 2. Release Medium(20) CPU interferer, then immediately request mutex as High(28) */
            sem_post(&g_med_start_sem);
            uint64_t t0 = scope_now_ns();
            pthread_mutex_lock(&g_nopi_mutex);
            uint64_t t1 = scope_now_ns();
            pthread_mutex_unlock(&g_nopi_mutex);

            double wait_us = (double)(t1 - t0) / 1000.0;
            scope_state_record_lab(g_observed_low_prio, wait_us, false);

            struct timespec pause_ts = {0, 120000000L}; /* 120ms */
            nanosleep(&pause_ts, NULL);

        } else if (cmd.mode == LAB_MODE_QNX_PI_GUARD) {
            /* Release Medium(20) interferer AND immediately send QNX MsgSend to Low(12) */
            sem_post(&g_med_start_sem);
            uint32_t req = 1;
            int32_t eff_prio = 12;

            uint64_t t0 = scope_now_ns();
            if (MsgSend(coid, &req, sizeof(req), &eff_prio, sizeof(eff_prio)) == 0) {
                uint64_t t1 = scope_now_ns();
                double wait_us = (double)(t1 - t0) / 1000.0;
                bool boosted = (eff_prio >= 28);
                scope_state_record_lab(eff_prio, wait_us, boosted);
            }
            struct timespec pause_ts = {0, 120000000L}; /* 120ms */
            nanosleep(&pause_ts, NULL);

        } else {
            scope_state_record_lab(12, 0.0, false);
            struct timespec idle_ts = {0, 150000000L};
            nanosleep(&idle_ts, NULL);
        }
    }
    return NULL;
}

int scope_pi_lab_start(void) {
    sem_init(&g_low_start_sem, 0, 0);
    sem_init(&g_low_ready_sem, 0, 0);
    sem_init(&g_med_start_sem, 0, 0);

    pthread_mutexattr_t mattr;
    pthread_mutexattr_init(&mattr);
    pthread_mutexattr_setprotocol(&mattr, PTHREAD_PRIO_NONE);
    pthread_mutex_init(&g_nopi_mutex, &mattr);
    pthread_mutexattr_destroy(&mattr);

    /* Default ChannelCreate(0) enables QNX Priority Inheritance across MsgSend! */
    g_pi_chid = ChannelCreate(0);
    if (g_pi_chid == -1) {
        perror("[QNX-Scope] PI Lab ChannelCreate failed");
        return -1;
    }

    pthread_t t_med, t_low_nopi, t_low_pi, t_high;
    if (pthread_create(&t_med, NULL, pi_medium_thread, NULL) != 0) return -1;
    pthread_detach(t_med);
    if (pthread_create(&t_low_nopi, NULL, pi_low_nopi_thread, NULL) != 0) return -1;
    pthread_detach(t_low_nopi);
    if (pthread_create(&t_low_pi, NULL, pi_low_qnx_server, NULL) != 0) return -1;
    pthread_detach(t_low_pi);
    if (pthread_create(&t_high, NULL, pi_high_thread, NULL) != 0) return -1;
    pthread_detach(t_high);

    printf("[QNX-Scope] Priority Inheritance Lab armed (CPU0 pinned: L=12, M=20, H=28)\n");
    return 0;
}

#else
int scope_pi_lab_start(void) {
    return 0;
}
#endif
