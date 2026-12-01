#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE 1
#endif
#include "runtime_startup.h"
#include "runtime_instance.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static int checks;
static int failures;
#define CHECK(condition) do { \
    ++checks; \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s (errno=%d)\n", \
                __FILE__, __LINE__, #condition, errno); \
        ++failures; \
    } \
} while (0)

typedef enum {
    FAULT_NONE, FAULT_OPEN_EXISTING, FAULT_OPEN_CREATE, FAULT_FSTAT,
    FAULT_FSTATAT, FAULT_TYPE, FAULT_OWNER, FAULT_LINKS, FAULT_MODE,
    FAULT_ROTATE, FAULT_CHMOD, FAULT_SYNC, FAULT_CLOSE, FAULT_WRITE,
    FAULT_WRITE_ZERO, FAULT_WRITE_RETRY, FAULT_DIRECTORY_OPEN,
    FAULT_DIRECTORY_REOPEN, FAULT_DIRECTORY_CREATE, FAULT_DIRECTORY_STAT,
    FAULT_DIRECTORY_TYPE, FAULT_DIRECTORY_OWNER, FAULT_DIRECTORY_CHMOD,
    FAULT_DIRECTORY_MODE, FAULT_DIRECTORY_CLOSE
} fault_kind_t;
typedef struct {
    fault_kind_t kind;
    int fired;
    int write_calls;
    int open_calls;
} fault_state_t;

static int fault_open(const char *path,int flags,mode_t mode,void *context) {
    fault_state_t *state=context;
    state->open_calls++;
    if(!state->fired&&state->kind==FAULT_DIRECTORY_OPEN&&state->open_calls==1) {
        state->fired=1;errno=EACCES;return -1;
    }
    if(!state->fired&&state->kind==FAULT_DIRECTORY_REOPEN&&state->open_calls==2) {
        state->fired=1;errno=EIO;return -1;
    }
    return open(path,flags,mode);
}
static int fault_mkdir(const char *path,mode_t mode,void *context) {
    fault_state_t *state=context;
    if(!state->fired&&state->kind==FAULT_DIRECTORY_CREATE) {
        state->fired=1;errno=ENOSPC;return -1;
    }
    return mkdir(path,mode);
}

