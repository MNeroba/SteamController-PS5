/* SPDX-License-Identifier: GPL-3.0-or-later */
#if !defined(__PROSPERO__) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE
#endif

#include "runtime_startup.h"
#include "private_file.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fail(storage_status_t *status, storage_stage_t stage, int error) {
    return storage_failure(status, stage, error);
}

int runtime_workdir_prepare_with_ops(const char *path,
                                     storage_status_t *status,
                                     const runtime_startup_ops_t *ops) {
    storage_status_clear(status);
    if (!path || !path[0])
        return fail(status, STORAGE_ARGUMENT, EINVAL);
    int (*open_fn)(const char *, int, mode_t, void *) =
        ops ? ops->open_fn : NULL;
    int (*mkdir_fn)(const char *, mode_t, void *) =
        ops ? ops->mkdir_fn : NULL;
    int directory = open_fn ? open_fn(path,
        O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC, 0, ops->context)
        : open(path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (directory < 0 && errno == ENOENT) {
        int made = mkdir_fn ? mkdir_fn(path, 0700, ops->context)
                            : mkdir(path, 0700);
        if (made != 0 && errno != EEXIST)
            return fail(status, STORAGE_DIRECTORY_CREATE, errno);
        directory = open_fn ? open_fn(path,
            O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC, 0, ops->context)
            : open(path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    }
    if (directory < 0)
        return fail(status, STORAGE_DIRECTORY_OPEN, errno);

    struct stat st;
    int stat_result = ops && ops->fstat_fn
        ? ops->fstat_fn(directory, &st, ops->context)
        : fstat(directory, &st);
    if (stat_result != 0) {
        int error = errno;
        (void)(ops && ops->close_fn
            ? ops->close_fn(directory, ops->context) : close(directory));
        return fail(status, STORAGE_DIRECTORY_STAT, error);
    }
    if (!S_ISDIR(st.st_mode)) {
        (void)(ops && ops->close_fn
            ? ops->close_fn(directory, ops->context) : close(directory));
        return fail(status, STORAGE_DIRECTORY_TYPE, EINVAL);
    }
    if (st.st_uid != geteuid()) {
        (void)(ops && ops->close_fn
            ? ops->close_fn(directory, ops->context) : close(directory));
        return fail(status, STORAGE_DIRECTORY_OWNER, EACCES);
    }
    if ((st.st_mode & 07777) != 0700) {
        int chmod_result = ops && ops->fchmod_fn
            ? ops->fchmod_fn(directory, 0700, ops->context)
            : fchmod(directory, 0700);
        if (chmod_result != 0) {
            int error = errno;
            (void)(ops && ops->close_fn
                ? ops->close_fn(directory, ops->context) : close(directory));
            return fail(status, STORAGE_DIRECTORY_CHMOD, error);
        }
    }
    stat_result = ops && ops->fstat_fn
        ? ops->fstat_fn(directory, &st, ops->context)
        : fstat(directory, &st);
    if (stat_result != 0) {
        int error = errno;
        (void)(ops && ops->close_fn
            ? ops->close_fn(directory, ops->context) : close(directory));
        return fail(status, STORAGE_DIRECTORY_STAT, error);
    }
    if (!S_ISDIR(st.st_mode) || st.st_uid != geteuid() ||
        (st.st_mode & 07777) != 0700) {
        (void)(ops && ops->close_fn
            ? ops->close_fn(directory, ops->context) : close(directory));
        return fail(status, STORAGE_DIRECTORY_MODE, EACCES);
    }
    int close_result = ops && ops->close_fn
        ? ops->close_fn(directory, ops->context) : close(directory);
    if (close_result != 0)
        return fail(status, STORAGE_DIRECTORY_CLOSE, errno);
    storage_status_clear(status);
    return 0;
}

int runtime_workdir_prepare(const char *path, storage_status_t *status) {
    return runtime_workdir_prepare_with_ops(path, status, NULL);
}

static int valid_name(const char *name) {
    if (!name || !name[0] || !strcmp(name, ".") || !strcmp(name, "..") ||
        strlen(name) > 127)
        return 0;
    return strchr(name, '/') == NULL;
}

static int op_openat(const runtime_startup_ops_t *ops, int dirfd,
                     const char *path, int flags, mode_t mode) {
    return ops && ops->openat_fn
        ? ops->openat_fn(dirfd, path, flags, mode, ops->context)
        : openat(dirfd, path, flags, mode);
}
static int op_fstat(const runtime_startup_ops_t *ops, int fd, struct stat *st) {
    return ops && ops->fstat_fn ? ops->fstat_fn(fd, st, ops->context)
                                : fstat(fd, st);
}
static int op_fstatat(const runtime_startup_ops_t *ops, int dirfd,
                      const char *path, struct stat *st, int flags) {
    return ops && ops->fstatat_fn
        ? ops->fstatat_fn(dirfd, path, st, flags, ops->context)
        : fstatat(dirfd, path, st, flags);
}
static int op_fchmod(const runtime_startup_ops_t *ops, int fd, mode_t mode) {
    return ops && ops->fchmod_fn ? ops->fchmod_fn(fd, mode, ops->context)
                                 : fchmod(fd, mode);
}
static int op_renameat(const runtime_startup_ops_t *ops, int oldfd,
                       const char *oldpath, int newfd, const char *newpath) {
    return ops && ops->renameat_fn
        ? ops->renameat_fn(oldfd, oldpath, newfd, newpath, ops->context)
        : renameat(oldfd, oldpath, newfd, newpath);
}
static int op_fsync(const runtime_startup_ops_t *ops, int fd) {
    return ops && ops->fsync_fn ? ops->fsync_fn(fd, ops->context) : fsync(fd);
}
static int op_close(const runtime_startup_ops_t *ops, int fd) {
    return ops && ops->close_fn ? ops->close_fn(fd, ops->context)
                                : close(fd);
}
static ssize_t op_write(const runtime_startup_ops_t *ops, int fd,
                        const void *data, size_t length) {
    return ops && ops->write_fn
        ? ops->write_fn(fd, data, length, ops->context)
        : write(fd, data, length);
}

/* Open without following links and compare the opened inode with the current
 * directory entry before using it. The private directory prevents other
 * users from racing the subsequent rename. */
static int validate_existing_log(int directory, const char *name,
                                 storage_status_t *status,
                                 const runtime_startup_ops_t *ops) {
    int fd = op_openat(ops, directory, name,
                       O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC, 0);
    if (fd < 0) {
        if (errno == ENOENT) return 0;
        return fail(status, STORAGE_LOG_OPEN, errno);
    }
    struct stat opened, named;
    if (op_fstat(ops, fd, &opened) != 0) {
        int error = errno;
        (void)op_close(ops, fd);
        return fail(status, STORAGE_LOG_STAT, error);
    }
    if (!S_ISREG(opened.st_mode)) {
        (void)op_close(ops, fd);
        return fail(status, STORAGE_LOG_TYPE, EINVAL);
    }
    if (opened.st_uid != geteuid()) {
        (void)op_close(ops, fd);
        return fail(status, STORAGE_LOG_OWNER, EACCES);
    }
    if (opened.st_nlink != 1) {
        (void)op_close(ops, fd);
        return fail(status, STORAGE_LOG_LINKS, EMLINK);
    }
    if (op_fstatat(ops, directory, name, &named, AT_SYMLINK_NOFOLLOW) != 0) {
        int error = errno;
        (void)op_close(ops, fd);
        return fail(status, STORAGE_LOG_STAT, error);
    }
    if (named.st_dev != opened.st_dev || named.st_ino != opened.st_ino) {
        (void)op_close(ops, fd);
        return fail(status, STORAGE_LOG_STAT, EAGAIN);
    }
    if ((opened.st_mode & 0777) != 0600 &&
        op_fchmod(ops, fd, 0600) != 0) {
        int error = errno;
        (void)op_close(ops, fd);
        return fail(status, STORAGE_LOG_MODE, error);
    }
    if (op_close(ops, fd) != 0)
        return fail(status, STORAGE_LOG_CLOSE, errno);
    return 0;
}

int runtime_log_open_after_lock_with_ops(const char *directory, int pid_lock_fd,
                                         const char *active_name,
                                         const char *previous_name,
                                         storage_status_t *status,
                                         const runtime_startup_ops_t *ops) {
    storage_status_clear(status);
    if (!directory || !directory[0] || pid_lock_fd < 0 ||
        !valid_name(active_name) || !valid_name(previous_name) ||
        !strcmp(active_name, previous_name))
        return fail(status, STORAGE_LOG_ARGUMENT,
                    pid_lock_fd < 0 ? EPERM : EINVAL);

    int dirfd = private_directory_open_existing_report(directory, status);
    if (dirfd < 0) return -1;
    if (validate_existing_log(dirfd, active_name, status, ops) != 0 ||
        validate_existing_log(dirfd, previous_name, status, ops) != 0) {
        int error = errno;
        (void)op_close(ops, dirfd);
        errno = error;
        return -1;
    }

    struct stat current;
    int has_current = op_fstatat(ops, dirfd, active_name, &current,
                                 AT_SYMLINK_NOFOLLOW) == 0;
    if (!has_current && errno != ENOENT) {
        int error = errno;
        (void)op_close(ops, dirfd);
        return fail(status, STORAGE_LOG_STAT, error);
    }
    if (has_current && op_renameat(ops, dirfd, active_name, dirfd,
                                   previous_name) != 0) {
        int error = errno;
        (void)op_close(ops, dirfd);
        return fail(status, STORAGE_LOG_ROTATE, error);
    }

    int fd = op_openat(ops, dirfd, active_name,
                       O_WRONLY | O_CREAT | O_EXCL | O_APPEND | O_NOFOLLOW |
                       O_NONBLOCK | O_CLOEXEC, 0600);
    if (fd < 0) {
        int error = errno;
        (void)op_close(ops, dirfd);
        return fail(status, STORAGE_LOG_CREATE, error);
    }
    struct stat created;
    if (op_fstat(ops, fd, &created) != 0) {
        int error = errno;
        (void)op_close(ops, fd);
        (void)op_close(ops, dirfd);
        return fail(status, STORAGE_LOG_STAT, error);
    }
    if (!S_ISREG(created.st_mode)) {
        (void)op_close(ops, fd);
        (void)op_close(ops, dirfd);
        return fail(status, STORAGE_LOG_TYPE, EINVAL);
    }
    if (created.st_uid != geteuid()) {
        (void)op_close(ops, fd);
        (void)op_close(ops, dirfd);
        return fail(status, STORAGE_LOG_OWNER, EACCES);
    }
    if (created.st_nlink != 1) {
        (void)op_close(ops, fd);
        (void)op_close(ops, dirfd);
        return fail(status, STORAGE_LOG_LINKS, EMLINK);
    }
    if (op_fchmod(ops, fd, 0600) != 0) {
        int error = errno;
        (void)op_close(ops, fd);
        (void)op_close(ops, dirfd);
        return fail(status, STORAGE_LOG_CHMOD, error);
    }
    if (op_fsync(ops, dirfd) != 0) {
        int error = errno;
        (void)op_close(ops, fd);
        (void)op_close(ops, dirfd);
        return fail(status, STORAGE_LOG_SYNC, error);
    }
    if (op_close(ops, dirfd) != 0) {
        int error = errno;
        (void)op_close(ops, fd);
        return fail(status, STORAGE_LOG_CLOSE, error);
    }
    storage_status_clear(status);
    return fd;
}

int runtime_log_open_after_lock(const char *directory, int pid_lock_fd,
                                const char *active_name,
                                const char *previous_name,
                                storage_status_t *status) {
    return runtime_log_open_after_lock_with_ops(directory, pid_lock_fd,
                                                active_name, previous_name,
                                                status, NULL);
}

int runtime_log_write_with_ops(int fd, const void *data, size_t length,
                               storage_status_t *status,
                               const runtime_startup_ops_t *ops) {
    storage_status_clear(status);
    if (fd < 0 || (!data && length))
        return fail(status, STORAGE_LOG_ARGUMENT, EINVAL);
    size_t written = 0;
    while (written < length) {
        ssize_t result = op_write(ops, fd, (const char *)data + written,
                                  length - written);
        if (result < 0) {
            if (errno == EINTR) continue;
            return fail(status, STORAGE_LOG_WRITE, errno);
        }
        if (result == 0) return fail(status, STORAGE_LOG_WRITE, EIO);
        written += (size_t)result;
    }
    storage_status_clear(status);
    return 0;
}

int runtime_log_write(int fd, const void *data, size_t length,
                      storage_status_t *status) {
    return runtime_log_write_with_ops(fd, data, length, status, NULL);
}

void runtime_startup_format_error(char *output, size_t capacity,
                                  const char *stage, int error) {
    if (!output || !capacity) return;
    if (!stage || !stage[0]) stage = "unknown";
    const char *description = error ? strerror(error) : "no errno set";
    (void)snprintf(output, capacity,
                   "[GC] startup failure: stage=%s errno=%d (%s)\n",
                   stage, error, description ? description : "unknown error");
    output[capacity - 1] = '\0';
}
