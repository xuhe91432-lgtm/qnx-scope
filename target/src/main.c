#include "qnx_scope_protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <pthread.h>
#include <time.h>
#include <math.h>
#include <sys/utsname.h>

#ifdef __QNX__
#include <sys/neutrino.h>
#include <sys/syspage.h>
#endif

static pthread_mutex_t g_state_lock = PTHREAD_MUTEX_INITIALIZER;
static scope_sysinfo_t  g_sysinfo;
static scope_lab_cmd_t  g_lab_cmd = {
    .mode = LAB_MODE_IDLE,
    .cpu_load_us = 4500,
    .deadline_us = 1000
};

static double   g_ipc_ring[QNX_SCOPE_HISTORY_WINDOW];
static size_t   g_ipc_ring_count = 0;
static size_t   g_ipc_ring_idx = 0;

static uint64_t g_seq = 0;
static uint64_t g_ipc_total = 0;
static uint64_t g_deadline_misses = 0;
static double   g_ipc_last_us = 0.0;
static double   g_ipc_max_us = 0.0;
static double   g_pulse_last_us = 0.0;

static int32_t  g_low_eff_prio = 12;
static double   g_pi_boost_events = 0.0;
static double   g_high_wait_us = 0.0;
static double   g_no_pi_p99_us = 0.0;
static double   g_pi_p99_us = 0.0;

static uint32_t g_resmgr_reads = 0;
static uint32_t g_resmgr_devctls = 0;

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da > db) - (da < db);
}

uint64_t scope_now_ns(void) {
#ifdef __QNX__
    uint64_t cps = SYSPAGE_ENTRY(qtime)->cycles_per_sec;
    uint64_t cyc = ClockCycles();
    if (cps == 0) {
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
    }
    return (uint64_t)(((double)cyc / (double)cps) * 1e9);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
#endif
}

void scope_state_init(void) {
    struct utsname u;
    memset(&g_sysinfo, 0, sizeof(g_sysinfo));
    if (uname(&u) == 0) {
        snprintf(g_sysinfo.sysname, sizeof(g_sysinfo.sysname), "%.31s", u.sysname);
        snprintf(g_sysinfo.release, sizeof(g_sysinfo.release), "%.31s", u.release);
        snprintf(g_sysinfo.version, sizeof(g_sysinfo.version), "%.63s", u.version);
        snprintf(g_sysinfo.machine, sizeof(g_sysinfo.machine), "%.31s", u.machine);
        snprintf(g_sysinfo.nodename, sizeof(g_sysinfo.nodename), "%.63s", u.nodename);
    } else {
        snprintf(g_sysinfo.sysname, sizeof(g_sysinfo.sysname), "QNX");
        snprintf(g_sysinfo.release, sizeof(g_sysinfo.release), "8.0.0");
    }

#ifdef __QNX__
    g_sysinfo.num_cpus = _syspage_ptr->num_cpu;
    g_sysinfo.cycles_per_sec = SYSPAGE_ENTRY(qtime)->cycles_per_sec;
#else
    g_sysinfo.num_cpus = 2;
    g_sysinfo.cycles_per_sec = 1000000000ULL;
#endif
}

void scope_state_get_sysinfo(scope_sysinfo_t *out) {
    pthread_mutex_lock(&g_state_lock);
    *out = g_sysinfo;
    pthread_mutex_unlock(&g_state_lock);
}

void scope_state_set_lab_cmd(const scope_lab_cmd_t *cmd) {
    pthread_mutex_lock(&g_state_lock);
    if (cmd->mode >= LAB_MODE_IDLE && cmd->mode <= LAB_MODE_STORM_BURST) {
        g_lab_cmd.mode = cmd->mode;
    }
    if (cmd->cpu_load_us >= 500 && cmd->cpu_load_us <= 25000) {
        g_lab_cmd.cpu_load_us = cmd->cpu_load_us;
    }
    if (cmd->deadline_us >= 50 && cmd->deadline_us <= 50000) {
        g_lab_cmd.deadline_us = cmd->deadline_us;
    }
    pthread_mutex_unlock(&g_state_lock);
}

void scope_state_get_lab_cmd(scope_lab_cmd_t *out) {
    pthread_mutex_lock(&g_state_lock);
    *out = g_lab_cmd;
    pthread_mutex_unlock(&g_state_lock);
}

void scope_state_reset_stats(void) {
    pthread_mutex_lock(&g_state_lock);
    g_ipc_ring_count = 0;
    g_ipc_ring_idx = 0;
    g_ipc_total = 0;
    g_deadline_misses = 0;
    g_ipc_max_us = 0.0;
    g_pi_boost_events = 0.0;
    g_no_pi_p99_us = 0.0;
    g_pi_p99_us = 0.0;
    pthread_mutex_unlock(&g_state_lock);
}

void scope_state_record_ipc(double ipc_us, double pulse_us) {
    pthread_mutex_lock(&g_state_lock);
    g_ipc_last_us = ipc_us;
    g_pulse_last_us = pulse_us;
    g_ipc_total++;
    if (ipc_us > g_ipc_max_us) {
        g_ipc_max_us = ipc_us;
    }
    if (ipc_us > (double)g_lab_cmd.deadline_us) {
        g_deadline_misses++;
    }
    g_ipc_ring[g_ipc_ring_idx] = ipc_us;
    g_ipc_ring_idx = (g_ipc_ring_idx + 1) % QNX_SCOPE_HISTORY_WINDOW;
    if (g_ipc_ring_count < QNX_SCOPE_HISTORY_WINDOW) {
        g_ipc_ring_count++;
    }
    pthread_mutex_unlock(&g_state_lock);
}