static int fault_openat(int dirfd,const char *path,int flags,mode_t mode,void *context) {
    fault_state_t *state=context;
    if(!state->fired&&state->kind==FAULT_OPEN_EXISTING&&
       !(flags&O_CREAT)&&!strcmp(path,"gc_status.log")) {
        state->fired=1;errno=EACCES;return -1;
    }
    if(!state->fired&&state->kind==FAULT_OPEN_CREATE&&(flags&O_CREAT)) {
        state->fired=1;errno=ENOSPC;return -1;
    }
    return openat(dirfd,path,flags,mode);
}
static int fault_fstat(int fd,struct stat *st,void *context) {
    fault_state_t *state=context;
    if(!state->fired&&(state->kind==FAULT_FSTAT||
                       state->kind==FAULT_DIRECTORY_STAT)) {
        state->fired=1;errno=EIO;return -1;
    }
    int result=fstat(fd,st);
    if(result==0&&!state->fired&&(state->kind==FAULT_TYPE||
                                  state->kind==FAULT_DIRECTORY_TYPE)) {
        state->fired=1;
        st->st_mode=(st->st_mode&07777)|
            (state->kind==FAULT_DIRECTORY_TYPE?S_IFREG:S_IFDIR);
    } else if(result==0&&!state->fired&&(state->kind==FAULT_OWNER||
                                         state->kind==FAULT_DIRECTORY_OWNER)) {
        state->fired=1;st->st_uid=(uid_t)(geteuid()+1);
    } else if(result==0&&!state->fired&&state->kind==FAULT_LINKS) {
        state->fired=1;st->st_nlink=2;
    }
    return result;
}
static int fault_fstatat(int dirfd,const char *path,struct stat *st,int flags,void *context) {
    fault_state_t *state=context;
    if(!state->fired&&state->kind==FAULT_FSTATAT) {
        state->fired=1;errno=EIO;return -1;
    }
    return fstatat(dirfd,path,st,flags);
}
static int fault_fchmod(int fd,mode_t mode,void *context) {
    fault_state_t *state=context;
    if(!state->fired&&state->kind==FAULT_DIRECTORY_CHMOD) {
        state->fired=1;errno=EPERM;return -1;
    }
    if(!state->fired&&state->kind==FAULT_DIRECTORY_MODE) {
        state->fired=1;return 0;
    }
    if(!state->fired&&(state->kind==FAULT_MODE||state->kind==FAULT_CHMOD)) {
        state->fired=1;errno=EPERM;return -1;
    }
    return fchmod(fd,mode);
}
static int fault_renameat(int oldfd,const char *oldpath,int newfd,
                          const char *newpath,void *context) {
    fault_state_t *state=context;
    if(!state->fired&&state->kind==FAULT_ROTATE) {
        state->fired=1;errno=EIO;return -1;
    }
    return renameat(oldfd,oldpath,newfd,newpath);
}
static int fault_fsync(int fd,void *context) {
    fault_state_t *state=context;
    if(!state->fired&&state->kind==FAULT_SYNC) {
        state->fired=1;errno=ENOSPC;return -1;
    }
    return fsync(fd);
}
static int fault_close(int fd,void *context) {
    fault_state_t *state=context;
    int result=close(fd);
    if(!state->fired&&(state->kind==FAULT_CLOSE||
                       state->kind==FAULT_DIRECTORY_CLOSE)) {
        state->fired=1;errno=EIO;return -1;
    }
    return result;
}
static ssize_t fault_write(int fd,const void *data,size_t length,void *context) {
    fault_state_t *state=context;
    state->write_calls++;
    if(state->kind==FAULT_WRITE) { errno=EIO;return -1; }
    if(state->kind==FAULT_WRITE_ZERO) return 0;
    if(state->kind==FAULT_WRITE_RETRY) {
        if(state->write_calls==1) { errno=EINTR;return -1; }
        if(state->write_calls==2&&length>2)length=2;
    }
    return write(fd,data,length);
}

static runtime_startup_ops_t injected_ops(fault_state_t *state) {
    runtime_startup_ops_t ops={
        .open_fn=fault_open,.mkdir_fn=fault_mkdir,
        .openat_fn=fault_openat,.fstat_fn=fault_fstat,
        .fstatat_fn=fault_fstatat,.fchmod_fn=fault_fchmod,
        .renameat_fn=fault_renameat,.fsync_fn=fault_fsync,
        .close_fn=fault_close,.write_fn=fault_write,.context=state
    };
    return ops;
}

static void workdir_fault_case(fault_kind_t kind,storage_stage_t expected,
                               int precreate_relaxed) {
    char root[]="/tmp/steam-controller-dirfault-XXXXXX";
    CHECK(mkdtemp(root)!=NULL);
    char directory[256];snprintf(directory,sizeof(directory),"%s/ghostpad",root);
    if(precreate_relaxed) {
        CHECK(mkdir(directory,0755)==0);
    }
    fault_state_t state={.kind=kind};
    runtime_startup_ops_t ops=injected_ops(&state);
    storage_status_t status;
    CHECK(runtime_workdir_prepare_with_ops(directory,&status,&ops)==-1);
    CHECK(status.stage==expected&&status.error!=0&&state.fired);
    if(access(directory,F_OK)==0)CHECK(rmdir(directory)==0);
    CHECK(rmdir(root)==0);
}

