#define _POSIX_C_SOURCE 200809L
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE
#endif
#include "settings_tile.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
static int calls, fail_register;
static const char *fault_stage;
static int fault_error=EIO;
int settings_tile_test_fault(const char *stage) {
 return fault_stage&&strcmp(fault_stage,stage)==0?fault_error:0;
}
static int register_tile(void *ctx) { assert(ctx == &calls); calls++; return fail_register; }
static const unsigned char icon[] = "image-fixture";
static const unsigned char param[] = "metadata-fixture";
static int install(int fd) { return settings_tile_install(fd, icon, sizeof(icon), param, sizeof(param), register_tile, &calls); }
static void cleanup_title(int app) {
 int title=openat(app,SETTINGS_TILE_ID,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);if(title<0)return;
 int sys=openat(title,"sce_sys",O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
 if(sys>=0){(void)unlinkat(sys,"param.json",0);(void)unlinkat(sys,"icon0.png",0);close(sys);(void)unlinkat(title,"sce_sys",AT_REMOVEDIR);}
 (void)unlinkat(title,".steamcontroller-owner",0);
 (void)unlinkat(title,".steamcontroller-registered",0);
 (void)unlinkat(title,".install.lock",0);close(title);
 (void)unlinkat(app,SETTINGS_TILE_ID,AT_REMOVEDIR);
}
static void test_registration_faults(void) {
 static const char *const stages[]={
  "app-parent/validate","title/reserve","title/open","title/validate","title/chmod",
  "owner/open","owner/validate","owner/chmod","owner/write","owner/sync",
  "owner/directory-sync","file/close","owner/read","lock/open","lock/validate",
  "lock/acquire","sce-sys/reserve","sce-sys/open","sce-sys/validate","sce-sys/chmod",
  "param/open","param/validate","param/chmod","param/write","param/sync",
  "param/directory-sync","icon/open","icon/validate","icon/chmod","icon/write",
  "icon/sync","icon/directory-sync","title/sync","app-parent/sync",
  "title-identity/open","title-identity/stat","title-identity/close","appinst/register",
  "marker/open","marker/validate","marker/chmod","marker/write","marker/sync",
  "marker/directory-sync","sce-sys/close","lock/close","title/close"
 };
 for(size_t i=0;i<sizeof(stages)/sizeof(stages[0]);i++) {
  char root[]="/tmp/sc-tile-fault-XXXXXX";assert(mkdtemp(root));
  int app=open(root,O_RDONLY|O_DIRECTORY);assert(app>=0);assert(fchmod(app,0700)==0);
  settings_tile_status_t status={0};int previous_calls=calls;
  fault_stage=stages[i];
  int result=settings_tile_install_report(app,icon,sizeof(icon),param,sizeof(param),
                                          register_tile,&calls,&status);
  fault_stage=NULL;
  assert(status.stage&&strcmp(status.stage,stages[i])==0&&status.error==fault_error);
  if(strncmp(stages[i],"marker/",7)==0) {
   assert(result==0&&calls==previous_calls+1);
  } else if(strcmp(stages[i],"sce-sys/close")==0||
            strcmp(stages[i],"lock/close")==0||
            strcmp(stages[i],"title/close")==0) {
   assert(result==SETTINGS_TILE_FILES_FAILED&&calls==previous_calls+1);
  } else {
   assert(result==SETTINGS_TILE_FILES_FAILED&&calls==previous_calls);
  }
  cleanup_title(app);assert(close(app)==0);assert(rmdir(root)==0);
 }
}
static void test_interrupted_asset_write(void) {
 char root[]="/tmp/sc-tile-recover-XXXXXX";assert(mkdtemp(root));
 int app=open(root,O_RDONLY|O_DIRECTORY);assert(app>=0);
 calls=0;assert(install(app)==0&&calls==1);
 int title=openat(app,SETTINGS_TILE_ID,O_RDONLY|O_DIRECTORY);assert(title>=0);
 int sys=openat(title,"sce_sys",O_RDONLY|O_DIRECTORY);assert(sys>=0);
 int image=openat(sys,"icon0.png",O_WRONLY|O_TRUNC|O_NOFOLLOW);assert(image>=0);
 assert(write(image,icon,sizeof(icon)/2)==(ssize_t)(sizeof(icon)/2));assert(close(image)==0);
 int metadata=openat(sys,"param.json",O_WRONLY|O_TRUNC|O_NOFOLLOW);assert(metadata>=0);
 assert(write(metadata,param,sizeof(param)/2)==(ssize_t)(sizeof(param)/2));assert(close(metadata)==0);
 assert(settings_tile_installed(app,icon,sizeof(icon),param,sizeof(param))==0);
 assert(install(app)==0&&calls==2);
 assert(settings_tile_installed(app,icon,sizeof(icon),param,sizeof(param))==1);
 assert(unlinkat(sys,"icon0.png",0)==0);
 image=openat(sys,"icon0.png",O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0644);assert(image>=0);
 assert(write(image,"foreign",7)==7);assert(close(image)==0);
 assert(install(app)==SETTINGS_TILE_FILES_FAILED&&calls==2);
 char retained[8]={0};image=openat(sys,"icon0.png",O_RDONLY|O_NOFOLLOW);assert(image>=0);
 assert(read(image,retained,7)==7&&memcmp(retained,"foreign",7)==0);assert(close(image)==0);
 assert(close(sys)==0&&close(title)==0);cleanup_title(app);
 assert(close(app)==0&&rmdir(root)==0);
}
int main(void) {
 char root[]="/tmp/sc-tile-XXXXXX"; assert(mkdtemp(root));
 int fd=open(root,O_RDONLY|O_DIRECTORY);assert(fd>=0);
 assert(fchmod(fd,0770)==0);
 mode_t oldmask=umask(0077);
 assert(install(fd)==0&&calls==1);
 struct stat readable;assert(fstatat(fd,SETTINGS_TILE_ID "/sce_sys",&readable,0)==0);
 assert((readable.st_mode&0777)==0755);
 assert(fstatat(fd,SETTINGS_TILE_ID "/sce_sys/icon0.png",&readable,0)==0);
 assert((readable.st_mode&0777)==0644);umask(oldmask);
 assert(settings_tile_installed(fd,icon,sizeof(icon),param,sizeof(param))==1);
 /* /user/app is a system directory and may be group-writable (0770).
  * The parent check must accept that, while still rejecting world write and
  * keeping the strict no-group-write check for our own title directory. */
 assert(fchmod(fd,0770)==0);
 assert(settings_tile_installed(fd,icon,sizeof(icon),param,sizeof(param))==1);
 assert(fchmod(fd,0777)==0);
 assert(settings_tile_installed(fd,icon,sizeof(icon),param,sizeof(param))==0);
 assert(install(fd)==SETTINGS_TILE_FILES_FAILED&&calls==1);
 assert(fchmod(fd,0700)==0);
 assert(settings_tile_installed(fd,icon,sizeof(icon),param,sizeof(param))==1);
 { int marker_title=openat(fd,SETTINGS_TILE_ID,O_RDONLY|O_DIRECTORY);assert(marker_title>=0);
   assert(unlinkat(marker_title,".steamcontroller-registered",0)==0);
   assert(settings_tile_installed(fd,icon,sizeof(icon),param,sizeof(param))==0);
   assert(close(marker_title)==0); }
 assert(install(fd)==0&&calls==2);
 assert(settings_tile_installed(fd,icon,sizeof(icon),param,sizeof(param))==1);
 fail_register=123;assert(install(fd)==SETTINGS_TILE_REGISTER_FAILED&&calls==3);
 fail_register=0;assert(install(fd)==0&&calls==4);
 int title=openat(fd,SETTINGS_TILE_ID,O_RDONLY|O_DIRECTORY);assert(title>=0);
 int lock=openat(title,".install.lock",O_RDWR);assert(lock>=0);assert(flock(lock,LOCK_EX|LOCK_NB)==0);
 assert(install(fd)==SETTINGS_TILE_FILES_FAILED&&calls==4);assert(close(lock)==0);
 int sys=openat(title,"sce_sys",O_RDONLY|O_DIRECTORY);assert(sys>=0);
 assert(unlinkat(sys,"icon0.png",0)==0);assert(symlinkat("/etc/passwd",sys,"icon0.png")==0);
 assert(install(fd)==SETTINGS_TILE_FILES_FAILED&&calls==4);assert(unlinkat(sys,"icon0.png",0)==0);
 assert(mkfifoat(sys,"icon0.png",0600)==0);assert(install(fd)==SETTINGS_TILE_FILES_FAILED&&calls==4);
 assert(unlinkat(sys,"icon0.png",0)==0);assert(install(fd)==0&&calls==5);
 int image=openat(sys,"icon0.png",O_WRONLY);assert(image>=0);assert(write(image,"x",1)==1);assert(close(image)==0);
 assert(settings_tile_installed(fd,icon,sizeof(icon),param,sizeof(param))==0);
 assert(install(fd)==SETTINGS_TILE_FILES_FAILED&&calls==5);
 assert(unlinkat(sys,"icon0.png",0)==0);assert(unlinkat(sys,"param.json",0)==0);assert(close(sys)==0);
 assert(unlinkat(title,"sce_sys",AT_REMOVEDIR)==0);assert(unlinkat(title,".install.lock",0)==0);
 assert(unlinkat(title,".steamcontroller-registered",0)==0);
 assert(unlinkat(title,".steamcontroller-owner",0)==0);assert(close(title)==0);
 /* An existing empty title must retain its inode and remain unclaimed. */
 assert(fchmod(fd,0770)==0);
 struct stat before, after;
 assert(fstatat(fd,SETTINGS_TILE_ID,&before,AT_SYMLINK_NOFOLLOW)==0);
 assert(install(fd)==SETTINGS_TILE_FILES_FAILED&&calls==5);
 assert(fstatat(fd,SETTINGS_TILE_ID,&after,AT_SYMLINK_NOFOLLOW)==0);
 assert(before.st_dev==after.st_dev&&before.st_ino==after.st_ino);
 assert(fstatat(fd,SETTINGS_TILE_ID "/.steamcontroller-owner",&after,AT_SYMLINK_NOFOLLOW)==-1&&errno==ENOENT);
 assert(unlinkat(fd,SETTINGS_TILE_ID,AT_REMOVEDIR)==0);assert(symlinkat("/tmp",fd,SETTINGS_TILE_ID)==0);
 assert(install(fd)==SETTINGS_TILE_FILES_FAILED&&calls==5);assert(unlinkat(fd,SETTINGS_TILE_ID,0)==0);
 assert(settings_tile_install(fd,icon,0,param,sizeof(param),register_tile,&calls)==SETTINGS_TILE_FILES_FAILED);
 assert(install(-1)==SETTINGS_TILE_FILES_FAILED);assert(close(fd)==0);assert(rmdir(root)==0);
 /* A legacy partial directory is left alone. */
 { char r[]="/tmp/sc-tile-partial-XXXXXX"; assert(mkdtemp(r));
   int f=open(r,O_RDONLY|O_DIRECTORY);assert(f>=0);
   assert(mkdirat(f,SETTINGS_TILE_ID ".partial",0755)==0);
   assert(fstatat(f,SETTINGS_TILE_ID ".partial",&before,AT_SYMLINK_NOFOLLOW)==0);
   assert(install(f)==0);
   assert(fstatat(f,SETTINGS_TILE_ID ".partial",&after,AT_SYMLINK_NOFOLLOW)==0);
   assert(before.st_dev==after.st_dev&&before.st_ino==after.st_ino);
   assert(settings_tile_installed(f,icon,sizeof(icon),param,sizeof(param))==1);
   int t=openat(f,SETTINGS_TILE_ID,O_RDONLY|O_DIRECTORY),sy=openat(t,"sce_sys",O_RDONLY|O_DIRECTORY);
   assert(sy>=0);assert(unlinkat(sy,"icon0.png",0)==0);assert(unlinkat(sy,"param.json",0)==0);assert(close(sy)==0);
   assert(unlinkat(t,"sce_sys",AT_REMOVEDIR)==0);assert(unlinkat(t,".install.lock",0)==0);
   assert(unlinkat(t,".steamcontroller-registered",0)==0);assert(unlinkat(t,".steamcontroller-owner",0)==0);
   assert(close(t)==0);assert(unlinkat(f,SETTINGS_TILE_ID,AT_REMOVEDIR)==0);
   assert(unlinkat(f,SETTINGS_TILE_ID ".partial",AT_REMOVEDIR)==0);assert(close(f)==0);assert(rmdir(r)==0);
 }
 test_interrupted_asset_write();
 test_registration_faults();
 puts("settings tile: registration recovery and 47 stage fault injections passed");
 return 0;
}
