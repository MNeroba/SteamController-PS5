/* Host stubs exercise native adapter control flow, never the console ABI. */
#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include <assert.h>
#include <errno.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
static char root[128];static int init_result,register_result,terminate_result,all_result;
static int initialized,registered,install_all,terminated,global_lookups,opened_user;
static int fixture_open(const char *path,int flags) { assert(!strcmp(path,"/user"));opened_user++;return open(root,flags); }
int sceAppInstUtilInitialize(void);
int sceAppInstUtilTerminate(void);
int sceAppInstUtilAppInstallTitleDir(const char *,const char *,void *);
int sceAppInstUtilAppInstallAll(void *);
static int missing_module,module_marker,module_refs,module_opens,module_closes,close_failures;
/* Independent availability of every firmware NID and public name. */
enum {API_INIT=1,API_TERM=2,API_TITLE=4,API_ALL=8};
static int nid_mask,name_mask;
int settings_tile_test_nid_lookup(const char *nid,void *function,size_t size);
static void *fixture_dlopen(const char *name,int flags) {
 assert(!strcmp(name,"libSceAppInstUtil.sprx")&&flags==(RTLD_NOW|RTLD_LOCAL));
 if(missing_module)return NULL;
 module_refs++;module_opens++;return &module_marker;
}
static int fixture_dlclose(void *module) {
 assert(module==&module_marker&&module_refs>0);module_closes++;
 if(close_failures){close_failures--;errno=EBUSY;return -1;}
 module_refs--;return 0;
}
static void *fixture_dlsym(void *module,const char *name) {
 assert(module==&module_marker);
 void *address=NULL;int bit=0;
 if(!strcmp(name,"sceAppInstUtilInitialize")){int(*fn)(void)=sceAppInstUtilInitialize;memcpy(&address,&fn,sizeof(address));bit=API_INIT;}
 else if(!strcmp(name,"sceAppInstUtilTerminate")){int(*fn)(void)=sceAppInstUtilTerminate;memcpy(&address,&fn,sizeof(address));bit=API_TERM;}
 else if(!strcmp(name,"sceAppInstUtilAppInstallTitleDir")){int(*fn)(const char*,const char*,void*)=sceAppInstUtilAppInstallTitleDir;memcpy(&address,&fn,sizeof(address));bit=API_TITLE;}
 else {assert(!strcmp(name,"sceAppInstUtilAppInstallAll"));int(*fn)(void*)=sceAppInstUtilAppInstallAll;memcpy(&address,&fn,sizeof(address));bit=API_ALL;global_lookups++;}
 return (name_mask&bit)?address:NULL;
}
#define dlopen fixture_dlopen
#define dlclose fixture_dlclose
#define dlsym fixture_dlsym
#define open fixture_open
#define SETTINGS_TILE_TEST
#include "../payload/settings_tile_ps5.c"
#undef open
#undef dlopen
#undef dlclose
#undef dlsym
int settings_tile_test_nid_lookup(const char *nid,void *function,size_t size) {
 void *address=NULL;int bit=0;
 if(!strcmp(nid,TILE_NID_INIT)){int(*fn)(void)=sceAppInstUtilInitialize;memcpy(&address,&fn,sizeof(address));bit=API_INIT;}
 else if(!strcmp(nid,TILE_NID_TERM)){int(*fn)(void)=sceAppInstUtilTerminate;memcpy(&address,&fn,sizeof(address));bit=API_TERM;}
 else if(!strcmp(nid,TILE_NID_TITLE)){int(*fn)(const char*,const char*,void*)=sceAppInstUtilAppInstallTitleDir;memcpy(&address,&fn,sizeof(address));bit=API_TITLE;}
 else if(!strcmp(nid,TILE_NID_ALL)){int(*fn)(void*)=sceAppInstUtilAppInstallAll;memcpy(&address,&fn,sizeof(address));bit=API_ALL;global_lookups++;}
 else return -1;
 if(!(nid_mask&bit)||size!=sizeof(address))return -1;
 memcpy(function,&address,size);return 0;
}
int sceAppInstUtilInitialize(void) { initialized++;return init_result; }
int sceAppInstUtilTerminate(void) { terminated++;return terminate_result; }
int sceAppInstUtilAppInstallTitleDir(const char *id,const char *dir,void *unused) {
 assert(!strcmp(id,"SCPS50001")&&!strcmp(dir,"/user/app/")&&!unused);registered++;return register_result;
}
int sceAppInstUtilAppInstallAll(void *unused) {
 assert(!unused);
 int user=open(root,O_RDONLY|O_DIRECTORY);assert(user>=0);
 int app=openat(user,"app",O_RDONLY|O_DIRECTORY);assert(app>=0);
 assert(settings_tile_installed(app,settings_icon,sizeof(settings_icon),settings_param,sizeof(settings_param))==(install_all!=0));
 assert(faccessat(app,SETTINGS_TILE_ID "/sce_sys/param.json",R_OK,0)==0);
 assert(faccessat(app,SETTINGS_TILE_ID "/sce_sys/icon0.png",R_OK,0)==0);
 assert(close(app)==0);assert(close(user)==0);
 install_all++;
 return all_result;
}
int main(void) {
 strcpy(root,"/tmp/sc-tile-adapter-XXXXXX");assert(mkdtemp(root));char message[256];

 /* Missing module and missing API must fail without latching a retry out. */
 missing_module=1;nid_mask=name_mask=0;
 assert(settings_tile_create(SETTINGS_TILE_EXACT_ONLY,message,sizeof(message))==-1&&initialized==0);
 assert(strstr(message,"unavailable"));
 missing_module=0;
 assert(settings_tile_create(SETTINGS_TILE_EXACT_ONLY,message,sizeof(message))==-1&&initialized==0);
 assert(strstr(message,"stage=appinst/resolve unavailable")&&strstr(message,"retry is safe"));
 assert(module_refs==0&&module_opens==module_closes);

 /* Prepare the owned /user/app skeleton. */
 int user=open(root,O_RDONLY|O_DIRECTORY);assert(user>=0);assert(mkdirat(user,"app",0770)==0);
 int app=openat(user,"app",O_RDONLY|O_DIRECTORY);assert(app>=0);assert(fchmod(app,0770)==0);
 nid_mask=API_INIT|API_TERM|API_ALL;
 int opens_before=opened_user;
 assert(settings_tile_create(SETTINGS_TILE_EXACT_ONLY,message,sizeof(message))==SETTINGS_TILE_NEEDS_GLOBAL);
 assert(strstr(message,"TitleDir unavailable"));
 assert(!global_lookups&&!initialized&&!install_all&&!terminated&&opens_before==opened_user);
 struct stat title_stat;
 assert(fstatat(app,SETTINGS_TILE_ID,&title_stat,AT_SYMLINK_NOFOLLOW)!=0);

 /* Confirmed fallback performs the first install under a 0770 parent. */
 assert(settings_tile_create(SETTINGS_TILE_ALLOW_GLOBAL,message,sizeof(message))==0);
 assert(initialized==1&&registered==0&&install_all==1&&global_lookups==1&&terminated==1);
 assert(strstr(message,"global")&&strstr(message,"Registration accepted"));

 /* NID-only TitleDir still handles registration when public names are absent. */
 nid_mask=API_INIT|API_TERM|API_TITLE;name_mask=0;
 assert(settings_tile_create(SETTINGS_TILE_EXACT_ONLY,message,sizeof(message))==0);
 assert(initialized==2&&registered==1&&install_all==1&&terminated==2);
 assert(strstr(message,"Registration accepted"));

 /* Name fallback for InstallAll when NID resolution is unavailable. */
 int before=install_all;nid_mask=0;name_mask=API_INIT|API_TERM|API_ALL;
 assert(settings_tile_create(SETTINGS_TILE_ALLOW_GLOBAL,message,sizeof(message))==0);
 assert(install_all==before+1&&global_lookups==3&&strstr(message,"global"));

 /* Public-name fallback for TitleDir still works when it is present. */
 nid_mask=0;name_mask=API_INIT|API_TERM|API_TITLE;
 assert(settings_tile_create(SETTINGS_TILE_EXACT_ONLY,message,sizeof(message))==0&&registered==2);
 assert(strstr(message,"Registration accepted")&&!strstr(message,"global"));

 /* No registration API at all: fail before initialization or staging. */
 nid_mask=API_INIT|API_TERM;name_mask=API_INIT|API_TERM;
 assert(settings_tile_create(SETTINGS_TILE_ALLOW_GLOBAL,message,sizeof(message))==-1);
 assert(strstr(message,"unavailable")&&strstr(message,"install"));

 /* A global-install failure keeps its exact platform error. */
 nid_mask=API_INIT|API_TERM|API_ALL;name_mask=0;all_result=23;
 assert(settings_tile_create(SETTINGS_TILE_ALLOW_GLOBAL,message,sizeof(message))==-1);
 assert(strstr(message,"0x00000017")&&strstr(message,"global"));
 all_result=0;

 /* Initialization failure is retryable, not latched. */
 init_result=13;nid_mask=API_INIT|API_TERM|API_TITLE;name_mask=0;
 assert(settings_tile_create(SETTINGS_TILE_EXACT_ONLY,message,sizeof(message))==-1);
 assert(strstr(message,"initialization failed"));
 init_result=0;

 /* TitleDir is preferred even with consent, and rejection never falls back. */
 register_result=17;nid_mask|=API_ALL;before=install_all;
 int probes_before=global_lookups;
 assert(settings_tile_create(SETTINGS_TILE_ALLOW_GLOBAL,message,sizeof(message))==-1);
 assert(strstr(message,"0x00000011"));
 assert(install_all==before&&global_lookups==probes_before);
 assert(initialized==terminated+1); /* Only the intentionally failed Initialize has no Terminate. */

 /* Accepted registration with failed installer cleanup stays a success and
  * never blocks the next attempt. */
 register_result=0;terminate_result=19;
 assert(settings_tile_create(SETTINGS_TILE_EXACT_ONLY,message,sizeof(message))==0);
 assert(strstr(message,"Registration accepted")&&strstr(message,"cleanup failed"));
 terminate_result=0;
 assert(settings_tile_create(SETTINGS_TILE_EXACT_ONLY,message,sizeof(message))==0);
 assert(strstr(message,"Registration accepted"));

 /* Failed dlclose holds exactly one cached reference. A retry reuses that
  * module handle rather than incrementing the loader refcount again. */
 close_failures=1;int opens_before_close_retry=module_opens;
 assert(settings_tile_create(SETTINGS_TILE_EXACT_ONLY,message,sizeof(message))==0);
 assert(module_refs==1&&strstr(message,"dlclose failed"));
 assert(settings_tile_create(SETTINGS_TILE_EXACT_ONLY,message,sizeof(message))==0);
 assert(module_refs==0&&module_opens==opens_before_close_retry+1&&module_closes==module_opens+1);

 /* Termination is still mandatory: a missing Terminate fails closed even
  * when a registration API resolved. */
 nid_mask=API_INIT|API_TITLE;name_mask=0;
 assert(settings_tile_create(SETTINGS_TILE_EXACT_ONLY,message,sizeof(message))==-1);
 assert(strstr(message,"terminate"));

 int title=openat(app,SETTINGS_TILE_ID,O_RDONLY|O_DIRECTORY);
 int sys=openat(title,"sce_sys",O_RDONLY|O_DIRECTORY);assert(sys>=0);
 assert(unlinkat(sys,"param.json",0)==0);assert(unlinkat(sys,"icon0.png",0)==0);assert(close(sys)==0);
 assert(unlinkat(title,"sce_sys",AT_REMOVEDIR)==0);assert(unlinkat(title,".install.lock",0)==0);
 assert(unlinkat(title,".steamcontroller-registered",0)==0);
 assert(unlinkat(title,".steamcontroller-owner",0)==0);assert(close(title)==0);
 assert(unlinkat(app,SETTINGS_TILE_ID,AT_REMOVEDIR)==0);assert(close(app)==0);
 assert(unlinkat(user,"app",AT_REMOVEDIR)==0);assert(close(user)==0);assert(rmdir(root)==0);
 puts("settings tile native adapter: NID/name resolution, InstallAll fallback, retry-safe failures and cleanup warning passed (host stubs)");
 return 0;
}