static void test_workdir_operation_faults_are_staged(void) {
    workdir_fault_case(FAULT_DIRECTORY_OPEN,STORAGE_DIRECTORY_OPEN,0);
    workdir_fault_case(FAULT_DIRECTORY_CREATE,STORAGE_DIRECTORY_CREATE,0);
    workdir_fault_case(FAULT_DIRECTORY_REOPEN,STORAGE_DIRECTORY_OPEN,0);
    workdir_fault_case(FAULT_DIRECTORY_STAT,STORAGE_DIRECTORY_STAT,0);
    workdir_fault_case(FAULT_DIRECTORY_TYPE,STORAGE_DIRECTORY_TYPE,0);
    workdir_fault_case(FAULT_DIRECTORY_OWNER,STORAGE_DIRECTORY_OWNER,0);
    workdir_fault_case(FAULT_DIRECTORY_CHMOD,STORAGE_DIRECTORY_CHMOD,1);
    workdir_fault_case(FAULT_DIRECTORY_MODE,STORAGE_DIRECTORY_MODE,1);
    workdir_fault_case(FAULT_DIRECTORY_CLOSE,STORAGE_DIRECTORY_CLOSE,0);
}

static int write_text(const char *path, const char *text) {
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return -1;
    size_t length = strlen(text), offset = 0;
    while (offset < length) {
        ssize_t written = write(fd, text + offset, length - offset);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) { close(fd); return -1; }
        offset += (size_t)written;
    }
    return close(fd);
}

static int read_text(const char *path, char *buffer, size_t capacity) {
    if (!capacity) return -1;
    int fd = open(path, O_RDONLY | O_NOFOLLOW);
    if (fd < 0) return -1;
    ssize_t length = read(fd, buffer, capacity - 1);
    int saved = errno;
    if (close(fd) != 0 && length >= 0) return -1;
    errno = saved;
    if (length < 0) return -1;
    buffer[length] = '\0';
    return (int)length;
}

static void test_first_run_repeat_crash_and_rotation(const char *root) {
    char directory[256], pid_path[320], active[320], previous[340];
    snprintf(directory, sizeof(directory), "%s/ghostpad", root);
    snprintf(pid_path, sizeof(pid_path), "%s/gc_main.pid", directory);
    snprintf(active, sizeof(active), "%s/gc_status.log", directory);
    snprintf(previous, sizeof(previous), "%s.prev", active);
    storage_status_t status;
    struct stat st;

    CHECK(access(directory, F_OK) == -1 && errno == ENOENT);
    CHECK(runtime_workdir_prepare(directory, &status) == 0);
    CHECK(status.stage == STORAGE_OK && status.error == 0);
    CHECK(stat(directory, &st) == 0 && S_ISDIR(st.st_mode));
    CHECK(st.st_uid == geteuid() && (st.st_mode & 07777) == 0700);

    int lock_fd = -1;
    CHECK(runtime_instance_acquire(pid_path, &lock_fd) == 0 && lock_fd >= 0);
    int log_fd = runtime_log_open_after_lock(directory, lock_fd, "gc_status.log",
                                             "gc_status.log.prev", &status);
    CHECK(log_fd >= 0 && status.stage == STORAGE_OK);
    CHECK(write(log_fd, "first run\n", 10) == 10);
    CHECK(fstat(log_fd, &st) == 0 && S_ISREG(st.st_mode) &&
          (st.st_mode & 0777) == 0600);

    /* A duplicate process must fail at the lock and leave the active log and
     * previous-run file untouched; the source contract checks it cannot call
     * the logger after this failed acquisition. */
    char before[128], after[128];
    int duplicate_fd = -1;
    errno = 0;
    CHECK(runtime_instance_acquire(pid_path, &duplicate_fd) == -1 && errno != 0);
    CHECK(duplicate_fd == -1 && access(previous, F_OK) == -1 && errno == ENOENT);
    CHECK(read_text(active, before, sizeof(before)) == 10);
    CHECK(strcmp(before, "first run\n") == 0);
    CHECK(close(log_fd) == 0);
    CHECK(runtime_instance_release(pid_path, lock_fd) == 0);

    /* A clean later launch rotates exactly once after acquiring the lock. */
    CHECK(runtime_instance_acquire(pid_path, &lock_fd) == 0);
    log_fd = runtime_log_open_after_lock(directory, lock_fd, "gc_status.log",
                                         "gc_status.log.prev", &status);
    CHECK(log_fd >= 0 && status.stage == STORAGE_OK);
    CHECK(read_text(previous, after, sizeof(after)) == 10);
    CHECK(strcmp(after, "first run\n") == 0);
    CHECK(read_text(active, after, sizeof(after)) == 0 && after[0] == '\0');
    CHECK(close(log_fd) == 0);
    CHECK(runtime_instance_release(pid_path, lock_fd) == 0);

    /* A process that exits without releasing its PID file leaves a stale PID;
     * the next owner recovers it and the crash log becomes .prev. */
    pid_t child = fork();
    CHECK(child >= 0);
    if (child == 0) {
        storage_status_t child_status;
        int child_lock = -1;
        int child_log = -1;
        int ok = runtime_workdir_prepare(directory, &child_status) == 0 &&
                 runtime_instance_acquire(pid_path, &child_lock) == 0;
        if (ok) child_log = runtime_log_open_after_lock(
            directory, child_lock, "gc_status.log", "gc_status.log.prev",
            &child_status);
        if (!ok || child_log < 0 || write(child_log, "crash run\n", 10) != 10)
            _exit(2);
        _exit(0); /* Deliberately skip orderly logger/PID cleanup. */
    }
    int child_status = 0;
    CHECK(waitpid(child, &child_status, 0) == child && WIFEXITED(child_status) &&
          WEXITSTATUS(child_status) == 0);
    CHECK(runtime_workdir_prepare(directory, &status) == 0);
    CHECK(runtime_instance_acquire(pid_path, &lock_fd) == 0);
    log_fd = runtime_log_open_after_lock(directory, lock_fd, "gc_status.log",
                                         "gc_status.log.prev", &status);
    CHECK(log_fd >= 0 && status.stage == STORAGE_OK);
    CHECK(read_text(previous, after, sizeof(after)) == 10);
    CHECK(strcmp(after, "crash run\n") == 0);
    CHECK(close(log_fd) == 0);
    CHECK(runtime_instance_release(pid_path, lock_fd) == 0);
}

