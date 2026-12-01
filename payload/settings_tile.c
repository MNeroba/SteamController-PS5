/* SPDX-License-Identifier: GPL-3.0-or-later
 * Independently authored, portable ownership/filesystem transaction. */
#if !defined(__PROSPERO__) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE
#endif
#include "settings_tile.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

static const unsigned char owner[] = "SteamController-PS5 settings tile v1\n";
static const unsigned char registered[] =
    "SteamController-PS5 settings tile registered v1\n";

static void tile_status_clear(settings_tile_status_t *status) {
    if (status) { status->stage = "ok"; status->error = 0; }
}
static int tile_fail(settings_tile_status_t *status,const char *stage,int error) {
    if (!error) error = EIO;
    if (status) { status->stage = stage; status->error = error; }
    errno = error;
    return -1;
}
static int fault_point(settings_tile_status_t *status,const char *stage) {
#ifdef SETTINGS_TILE_TEST
    int error = settings_tile_test_fault(stage);
    if (error) return tile_fail(status,stage,error);
#else
    (void)status;(void)stage;
#endif
    return 0;
}
static int directory(int fd) {
    struct stat st;
    if (fstat(fd,&st)!=0) return 0;
    int ok=S_ISDIR(st.st_mode) && st.st_uid==geteuid() && !(st.st_mode&0022);
    if(!ok)errno=EACCES;
    return ok;
}
/* /user/app may be group-writable on console, but it must not be world-writable. */
static int parent_directory(int fd) {
    struct stat st;
    if (fstat(fd,&st)!=0) return 0;
    int ok=S_ISDIR(st.st_mode) && st.st_uid==geteuid() && !(st.st_mode&0002);
    if(!ok)errno=EACCES;
    return ok;
}
static int owned_file(int fd,struct stat *out) {
    struct stat st;
    if (fstat(fd,&st)!=0) return 0;
    if (!S_ISREG(st.st_mode) || st.st_uid!=geteuid() || st.st_nlink!=1 ||
        (st.st_mode&0022)) { errno=EACCES;return 0; }
    if (out) *out=st;
    return 1;
}
static int exact(int dir,const char *name,const unsigned char *data,size_t size,
                 settings_tile_status_t *status,const char *open_stage,
                 const char *validate_stage,const char *read_stage) {
    if(fault_point(status,open_stage)!=0)return -1;
    int fd=openat(dir,name,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if(fd<0)return tile_fail(status,open_stage,errno);
    struct stat st;
    if(fault_point(status,validate_stage)!=0){int error=errno;(void)close(fd);return tile_fail(status,validate_stage,error);}
    if(!owned_file(fd,&st)) {
        int error=errno?errno:EACCES;(void)close(fd);
        return tile_fail(status,validate_stage,error);
    }
    if(st.st_size!=(off_t)size) {
        (void)close(fd);return tile_fail(status,validate_stage,EINVAL);
    }
    unsigned char buf[4096];size_t offset=0;
    while(offset<size){
        if(fault_point(status,read_stage)!=0){int error=errno;(void)close(fd);return tile_fail(status,read_stage,error);}
        size_t amount=size-offset;if(amount>sizeof(buf))amount=sizeof(buf);
        ssize_t n=read(fd,buf,amount);
        if(n<0&&errno==EINTR)continue;
        if(n<=0||memcmp(buf,data+offset,(size_t)n)) {
            int error=n<0?errno:EINVAL;(void)close(fd);
            return tile_fail(status,read_stage,error);
        }
        offset+=(size_t)n;
    }
    if(fault_point(status,"file/close")!=0){int error=errno;(void)close(fd);return tile_fail(status,"file/close",error);}
    if(close(fd))return tile_fail(status,"file/close",errno);
    return 0;
}

typedef struct {
    const char *open, *chmod, *write, *sync, *directory_sync, *validate;
} asset_stages_t;
/* A previous process may have stopped during a direct asset write. Resume
 * only an owner-controlled regular file whose existing bytes are an exact
 * prefix of our asset. Unknown contents are never removed or overwritten. */
static int resume_asset(int dir,const char *name,const unsigned char *data,
                        size_t size,mode_t mode,const asset_stages_t *stages,
                        settings_tile_status_t *status) {
    int fd=openat(dir,name,O_RDWR|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if(fd<0)return tile_fail(status,stages->open,errno);
    struct stat opened,named;
    errno=0;
    if(!owned_file(fd,&opened) ||
       fstatat(dir,name,&named,AT_SYMLINK_NOFOLLOW)!=0 ||
       opened.st_dev!=named.st_dev || opened.st_ino!=named.st_ino ||
       opened.st_size<0 || (uint64_t)opened.st_size>size) {
        int error=errno?errno:EINVAL;(void)close(fd);
        return tile_fail(status,stages->validate,error);
    }
    size_t offset=0,existing=(size_t)opened.st_size;
    unsigned char buf[4096];
    while(offset<existing) {
        size_t amount=existing-offset;if(amount>sizeof(buf))amount=sizeof(buf);
        ssize_t n=read(fd,buf,amount);
        if(n<0&&errno==EINTR)continue;
        if(n<=0 || memcmp(buf,data+offset,(size_t)n)!=0) {
            int error=n<0?errno:EINVAL;(void)close(fd);
            return tile_fail(status,stages->validate,error);
        }
        offset+=(size_t)n;
    }
    if(existing<size) {
        if(fchmod(fd,mode)!=0 || lseek(fd,(off_t)existing,SEEK_SET)<0) {
            int error=errno;(void)close(fd);
            return tile_fail(status,stages->chmod,error);
        }
        while(offset<size) {
            if(fault_point(status,stages->write)!=0){(void)close(fd);return -1;}
            ssize_t n=write(fd,data+offset,size-offset);
            if(n<0&&errno==EINTR)continue;
            if(n<=0){int error=n<0?errno:EIO;(void)close(fd);
                return tile_fail(status,stages->write,error);}
            offset+=(size_t)n;
        }
        if(fault_point(status,stages->sync)!=0){(void)close(fd);return -1;}
        if(fsync(fd)!=0){int error=errno;(void)close(fd);
            return tile_fail(status,stages->sync,error);}
    }
    if(close(fd)!=0)return tile_fail(status,"file/close",errno);
    if(existing<size && fsync(dir)!=0)
        return tile_fail(status,stages->directory_sync,errno);
    return 0;
}
static int asset(int dir,const char *name,const unsigned char *data,size_t size,
                 mode_t mode,const asset_stages_t *stages,
                 settings_tile_status_t *status) {
    if(fault_point(status,stages->open)!=0)return -1;
    int fd=openat(dir,name,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,mode);
    if(fd<0) {
        if(errno==EEXIST)
            return resume_asset(dir,name,data,size,mode,stages,status);
        return tile_fail(status,stages->open,errno);
    }
    struct stat st;
    if(fault_point(status,stages->validate)!=0){int error=errno;(void)close(fd);(void)unlinkat(dir,name,0);return tile_fail(status,stages->validate,error);}
    if(!owned_file(fd,&st)) {
        int error=errno?errno:EACCES;(void)close(fd);(void)unlinkat(dir,name,0);
        return tile_fail(status,stages->validate,error);
    }
    if(fault_point(status,stages->chmod)!=0 || fchmod(fd,mode)!=0) {
        int error=errno;(void)close(fd);(void)unlinkat(dir,name,0);
        return tile_fail(status,stages->chmod,error);
    }
    size_t offset=0;
    while(offset<size){
        if(fault_point(status,stages->write)!=0) {
            int error=errno;(void)close(fd);(void)unlinkat(dir,name,0);
            return tile_fail(status,stages->write,error);
        }
        ssize_t n=write(fd,data+offset,size-offset);
        if(n<0&&errno==EINTR)continue;
        if(n<=0){int error=n<0?errno:EIO;(void)close(fd);(void)unlinkat(dir,name,0);
            return tile_fail(status,stages->write,error);}
        offset+=(size_t)n;
    }
    if(fault_point(status,stages->sync)!=0 || fsync(fd)!=0) {
        int error=errno;(void)close(fd);(void)unlinkat(dir,name,0);
        return tile_fail(status,stages->sync,error);
    }
    if(fault_point(status,"file/close")!=0){int error=errno;(void)close(fd);return tile_fail(status,"file/close",error);}
    if(close(fd))return tile_fail(status,"file/close",errno);
    if(fault_point(status,stages->directory_sync)!=0 || fsync(dir)!=0)
        return tile_fail(status,stages->directory_sync,errno);
    return 0;
}
static const asset_stages_t OWNER_STAGES={
    "owner/open","owner/chmod","owner/write","owner/sync","owner/directory-sync","owner/validate"};
static const asset_stages_t PARAM_STAGES={
    "param/open","param/chmod","param/write","param/sync","param/directory-sync","param/validate"};
static const asset_stages_t ICON_STAGES={
    "icon/open","icon/chmod","icon/write","icon/sync","icon/directory-sync","icon/validate"};
static const asset_stages_t MARKER_STAGES={
    "marker/open","marker/chmod","marker/write","marker/sync","marker/directory-sync","marker/validate"};

static int current_title(int app,int title,settings_tile_status_t *status) {
    struct stat staged,current;
    if(fault_point(status,"title-identity/open")!=0)return 0;
    int dir=openat(app,SETTINGS_TILE_ID,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(dir<0){tile_fail(status,"title-identity/open",errno);return 0;}
    if(fault_point(status,"title-identity/stat")!=0){(void)close(dir);return 0;}
    if(fstat(title,&staged)!=0){int error=errno;(void)close(dir);tile_fail(status,"title-identity/stat",error);return 0;}
    if(fstat(dir,&current)!=0){int error=errno;(void)close(dir);tile_fail(status,"title-identity/stat",error);return 0;}
    int match=staged.st_dev==current.st_dev&&staged.st_ino==current.st_ino;
    if(!match){(void)close(dir);tile_fail(status,"title-identity/stat",EAGAIN);return 0;}
    if(fault_point(status,"title-identity/close")!=0){int error=errno;(void)close(dir);tile_fail(status,"title-identity/close",error);return 0;}
    if(close(dir)!=0){tile_fail(status,"title-identity/close",errno);return 0;}
    return 1;
}

int settings_tile_install_report(int app_fd,const unsigned char *icon,
                                 size_t icon_size,const unsigned char *param,
                                 size_t param_size,
                                 int (*register_title)(void *),void *context,
                                 settings_tile_status_t *status) {
    tile_status_clear(status);
    if(!icon||!param||!register_title||!icon_size||icon_size>1024*1024||
       !param_size||param_size>8192)
        return tile_fail(status,"argument",EINVAL),SETTINGS_TILE_FILES_FAILED;
    if(fault_point(status,"app-parent/validate")!=0)
        return SETTINGS_TILE_FILES_FAILED;
    errno=0;
    if(!parent_directory(app_fd))
        return tile_fail(status,"app-parent/validate",errno?errno:EACCES),
               SETTINGS_TILE_FILES_FAILED;

    /* Exclusive reservation never replaces a foreign or incomplete directory. */
    if(fault_point(status,"title/reserve")!=0)return SETTINGS_TILE_FILES_FAILED;
    int created=mkdirat(app_fd,SETTINGS_TILE_ID,0700)==0;
    if(!created&&errno!=EEXIST)
        return tile_fail(status,"title/reserve",errno),SETTINGS_TILE_FILES_FAILED;
    if(fault_point(status,"title/open")!=0)return SETTINGS_TILE_FILES_FAILED;
    int title=openat(app_fd,SETTINGS_TILE_ID,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(title<0)return tile_fail(status,"title/open",errno),SETTINGS_TILE_FILES_FAILED;
    int sys=-1,lock=-1,result=SETTINGS_TILE_FILES_FAILED;
    if(fault_point(status,"title/validate")!=0||!directory(title)) {
        if(status&&status->error==0)tile_fail(status,"title/validate",errno?errno:EACCES);
        goto done;
    }
    if(created) {
        if(fault_point(status,"title/chmod")!=0||fchmod(title,0755)!=0) {
            tile_fail(status,"title/chmod",errno);goto done;
        }
        if(asset(title,".steamcontroller-owner",owner,sizeof(owner)-1,0600,
                 &OWNER_STAGES,status)!=0)goto done;
    }
    if(exact(title,".steamcontroller-owner",owner,sizeof(owner)-1,status,
             "owner/open","owner/validate","owner/read")!=0)goto done;
    if(fault_point(status,"lock/open")!=0)goto done;
    lock=openat(title,".install.lock",O_RDWR|O_CREAT|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC,0600);
    if(lock<0){tile_fail(status,"lock/open",errno);goto done;}
    if(fault_point(status,"lock/validate")!=0||!owned_file(lock,NULL)) {
        if(status&&status->error==0)tile_fail(status,"lock/validate",errno?errno:EACCES);
        goto done;
    }
    if(fault_point(status,"lock/acquire")!=0||flock(lock,LOCK_EX|LOCK_NB)!=0) {
        tile_fail(status,"lock/acquire",errno?errno:EWOULDBLOCK);goto done;
    }
    if(fault_point(status,"sce-sys/reserve")!=0)goto done;
    int fresh_sys=mkdirat(title,"sce_sys",0755)==0;
    if(!fresh_sys&&errno!=EEXIST){tile_fail(status,"sce-sys/reserve",errno);goto done;}
    if(fault_point(status,"sce-sys/open")!=0)goto done;
    sys=openat(title,"sce_sys",O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(sys<0){tile_fail(status,"sce-sys/open",errno);goto done;}
    if(fault_point(status,"sce-sys/validate")!=0||!directory(sys)) {
        if(status&&status->error==0)tile_fail(status,"sce-sys/validate",errno?errno:EACCES);
        goto done;
    }
    if(fresh_sys&&(fault_point(status,"sce-sys/chmod")!=0||fchmod(sys,0755)!=0)) {
        tile_fail(status,"sce-sys/chmod",errno);goto done;
    }
    if(asset(sys,"param.json",param,param_size,0644,&PARAM_STAGES,status)!=0||
       asset(sys,"icon0.png",icon,icon_size,0644,&ICON_STAGES,status)!=0)goto done;
    if(fault_point(status,"title/sync")!=0||fsync(title)!=0) {
        tile_fail(status,"title/sync",errno);goto done;
    }
    if(fault_point(status,"app-parent/sync")!=0||fsync(app_fd)!=0) {
        tile_fail(status,"app-parent/sync",errno);goto done;
    }
    if(!current_title(app_fd,title,status))goto done;
    if(fault_point(status,"appinst/register")!=0)goto done;
    int api_result=register_title(context);
    if(api_result) {
        if(status){status->stage="appinst/register";status->error=api_result;}
        result=SETTINGS_TILE_REGISTER_FAILED;goto done;
    }
    result=0;
    /* A marker is written only after acceptance. Failure is diagnostic but
     * non-fatal: the next run safely compares the staged bytes and retries. */
    if(asset(title,".steamcontroller-registered",registered,sizeof(registered)-1,
             0600,&MARKER_STAGES,status)!=0) {
        /* Preserve success, but expose the marker failure to the adapter. */
        result=0;
    }
done:
    if(sys>=0){int injected=fault_point(status,"sce-sys/close");int close_result=close(sys);
        if((injected||close_result)&&result==0){if(!injected)tile_fail(status,"sce-sys/close",errno);result=SETTINGS_TILE_FILES_FAILED;}}
    if(lock>=0){int injected=fault_point(status,"lock/close");int close_result=close(lock);
        if((injected||close_result)&&result==0){if(!injected)tile_fail(status,"lock/close",errno);result=SETTINGS_TILE_FILES_FAILED;}}
    {int injected=fault_point(status,"title/close");int close_result=close(title);
        if((injected||close_result)&&result==0){if(!injected)tile_fail(status,"title/close",errno);result=SETTINGS_TILE_FILES_FAILED;}}
    return result;
}

int settings_tile_install(int app_fd,const unsigned char *icon,size_t icon_size,
                          const unsigned char *param,size_t param_size,
                          int (*register_title)(void *),void *context) {
    return settings_tile_install_report(app_fd,icon,icon_size,param,param_size,
                                        register_title,context,NULL);
}

int settings_tile_installed(int app_fd,const unsigned char *icon,size_t icon_size,
                            const unsigned char *param,size_t param_size) {
    if(!icon||!icon_size||!param||!param_size||!parent_directory(app_fd))return 0;
    int title=openat(app_fd,SETTINGS_TILE_ID,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(title<0)return 0;
    int sys=openat(title,"sce_sys",O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    int ok = directory(title) &&
             exact(title,".steamcontroller-owner",owner,sizeof(owner)-1,NULL,
                   "owner/open","owner/validate","owner/read")==0 &&
             exact(title,".steamcontroller-registered",registered,sizeof(registered)-1,NULL,
                   "marker/open","marker/validate","marker/read")==0 &&
             sys>=0 && directory(sys) &&
             exact(sys,"param.json",param,param_size,NULL,
                   "param/open","param/validate","param/read")==0 &&
             exact(sys,"icon0.png",icon,icon_size,NULL,
                   "icon/open","icon/validate","icon/read")==0;
    if(sys>=0)close(sys);
    close(title);
    return ok?1:0;
}
