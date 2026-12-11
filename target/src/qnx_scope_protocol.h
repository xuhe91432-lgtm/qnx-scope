#ifndef QNX_SCOPE_PROTOCOL_H
#define QNX_SCOPE_PROTOCOL_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __QNX__
#include <devctl.h>
#include <sys/neutrino.h>
#include <sys/syspage.h>
#endif

#define QNX_SCOPE_VERSION          "1.0.0"
#define QNX_SCOPE_DEV_PATH         "/dev/qnxscope"
#define QNX_SCOPE_DEFAULT_PORT     9800
#define QNX_SCOPE_MAX_PROCS        32
#define QNX_SCOPE_HISTORY_WINDOW   128

/* Custom QNX Resource Manager devctl() commands on /dev/qnxscope */
#ifdef __QNX__
#define _DCMD_QNXSCOPE             _DCMD_MISC
#define DCMD_SCOPE_GET_METRICS     __DIOF(_DCMD_QNXSCOPE, 0x10, scope_snapshot_t)
#define DCMD_SCOPE_SET_LAB_MODE    __DIOT(_DCMD_QNXSCOPE, 0x11, scope_lab_cmd_t)
#define DCMD_SCOPE_RESET_STATS     __DION(_DCMD_QNXSCOPE, 0x12)
#endif

/* Priority Inheritance Lab Modes */
typedef enum {
    LAB_MODE_IDLE = 0,               /* Baseline deterministic IPC only */
    LAB_MODE_INVERSION_NO_PI = 1,    /* Priority Inversion WITHOUT QNX PI (mutex non-PI / spin contention) */
    LAB_MODE_QNX_PI_GUARD = 2,       /* Same workload WITH QNX MsgSend Priority Inheritance */
    LAB_MODE_STORM_BURST = 3         /* High-frequency pulse + IPC burst stress test */
} scope_lab_mode_t;

typedef struct {
    int32_t  mode;                   /* scope_lab_mode_t */
    uint32_t cpu_load_us;            /* Synthetic medium-priority interference duration in us */
    uint32_t deadline_us;            /* Hard real-time deadline threshold in us */
} scope_lab_cmd_t;

typedef struct {
    uint64_t timestamp_ns;
    uint64_t seq;

    /* IPC Round-Trip Latency (MsgSend -> MsgReceive -> MsgReply) in microseconds */
    double   ipc_last_us;
    double   ipc_p50_us;
    double   ipc_p95_us;
    double   ipc_p99_us;
    double   ipc_max_us;
    double   ipc_jitter_us;

    /* Pulse delivery latency (MsgSendPulse) in microseconds */
    double   pulse_last_us;
    uint64_t ipc_total_msgs;
    uint64_t deadline_misses;
    uint32_t deadline_us;

    /* Priority Inheritance Lab telemetry */
    int32_t  lab_mode;
    int32_t  low_thread_base_prio;
    int32_t  low_thread_eff_prio;    /* Jumps to high_thread_prio when QNX PI engages! */
    int32_t  med_thread_prio;
    int32_t  high_thread_prio;
    double   pi_boost_events;
    double   high_wait_us;           /* Blocking time of critical high-priority thread */
    double   no_pi_baseline_p99_us;  /* Recorded P99 without PI for live speedup comparison */
    double   pi_protected_p99_us;    /* Recorded P99 with QNX PI */

    /* Kernel & System health */
    uint32_t num_cpus;
    uint64_t cycles_per_sec;
    uint32_t active_procs;
    uint32_t active_threads;
    uint32_t resmgr_devctl_calls;
    uint32_t resmgr_read_calls;
} scope_snapshot_t;

typedef struct {
    int32_t  pid;
    int32_t  tid;
    int32_t  priority;
    int32_t  policy;                 /* SCHED_FIFO / SCHED_RR / SCHED_OTHER */
    int32_t  state;                  /* QNX thread state (READY, RUNNING, REPLY, RECEIVE, etc.) */
    uint64_t sutime_ns;
    char     name[48];
} scope_proc_entry_t;

typedef struct {
    char     sysname[32];
    char     release[32];
    char     version[64];
    char     machine[32];
    char     nodename[64];
    uint32_t num_cpus;
    uint64_t cycles_per_sec;
} scope_sysinfo_t;

/* Shared state accessors across agent modules */
void scope_state_init(void);
void scope_state_get_sysinfo(scope_sysinfo_t *out);
void scope_state_get_snapshot(scope_snapshot_t *out);
void scope_state_set_lab_cmd(const scope_lab_cmd_t *cmd);
void scope_state_get_lab_cmd(scope_lab_cmd_t *out);
void scope_state_reset_stats(void);
void scope_state_record_ipc(double ipc_us, double pulse_us);
void scope_state_record_lab(int32_t eff_low_prio, double high_wait_us, bool boosted);
void scope_state_inc_resmgr_read(void);
void scope_state_inc_resmgr_devctl(void);

/* Module entry points */
int  scope_resmgr_start(void);
int  scope_ipc_probe_start(void);
int  scope_pi_lab_start(void);
int  scope_proc_sample(scope_proc_entry_t *entries, size_t max_entries);
int  scope_telemetry_serve(int port);

/* High-resolution monotonic clock in nanoseconds using QNX ClockCycles() */
uint64_t scope_now_ns(void);

#endif /* QNX_SCOPE_PROTOCOL_H */