static void test_unavailable_workdir_is_reportable(const char *root) {
    char blocker[256], unavailable[320], output[256];
    snprintf(blocker, sizeof(blocker), "%s/not-a-directory", root);
    snprintf(unavailable, sizeof(unavailable), "%s/ghostpad", blocker);
    CHECK(write_text(blocker, "x") == 0);
    storage_status_t status;
    errno = 0;
    CHECK(runtime_workdir_prepare(unavailable, &status) == -1);
    CHECK(status.stage == STORAGE_DIRECTORY_OPEN && status.error == ENOTDIR);
    runtime_startup_format_error(output, sizeof(output), "workdir", status.error);
    CHECK(strstr(output, "stage=workdir") != NULL);
    char expected_errno[32];
    snprintf(expected_errno, sizeof(expected_errno), "errno=%d", ENOTDIR);
    CHECK(strstr(output, expected_errno) != NULL);
    CHECK(strstr(output, strerror(ENOTDIR)) != NULL);
    CHECK(unlink(blocker) == 0);
}

static void test_symlink_workdir_and_log_are_rejected(const char *root) {
    char target[256], directory[256], pid_path[320], active[320], previous[340];
    snprintf(target, sizeof(target), "%s/target-dir", root);
    snprintf(directory, sizeof(directory), "%s/ghostpad-link", root);
    snprintf(pid_path, sizeof(pid_path), "%s/gc_main.pid", directory);
    snprintf(active, sizeof(active), "%s/gc_status.log", directory);
    snprintf(previous, sizeof(previous), "%s.prev", active);
    CHECK(mkdir(target, 0700) == 0);
    CHECK(symlink(target, directory) == 0);
    storage_status_t status;
    CHECK(runtime_workdir_prepare(directory, &status) == -1);
    CHECK(status.stage == STORAGE_DIRECTORY_OPEN &&
          (status.error == ELOOP || status.error == ENOTDIR));
    CHECK(unlink(directory) == 0);
    CHECK(rmdir(target) == 0);

    snprintf(directory, sizeof(directory), "%s/ghostpad", root);
    snprintf(pid_path, sizeof(pid_path), "%s/gc_main.pid", directory);
    snprintf(active, sizeof(active), "%s/gc_status.log", directory);
    snprintf(previous, sizeof(previous), "%s.prev", active);
    CHECK(unlink(previous) == 0);
    CHECK(symlink("/etc/passwd", previous) == 0);
    int lock_fd = -1;
    CHECK(runtime_instance_acquire(pid_path, &lock_fd) == 0);
    errno = 0;
    CHECK(runtime_log_open_after_lock(directory, lock_fd, "gc_status.log",
                                      "gc_status.log.prev", &status) == -1);
    CHECK(status.stage == STORAGE_LOG_OPEN && status.error == ELOOP);
    struct stat st;
    CHECK(lstat(previous, &st) == 0 && S_ISLNK(st.st_mode));
    CHECK(access(active, F_OK) == 0);
    CHECK(runtime_instance_release(pid_path, lock_fd) == 0);
    CHECK(unlink(previous) == 0);
}

