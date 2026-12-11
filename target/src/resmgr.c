#include "qnx_scope_protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>

#ifdef __QNX__
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/resmgr.h>

static resmgr_connect_funcs_t g_connect_funcs;
static resmgr_io_funcs_t      g_io_funcs;
static iofunc_attr_t          g_attr;
static dispatch_t            *g_dpp = NULL;

static int io_read_handler(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb) {
    int status;
    if ((status = iofunc_read_verify(ctp, msg, ocb, NULL)) != EOK) {
        return status;
    }
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) {
        return ENOSYS;
    }

    scope_state_inc_resmgr_read();
    scope_snapshot_t snap;
    scope_state_get_snapshot(&snap);

    char buf[1024];
    int len = snprintf(
        buf, sizeof(buf),
        "QNX-Scope v%s (/dev/qnxscope)\n"
        "seq=%llu ipc_p50_us=%.2f ipc_p95_us=%.2f ipc_p99_us=%.2f ipc_max_us=%.2f jitter_us=%.2f\n"
        "pulse_us=%.2f total_msgs=%llu deadline_us=%u misses=%llu\n"
        "lab_mode=%d low_prio=%d->%d high_wait_us=%.2f pi_boosts=%.0f\n",
        QNX_SCOPE_VERSION,
        (unsigned long long)snap.seq,
        snap.ipc_p50_us, snap.ipc_p95_us, snap.ipc_p99_us, snap.ipc_max_us, snap.ipc_jitter_us,
        snap.pulse_last_us, (unsigned long long)snap.ipc_total_msgs,
        snap.deadline_us, (unsigned long long)snap.deadline_misses,
        snap.lab_mode, snap.low_thread_base_prio, snap.low_thread_eff_prio,
        snap.high_wait_us, snap.pi_boost_events
    );

    if (ocb->offset >= len) {
        _IO_SET_READ_NBYTES(ctp, 0);
        return _RESMGR_NPARTS(0);
    }

    size_t nleft = (size_t)(len - ocb->offset);
    size_t nbytes = msg->i.nbytes < nleft ? msg->i.nbytes : nleft;

    SETIOV(ctp->iov, buf + ocb->offset, nbytes);
    _IO_SET_READ_NBYTES(ctp, (int)nbytes);
    ocb->offset += (off_t)nbytes;

    if (nbytes > 0) {
        ocb->attr->flags |= IOFUNC_ATTR_ATIME;
    }
    return _RESMGR_NPARTS(1);
}

static int io_write_handler(resmgr_context_t *ctp, io_write_t *msg, RESMGR_OCB_T *ocb) {
    int status;
    if ((status = iofunc_write_verify(ctp, msg, ocb, NULL)) != EOK) {
        return status;
    }
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) {
        return ENOSYS;
    }

    char buf[128];
    size_t nbytes = msg->i.nbytes < (sizeof(buf) - 1) ? msg->i.nbytes : (sizeof(buf) - 1);
    if (resmgr_msgread(ctp, buf, nbytes, sizeof(msg->i)) < 0) {
        return errno;
    }
    buf[nbytes] = '\0';

    scope_lab_cmd_t cmd;
    scope_state_get_lab_cmd(&cmd);

    if (strncmp(buf, "reset", 5) == 0) {
        scope_state_reset_stats();
    } else if (strncmp(buf, "mode=", 5) == 0) {
        cmd.mode = atoi(buf + 5);
        scope_state_set_lab_cmd(&cmd);
    } else if (strncmp(buf, "load=", 5) == 0) {
        cmd.cpu_load_us = (uint32_t)atoi(buf + 5);
        scope_state_set_lab_cmd(&cmd);
    } else if (strncmp(buf, "deadline=", 9) == 0) {
        cmd.deadline_us = (uint32_t)atoi(buf + 9);
        scope_state_set_lab_cmd(&cmd);
    }

    _IO_SET_WRITE_NBYTES(ctp, (int)msg->i.nbytes);
    ocb->attr->flags |= IOFUNC_ATTR_MTIME | IOFUNC_ATTR_CTIME;
    return _RESMGR_NPARTS(0);
}

static int io_devctl_handler(resmgr_context_t *ctp, io_devctl_t *msg, RESMGR_OCB_T *ocb) {
    int sts;
    if ((sts = iofunc_devctl_default(ctp, msg, ocb)) != _RESMGR_DEFAULT) {
        return sts;
    }

    scope_state_inc_resmgr_devctl();
    void *rx_data = _DEVCTL_DATA(msg->i);
    int nbytes = 0;

    switch (msg->i.dcmd) {
        case DCMD_SCOPE_GET_METRICS: {
            scope_snapshot_t *out = (scope_snapshot_t *)rx_data;
            scope_state_get_snapshot(out);
            nbytes = (int)sizeof(scope_snapshot_t);
            break;
        }
        case DCMD_SCOPE_SET_LAB_MODE: {
            const scope_lab_cmd_t *in = (const scope_lab_cmd_t *)rx_data;
            scope_state_set_lab_cmd(in);
            break;
        }
        case DCMD_SCOPE_RESET_STATS: {
            scope_state_reset_stats();
            break;
        }
        default:
            return ENOSYS;
    }

    memset(&msg->o, 0, sizeof(msg->o));
    msg->o.nbytes = nbytes;
    SETIOV(ctp->iov, &msg->o, sizeof(msg->o) + (size_t)nbytes);
    return _RESMGR_NPARTS(1);
}

static void *resmgr_thread_fn(void *arg) {
    (void)arg;
    dispatch_context_t *ctp = dispatch_context_alloc(g_dpp);
    if (!ctp) {
        return NULL;
    }
    while (1) {
        if ((ctp = dispatch_block(ctp)) == NULL) {
            break;
        }
        dispatch_handler(ctp);
    }
    return NULL;
}

int scope_resmgr_start(void) {
    resmgr_attr_t rattr;
    g_dpp = dispatch_create();
    if (!g_dpp) {
        return -1;
    }

    memset(&rattr, 0, sizeof(rattr));
    rattr.nparts_max = 1;
    rattr.msg_max_size = 2048;

    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &g_connect_funcs,
                     _RESMGR_IO_NFUNCS, &g_io_funcs);
    g_io_funcs.read = io_read_handler;
    g_io_funcs.write = io_write_handler;
    g_io_funcs.devctl = io_devctl_handler;

    iofunc_attr_init(&g_attr, S_IFNAM | 0666, 0, 0);

    int id = resmgr_attach(g_dpp, &rattr, QNX_SCOPE_DEV_PATH, _FTYPE_ANY,
                           0, &g_connect_funcs, &g_io_funcs, &g_attr);
    if (id == -1) {
        return -1;
    }

    pthread_t tid;
    if (pthread_create(&tid, NULL, resmgr_thread_fn, NULL) != 0) {
        return -1;
    }
    pthread_detach(tid);
    printf("[QNX-Scope] Attached QNX Resource Manager at %s\n", QNX_SCOPE_DEV_PATH);
    return 0;
}

#else
int scope_resmgr_start(void) {
    return 0;
}
#endif
