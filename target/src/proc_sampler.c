#include "qnx_scope_protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <ctype.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>

#ifdef __QNX__
#include <sys/procfs.h>
#include <devctl.h>
#include <sys/debug.h>

int scope_proc_sample(scope_proc_entry_t *entries, size_t max_entries) {
    DIR *dir = opendir("/proc");
    if (!dir) {
        return 0;
    }

    size_t count = 0;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL && count < max_entries) {
        if (!isdigit((unsigned char)de->d_name[0])) {
            continue;
        }
        int pid = atoi(de->d_name);
        if (pid <= 0) {
            continue;
        }

        char as_path[64];
        snprintf(as_path, sizeof(as_path), "/proc/%d/as", pid);
        int fd = open(as_path, O_RDONLY);
        if (fd < 0) {
            continue;
        }

        procfs_info pinfo;
        memset(&pinfo, 0, sizeof(pinfo));
        if (devctl(fd, DCMD_PROC_INFO, &pinfo, sizeof(pinfo), NULL) != EOK) {
            close(fd);
            continue;
        }

        /* Read process executable name via /proc/<pid>/exefile */
        char exe_name[48] = "proc";
        char exe_path[64];
        snprintf(exe_path, sizeof(exe_path), "/proc/%d/exefile", pid);
        int efd = open(exe_path, O_RDONLY);
        if (efd >= 0) {
            char raw[256];
            ssize_t r = read(efd, raw, sizeof(raw) - 1);
            if (r > 0) {
                raw[r] = '\0';
                char *slash = strrchr(raw, '/');
                const char *base = slash ? (slash + 1) : raw;
                snprintf(exe_name, sizeof(exe_name), "%.47s", base);
                /* Strip trailing newline if any */
                for (char *p = exe_name; *p; ++p) {
                    if (*p == '\n' || *p == '\r') *p = '\0';
                }
            }
            close(efd);
        }

        procfs_status tstatus;
        memset(&tstatus, 0, sizeof(tstatus));
        tstatus.tid = 1;
        if (devctl(fd, DCMD_PROC_TIDSTATUS, &tstatus, sizeof(tstatus), NULL) == EOK) {
            scope_proc_entry_t *e = &entries[count++];
            memset(e, 0, sizeof(*e));
            e->pid = pid;
            e->tid = (int32_t)tstatus.tid;
            e->priority = (int32_t)tstatus.priority;
            e->policy = (int32_t)tstatus.policy;
            e->state = (int32_t)tstatus.state;
            e->sutime_ns = tstatus.sutime;
            snprintf(e->name, sizeof(e->name), "%s", exe_name);
        }

        close(fd);
    }

    closedir(dir);
    return (int)count;
}

#else
int scope_proc_sample(scope_proc_entry_t *entries, size_t max_entries) {
    (void)entries;
    (void)max_entries;
    return 0;
}
#endif