static void fault_case(fault_kind_t kind,storage_stage_t expected,int old_log) {
    char root[]="/tmp/steam-controller-logfault-XXXXXX";
    CHECK(mkdtemp(root)!=NULL);
    char directory[256],pid_path[320],active[320],previous[340];
    snprintf(directory,sizeof(directory),"%s/ghostpad",root);
    snprintf(pid_path,sizeof(pid_path),"%s/gc_main.pid",directory);
    snprintf(active,sizeof(active),"%s/gc_status.log",directory);
    snprintf(previous,sizeof(previous),"%s/gc_status.log.prev",directory);
    storage_status_t status;
    CHECK(runtime_workdir_prepare(directory,&status)==0);
    if(old_log)CHECK(write_text(active,"old log\n")==0);
    if(kind==FAULT_MODE)CHECK(chmod(active,0644)==0);
    int lock_fd=-1;
    CHECK(runtime_instance_acquire(pid_path,&lock_fd)==0);
    fault_state_t state={.kind=kind};
    runtime_startup_ops_t ops=injected_ops(&state);
    int log_fd=runtime_log_open_after_lock_with_ops(
        directory,lock_fd,"gc_status.log","gc_status.log.prev",&status,&ops);
    CHECK(log_fd<0&&status.stage==expected&&status.error!=0&&state.fired);
    if(kind==FAULT_ROTATE) {
        char content[32];
        CHECK(read_text(active,content,sizeof(content))==8);
        CHECK(strcmp(content,"old log\n")==0);
        CHECK(access(previous,F_OK)==-1&&errno==ENOENT);
    }
    if(kind==FAULT_OPEN_CREATE) {
        char content[32];
        CHECK(read_text(previous,content,sizeof(content))==8);
        CHECK(strcmp(content,"old log\n")==0);
        CHECK(access(active,F_OK)==-1&&errno==ENOENT);
    }
    CHECK(runtime_instance_release(pid_path,lock_fd)==0);
    if(access(active,F_OK)==0)CHECK(unlink(active)==0);
    if(access(previous,F_OK)==0)CHECK(unlink(previous)==0);
    CHECK(rmdir(directory)==0);
    CHECK(rmdir(root)==0);
}

static void test_log_operation_faults_are_staged(void) {
    fault_case(FAULT_OPEN_EXISTING,STORAGE_LOG_OPEN,1);
    fault_case(FAULT_FSTAT,STORAGE_LOG_STAT,1);
    fault_case(FAULT_TYPE,STORAGE_LOG_TYPE,1);
    fault_case(FAULT_OWNER,STORAGE_LOG_OWNER,1);
    fault_case(FAULT_LINKS,STORAGE_LOG_LINKS,1);
    fault_case(FAULT_FSTATAT,STORAGE_LOG_STAT,1);
    fault_case(FAULT_MODE,STORAGE_LOG_MODE,1);
    fault_case(FAULT_ROTATE,STORAGE_LOG_ROTATE,1);
    fault_case(FAULT_OPEN_CREATE,STORAGE_LOG_CREATE,1);
    fault_case(FAULT_CHMOD,STORAGE_LOG_CHMOD,0);
    fault_case(FAULT_SYNC,STORAGE_LOG_SYNC,0);
    fault_case(FAULT_CLOSE,STORAGE_LOG_CLOSE,1);
}

