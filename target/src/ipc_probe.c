#include "qnx_scope_protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sched.h>
#include <time.h>

#ifdef __QNX__
#include <sys/neutrino.h>
#include <sys/netmgr.h>

#define SCOPE_PULSE_CODE  (_PULSE_CODE_MINAVAIL + 1)

typedef struct {
    uint32_t magic;
    uint32_t seq;
    uint64_t t_send_ns;
} ipc_ping_msg_t;

typedef struct {
    uint32_t magic;
    uint32_t seq;
    uint64_t t_recv_ns;
} ipc_pong_msg_t;

static int g_probe_chid = -1;
static volatile uint64_t g_last_pulse_sent_ns = 0;
static volatile double   g_last_pulse_lat_us = 0.0;

static void set_thread_fifo(int prio) {
    struct sched_param sp;
    memset(&sp, 0, sizeof(sp));
    sp.sched_priority = prio;
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
}

static void *ipc_server_thread(void *arg) {
    (void)arg;
    set_thread_fifo(22);
    pthread_setname_np(pthread_self(), "qscope_ipc_srv");

    union {
        struct _pulse pulse;
        ipc_ping_msg_t ping;
    } rx;

    while (1) {
        int rcvid = MsgReceive(g_probe_chid, &rx, sizeof(rx), NULL);
        if (rcvid == -1) {
            continue;
        }
        if (rcvid == 0) {
            /* Asynchronous QNX Pulse received */
            if (rx.pulse.code == SCOPE_PULSE_CODE) {
                uint64_t now = scope_now_ns();
                uint64_t sent = g_last_pulse_sent_ns;
                if (now > sent && sent > 0) {
                    g_last_pulse_lat_us = (double)(now - sent) / 1000.0;
                }
            }
            continue;
        }

        ipc_pong_msg_t pong;
        pong.magic = 0x51534350;
        pong.seq = rx.ping.seq;
        pong.t_recv_ns = scope_now_ns();
        MsgReply(rcvid, EOK, &pong, sizeof(pong));
    }
    return NULL;
}

static void *ipc_client_thread(void *arg) {
    (void)arg;
    set_thread_fifo(24);
    pthread_setname_np(pthread_self(), "qscope_ipc_cli");

    int coid = ConnectAttach(ND_LOCAL_NODE, 0, g_probe_chid, _NTO_SIDE_CHANNEL, 0);
    if (coid == -1) {
        perror("[QNX-Scope] ConnectAttach failed");
        return NULL;
    }

    uint32_t seq = 0;
    while (1) {
        scope_lab_cmd_t cmd;
        scope_state_get_lab_cmd(&cmd);

        /* Measure synchronous MsgSend -> MsgReceive -> MsgReply round-trip */
        ipc_ping_msg_t ping;
        ipc_pong_msg_t pong;
        ping.magic = 0x51534350;
        ping.seq = ++seq;
        uint64_t t0 = scope_now_ns();
        ping.t_send_ns = t0;

        if (MsgSend(coid, &ping, sizeof(ping), &pong, sizeof(pong)) == 0) {
            uint64_t t1 = scope_now_ns();
            double rtt_us = (double)(t1 - t0) / 1000.0;

            /* Also fire a non-blocking QNX Pulse every 2nd cycle */
            if ((seq & 1U) == 0) {
                g_last_pulse_sent_ns = scope_now_ns();
                MsgSendPulse(coid, 24, SCOPE_PULSE_CODE, (int)seq);
            }
            scope_state_record_ipc(rtt_us, g_last_pulse_lat_us);
        }

        struct timespec ts;
        ts.tv_sec = 0;
        ts.tv_nsec = (cmd.mode == LAB_MODE_STORM_BURST) ? 10000000L : 50000000L; /* 100Hz or 20Hz */
        nanosleep(&ts, NULL);
    }
    return NULL;
}

int scope_ipc_probe_start(void) {
    g_probe_chid = ChannelCreate(0);
    if (g_probe_chid == -1) {
        perror("[QNX-Scope] ChannelCreate failed");
        return -1;
    }

    pthread_t srv_tid, cli_tid;
    if (pthread_create(&srv_tid, NULL, ipc_server_thread, NULL) != 0) {
        return -1;
    }
    pthread_detach(srv_tid);

    if (pthread_create(&cli_tid, NULL, ipc_client_thread, NULL) != 0) {
        return -1;
    }
    pthread_detach(cli_tid);

    printf("[QNX-Scope] Native QNX MsgSend/Pulse IPC probe active (chid=%d)\n", g_probe_chid);
    return 0;
}

#else
int scope_ipc_probe_start(void) {
    return 0;
}
#endif
