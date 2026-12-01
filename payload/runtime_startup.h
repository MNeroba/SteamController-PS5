/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef RUNTIME_STARTUP_H
#define RUNTIME_STARTUP_H

#include <stddef.h>
#include <sys/stat.h>
#include <sys/types.h>
#include "storage_status.h"

/* Small filesystem seam used by the production logger and deterministic
 * fault-injection tests. A NULL table selects POSIX operations. */
typedef struct {
    int (*open_fn)(const char *, int, mode_t, void *);
    int (*mkdir_fn)(const char *, mode_t, void *);
    int (*openat_fn)(int, const char *, int, mode_t, void *);
    int (*fstat_fn)(int, struct stat *, void *);
    int (*fstatat_fn)(int, const char *, struct stat *, int, void *);
    int (*fchmod_fn)(int, mode_t, void *);
    int (*renameat_fn)(int, const char *, int, const char *, void *);
    int (*fsync_fn)(int, void *);
    int (*close_fn)(int, void *);
    ssize_t (*write_fn)(int, const void *, size_t, void *);
    void *context;
} runtime_startup_ops_t;

/* Create the work directory when absent, then validate ownership and mode.
 * Returns 0 on success and records only a fixed stage plus errno on failure. */
int runtime_workdir_prepare(const char *path, storage_status_t *status);
int runtime_workdir_prepare_with_ops(const char *path, storage_status_t *status,
                                     const runtime_startup_ops_t *ops);

/* Rotate the previous run's log and create a fresh append-only log. The caller
 * must pass the PID-lock descriptor acquired for this process. */
int runtime_log_open_after_lock(const char *directory, int pid_lock_fd,
                                const char *active_name,
                                const char *previous_name,
                                storage_status_t *status);
int runtime_log_open_after_lock_with_ops(const char *directory, int pid_lock_fd,
                                         const char *active_name,
                                         const char *previous_name,
                                         storage_status_t *status,
                                         const runtime_startup_ops_t *ops);
int runtime_log_write(int fd, const void *data, size_t length,
                      storage_status_t *status);
int runtime_log_write_with_ops(int fd, const void *data, size_t length,
                               storage_status_t *status,
                               const runtime_startup_ops_t *ops);

/* Build a bounded, privacy-safe early-startup kernel-log line. */
void runtime_startup_format_error(char *output, size_t capacity,
                                  const char *stage, int error);

#endif