void scope_state_record_lab(int32_t eff_low_prio, double high_wait_us, bool boosted) {
    pthread_mutex_lock(&g_state_lock);
    g_low_eff_prio = eff_low_prio;
    g_high_wait_us = high_wait_us;
    if (boosted) {
        g_pi_boost_events += 1.0;
    }
    if (g_lab_cmd.mode == LAB_MODE_INVERSION_NO_PI) {
        if (high_wait_us > g_no_pi_p99_us * 0.92 || g_no_pi_p99_us == 0.0) {
            g_no_pi_p99_us = (g_no_pi_p99_us == 0.0)
                ? high_wait_us
                : (g_no_pi_p99_us * 0.7 + high_wait_us * 0.3);
        }
        if (high_wait_us > (double)g_lab_cmd.deadline_us) {
            g_deadline_misses++;
        }
    } else if (g_lab_cmd.mode == LAB_MODE_QNX_PI_GUARD) {
        g_pi_p99_us = (g_pi_p99_us == 0.0)
            ? high_wait_us
            : (g_pi_p99_us * 0.75 + high_wait_us * 0.25);
    }
    pthread_mutex_unlock(&g_state_lock);
}

void scope_state_inc_resmgr_read(void) {
    pthread_mutex_lock(&g_state_lock);
    g_resmgr_reads++;
    pthread_mutex_unlock(&g_state_lock);
}

void scope_state_inc_resmgr_devctl(void) {
    pthread_mutex_lock(&g_state_lock);
    g_resmgr_devctls++;
    pthread_mutex_unlock(&g_state_lock);
}

void scope_state_get_snapshot(scope_snapshot_t *out) {
    double sorted[QNX_SCOPE_HISTORY_WINDOW];
    size_t n = 0;

    pthread_mutex_lock(&g_state_lock);
    memset(out, 0, sizeof(*out));
    out->timestamp_ns = scope_now_ns();
    out->seq = ++g_seq;
    out->ipc_last_us = g_ipc_last_us;
    out->ipc_max_us = g_ipc_max_us;
    out->pulse_last_us = g_pulse_last_us;
    out->ipc_total_msgs = g_ipc_total;
    out->deadline_misses = g_deadline_misses;
    out->deadline_us = g_lab_cmd.deadline_us;

    out->lab_mode = g_lab_cmd.mode;
    out->low_thread_base_prio = 12;
    out->low_thread_eff_prio = g_low_eff_prio;
    out->med_thread_prio = 20;
    out->high_thread_prio = 28;
    out->pi_boost_events = g_pi_boost_events;
    out->high_wait_us = g_high_wait_us;
    out->no_pi_baseline_p99_us = g_no_pi_p99_us;
    out->pi_protected_p99_us = g_pi_p99_us;

    out->num_cpus = g_sysinfo.num_cpus;
    out->cycles_per_sec = g_sysinfo.cycles_per_sec;
    out->resmgr_read_calls = g_resmgr_reads;
    out->resmgr_devctl_calls = g_resmgr_devctls;

    n = g_ipc_ring_count;
    if (n > 0) {
        memcpy(sorted, g_ipc_ring, n * sizeof(double));
    }
    pthread_mutex_unlock(&g_state_lock);

    if (n > 0) {
        qsort(sorted, n, sizeof(double), cmp_double);
        out->ipc_p50_us = sorted[(n - 1) * 50 / 100];
        out->ipc_p95_us = sorted[(n - 1) * 95 / 100];
        out->ipc_p99_us = sorted[(n - 1) * 99 / 100];
        out->ipc_jitter_us = out->ipc_p99_us - out->ipc_p50_us;
    }
}

int main(int argc, char **argv) {
    int port = QNX_SCOPE_DEFAULT_PORT;
    if (argc > 1) {
        int parsed = atoi(argv[1]);
        if (parsed > 0 && parsed < 65535) {
            port = parsed;
        }
    }

    signal(SIGPIPE, SIG_IGN);
    scope_state_init();

    scope_sysinfo_t si;
    scope_state_get_sysinfo(&si);
    printf("============================================================\n");
    printf(" QNX-Scope Target Agent v%s\n", QNX_SCOPE_VERSION);
    printf(" OS: %s %s (%s) | CPUs: %u | Clock: %llu Hz\n",
           si.sysname, si.release, si.machine,
           si.num_cpus, (unsigned long long)si.cycles_per_sec);
    printf(" Resource Manager: %s | Telemetry Port: %d\n",
           QNX_SCOPE_DEV_PATH, port);
    printf("============================================================\n");
    fflush(stdout);

    if (scope_resmgr_start() != 0) {
        fprintf(stderr, "[WARN] Resource Manager %s failed to attach (run as root on QNX).\n",
                QNX_SCOPE_DEV_PATH);
    }

    if (scope_ipc_probe_start() != 0) {
        fprintf(stderr, "[ERR] Failed to start QNX IPC probe threads.\n");
        return EXIT_FAILURE;
    }

    if (scope_pi_lab_start() != 0) {
        fprintf(stderr, "[ERR] Failed to start Priority Inheritance Lab threads.\n");
        return EXIT_FAILURE;
    }

    return scope_telemetry_serve(port);
}