static void test_log_writes_retry_and_report(void) {
    char root[]="/tmp/steam-controller-writefault-XXXXXX";
    CHECK(mkdtemp(root)!=NULL);
    char directory[256],pid_path[320];
    snprintf(directory,sizeof(directory),"%s/ghostpad",root);
    snprintf(pid_path,sizeof(pid_path),"%s/gc_main.pid",directory);
    storage_status_t status;
    CHECK(runtime_workdir_prepare(directory,&status)==0);
    int lock_fd=-1;
    CHECK(runtime_instance_acquire(pid_path,&lock_fd)==0);
    int log_fd=runtime_log_open_after_lock(directory,lock_fd,
        "gc_status.log","gc_status.log.prev",&status);
    CHECK(log_fd>=0);
    fault_state_t retry={.kind=FAULT_WRITE_RETRY};
    runtime_startup_ops_t retry_ops=injected_ops(&retry);
    CHECK(runtime_log_write_with_ops(log_fd,"full line",9,&status,&retry_ops)==0);
    CHECK(retry.write_calls==3&&status.stage==STORAGE_OK);
    fault_state_t failed={.kind=FAULT_WRITE};
    runtime_startup_ops_t failed_ops=injected_ops(&failed);
    CHECK(runtime_log_write_with_ops(log_fd,"x",1,&status,&failed_ops)==-1);
    CHECK(status.stage==STORAGE_LOG_WRITE&&status.error==EIO);
    fault_state_t zero={.kind=FAULT_WRITE_ZERO};
    runtime_startup_ops_t zero_ops=injected_ops(&zero);
    CHECK(runtime_log_write_with_ops(log_fd,"x",1,&status,&zero_ops)==-1);
    CHECK(status.stage==STORAGE_LOG_WRITE&&status.error==EIO);
    CHECK(close(log_fd)==0);
    CHECK(runtime_instance_release(pid_path,lock_fd)==0);
    char active[320];snprintf(active,sizeof(active),"%s/gc_status.log",directory);
    CHECK(unlink(active)==0);CHECK(rmdir(directory)==0);CHECK(rmdir(root)==0);
}

int main(void) {
    char root[] = "/tmp/steam-controller-startup-XXXXXX";
    CHECK(mkdtemp(root) != NULL);
    test_first_run_repeat_crash_and_rotation(root);
    test_workdir_operation_faults_are_staged();
    test_unavailable_workdir_is_reportable(root);
    test_symlink_workdir_and_log_are_rejected(root);
    test_log_operation_faults_are_staged();
    test_log_writes_retry_and_report();
    char directory[256], path[320];
    snprintf(directory, sizeof(directory), "%s/ghostpad", root);
    snprintf(path, sizeof(path), "%s/gc_status.log", directory);
    unlink(path);
    snprintf(path, sizeof(path), "%s/gc_status.log.prev", directory);
    unlink(path);
    snprintf(path, sizeof(path), "%s/gc_main.pid", directory);
    unlink(path);
    rmdir(directory);
    snprintf(directory, sizeof(directory), "%s/not-a-directory", root);
    unlink(directory);
    snprintf(directory, sizeof(directory), "%s/ghostpad-link", root);
    unlink(directory);
    snprintf(directory, sizeof(directory), "%s/target-dir", root);
    rmdir(directory);
    CHECK(rmdir(root) == 0);
    if (failures) return 1;
    printf("runtime startup checks passed (%d checks)\n", checks);
    return 0;
}
