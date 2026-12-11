#include "qnx_scope_protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <time.h>

static void handle_client_command(const char *line) {
    scope_lab_cmd_t cmd;
    scope_state_get_lab_cmd(&cmd);

    if (strncmp(line, "MODE ", 5) == 0) {
        cmd.mode = atoi(line + 5);
        scope_state_set_lab_cmd(&cmd);
        printf("[QNX-Scope] Host cmd -> LAB_MODE=%d\n", cmd.mode);
    } else if (strncmp(line, "LOAD ", 5) == 0) {
        cmd.cpu_load_us = (uint32_t)atoi(line + 5);
        scope_state_set_lab_cmd(&cmd);
        printf("[QNX-Scope] Host cmd -> CPU_LOAD=%u us\n", cmd.cpu_load_us);
    } else if (strncmp(line, "DEADLINE ", 9) == 0) {
        cmd.deadline_us = (uint32_t)atoi(line + 9);
        scope_state_set_lab_cmd(&cmd);
        printf("[QNX-Scope] Host cmd -> DEADLINE=%u us\n", cmd.deadline_us);
    } else if (strncmp(line, "RESET", 5) == 0) {
        scope_state_reset_stats();
        printf("[QNX-Scope] Host cmd -> RESET STATS\n");
    }
    fflush(stdout);
}

static const char *qnx_state_name(int32_t st) {
    switch (st) {
        case 1:  return "DEAD";
        case 2:  return "READY";
        case 3:  return "RUNNING";
        case 4:  return "RECEIVE";
        case 5:  return "REPLY";
        case 6:  return "SEND";
        case 7:  return "SIGWAIT";
        case 10: return "NANOSLEEP";
        case 11: return "MUTEX";
        case 12: return "CONDVAR";
        default: return "WAIT";
    }
}

static size_t format_telemetry_json(char *buf, size_t cap) {
    scope_sysinfo_t si;
    scope_snapshot_t snap;
    scope_proc_entry_t procs[QNX_SCOPE_MAX_PROCS];

    scope_state_get_sysinfo(&si);
    scope_state_get_snapshot(&snap);
    int nprocs = scope_proc_sample(procs, 16);

    int off = snprintf(
        buf, cap,
        "{\"type\":\"telemetry\",\"source\":\"QNX_8_LIVE\","
        "\"sys\":{\"sysname\":\"%s\",\"release\":\"%s\",\"machine\":\"%s\","
        "\"nodename\":\"%s\",\"cpus\":%u,\"cycles_per_sec\":%llu},"
        "\"metrics\":{\"seq\":%llu,\"ts_ns\":%llu,"
        "\"ipc_last_us\":%.2f,\"ipc_p50_us\":%.2f,\"ipc_p95_us\":%.2f,"
        "\"ipc_p99_us\":%.2f,\"ipc_max_us\":%.2f,\"ipc_jitter_us\":%.2f,"
        "\"pulse_last_us\":%.2f,\"ipc_total\":%llu,"
        "\"deadline_us\":%u,\"deadline_misses\":%llu,"
        "\"resmgr_reads\":%u,\"resmgr_devctls\":%u},"
        "\"lab\":{\"mode\":%d,\"low_base\":%d,\"low_eff\":%d,"
        "\"med_prio\":%d,\"high_prio\":%d,\"high_wait_us\":%.2f,"
        "\"pi_boosts\":%.0f,\"no_pi_p99_us\":%.2f,\"pi_p99_us\":%.2f},"
        "\"procs\":[",
        si.sysname, si.release, si.machine, si.nodename,
        si.num_cpus, (unsigned long long)si.cycles_per_sec,
        (unsigned long long)snap.seq, (unsigned long long)snap.timestamp_ns,
        snap.ipc_last_us, snap.ipc_p50_us, snap.ipc_p95_us,
        snap.ipc_p99_us, snap.ipc_max_us, snap.ipc_jitter_us,
        snap.pulse_last_us, (unsigned long long)snap.ipc_total_msgs,
        snap.deadline_us, (unsigned long long)snap.deadline_misses,
        snap.resmgr_read_calls, snap.resmgr_devctl_calls,
        snap.lab_mode, snap.low_thread_base_prio, snap.low_thread_eff_prio,
        snap.med_thread_prio, snap.high_thread_prio, snap.high_wait_us,
        snap.pi_boost_events, snap.no_pi_baseline_p99_us, snap.pi_protected_p99_us
    );

    for (int i = 0; i < nprocs && off > 0 && (size_t)off < cap - 256; ++i) {
        off += snprintf(
            buf + off, cap - (size_t)off,
            "%s{\"pid\":%d,\"tid\":%d,\"prio\":%d,\"policy\":%d,\"state\":\"%s\",\"name\":\"%s\"}",
            (i > 0 ? "," : ""),
            procs[i].pid, procs[i].tid, procs[i].priority,
            procs[i].policy, qnx_state_name(procs[i].state), procs[i].name
        );
    }

    if (off > 0 && (size_t)off < cap - 4) {
        off += snprintf(buf + off, cap - (size_t)off, "]}\n");
    }
    return (off > 0) ? (size_t)off : 0;
}

int scope_telemetry_serve(int port) {
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) {
        perror("[QNX-Scope] socket() failed");
        return -1;
    }

    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((uint16_t)port);

    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("[QNX-Scope] bind() failed");
        close(srv);
        return -1;
    }
    if (listen(srv, 4) < 0) {
        perror("[QNX-Scope] listen() failed");
        close(srv);
        return -1;
    }

    printf("[QNX-Scope] Telemetry TCP server listening on 0.0.0.0:%d\n", port);
    fflush(stdout);

    static char json_buf[8192];
    char rx_buf[256];

    while (1) {
        struct sockaddr_in cli_addr;
        socklen_t cli_len = sizeof(cli_addr);
        int cli = accept(srv, (struct sockaddr *)&cli_addr, &cli_len);
        if (cli < 0) {
            continue;
        }
        printf("[QNX-Scope] Host bridge connected from %s\n", inet_ntoa(cli_addr.sin_addr));
        fflush(stdout);

        /* Set client socket non-blocking for incoming command reads */
        int flags = fcntl(cli, F_GETFL, 0);
        if (flags >= 0) {
            fcntl(cli, F_SETFL, flags | O_NONBLOCK);
        }

        while (1) {
            /* Drain any incoming control commands */
            ssize_t r = recv(cli, rx_buf, sizeof(rx_buf) - 1, 0);
            if (r > 0) {
                rx_buf[r] = '\0';
                char *saveptr = NULL;
                char *line = strtok_r(rx_buf, "\r\n", &saveptr);
                while (line) {
                    handle_client_command(line);
                    line = strtok_r(NULL, "\r\n", &saveptr);
                }
            } else if (r == 0) {
                break;
            }

            size_t len = format_telemetry_json(json_buf, sizeof(json_buf));
            if (len > 0) {
                ssize_t w = send(cli, json_buf, len, 0);
                if (w <= 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
                    break;
                }
            }

            struct timespec ts = {0, 100000000L}; /* 10Hz telemetry frame */
            nanosleep(&ts, NULL);
        }

        printf("[QNX-Scope] Host bridge disconnected.\n");
        fflush(stdout);
        close(cli);
    }

    close(srv);
    return 0;
}
