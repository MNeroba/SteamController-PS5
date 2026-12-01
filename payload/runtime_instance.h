/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef RUNTIME_INSTANCE_H
#define RUNTIME_INSTANCE_H

#include <sys/stat.h>
#include <sys/types.h>
#include "storage_status.h"

/* Small POSIX seam used by the production lock path and fault-injection tests. */
typedef struct {
    int (*open_fn)(const char *, int, mode_t, void *);
    int (*fstat_fn)(int, struct stat *, void *);
    int (*flock_fn)(int, int, void *);
    int (*fchmod_fn)(int, mode_t, void *);
    off_t (*lseek_fn)(int, off_t, int, void *);
    ssize_t (*read_fn)(int, void *, size_t, void *);
    int (*kill_fn)(pid_t, int, void *);
    int (*ftruncate_fn)(int, off_t, void *);
    ssize_t (*write_fn)(int, const void *, size_t, void *);
    int (*close_fn)(int, void *);
    void *context;
} runtime_instance_ops_t;

/* Acquire and retain an exclusive lock on the runtime PID file. A recorded
 * live PID is never signaled; acquisition fails with EEXIST. On success,
 * release removes the path only when it still names this process's file. */
int runtime_instance_acquire(const char *path, int *out_fd);
/* Diagnostic variant used during startup; the compatibility wrapper above
 * retains the historical errno-only contract. */
int runtime_instance_acquire_report(const char *path, int *out_fd,
                                    storage_status_t *status);
int runtime_instance_acquire_report_with_ops(
    const char *path, int *out_fd, storage_status_t *status,
    const runtime_instance_ops_t *ops);
int runtime_instance_release(const char *path, int fd);

#endif
