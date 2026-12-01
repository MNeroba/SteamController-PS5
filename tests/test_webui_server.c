/* Real production HTTP/auth/listener on loopback; hardware service stubs.
 * No PS5 device, profile filesystem or notification ABI is exercised. */
#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include <assert.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <unistd.h>
#include <errno.h>
#include <pthread.h>
static int storage_write_failure;
static int injected_sync(int fd) {
    if(storage_write_failure){errno=ENOSPC;return -1;}
    return fsync(fd);
}
#define fsync injected_sync
#include "../payload/webui_auth.c"
#undef fsync
static int tile_path_state;
static int bind_failure;
static unsigned pthread_create_calls;
static unsigned fail_pthread_create_call;
static int notification_errno;
static int injected_bind(int fd, const struct sockaddr *address, socklen_t length);
static int injected_pthread_create(pthread_t *thread,
                                  const pthread_attr_t *attributes,
                                  void *(*start)(void *), void *argument) {
    ++pthread_create_calls;
    if (fail_pthread_create_call == pthread_create_calls) return EAGAIN;
    return pthread_create(thread, attributes, start, argument);
}
static char auth_dir[128] __attribute__((unused));
#define WEBUI_AUTH_DIRECTORY auth_dir
#define WEBUI_PORT 0
#define bind injected_bind
#define pthread_create injected_pthread_create
#include "../payload/webui.c"
#undef pthread_create
#undef bind
static int injected_bind(int fd, const struct sockaddr *address, socklen_t length) {
    if (bind_failure) { errno = EADDRINUSE; return -1; }
    return bind(fd, address, length);
}

static int haptic_enqueue_result;
static char notification[256];
static int notifications, mutations, tile_requests, tile_global_requests, tile_result;
int settings_tile_create(settings_tile_scope_t scope,char *message,size_t capacity) {
    ++tile_requests;
    if(scope==SETTINGS_TILE_ALLOW_GLOBAL)++tile_global_requests;
    snprintf(message,capacity,"host registration fixture");
    return scope==SETTINGS_TILE_ALLOW_GLOBAL ? 0 : tile_result;
}
int settings_tile_is_registered(void) { return tile_path_state==1 ? 1 : tile_path_state==2 ? -1 : 0; }
static void capture_notification(const char *message) {
    ++notifications; snprintf(notification, sizeof(notification), "%s", message);
    if (notification_errno) errno = notification_errno;
}
int gc_game_name(const char *id, char *out, size_t n) { (void)id; if (n) *out=0; return -1; }
static char icon_fixture_path[128];
int gc_game_icon_path(const char *id, char *out, size_t n) {
    if (strcmp(id,"default") || !icon_fixture_path[0]) return -1;
    snprintf(out,n,"%s",icon_fixture_path);return 0;
}
int gc_game_list(gc_game_t *out, int n) { (void)out;(void)n;return 0; }
void sc2_set_paused(int on) { (void)on; }
int sc2_menu_is_open(void) { return 0; }
void sc2_gyro_status(sc2_gyro_status_t *s) { memset(s,0,sizeof(*s)); }
int sc2_haptic_pulse(int p,uint16_t a,uint16_t b,uint16_t c) { (void)p;(void)a;(void)b;(void)c; return haptic_enqueue_result; }
int sc2_haptic_tick(void) { return 0; }
int sc2_haptic_rumble_for(uint16_t l,uint16_t r,int ms) { (void)l;(void)r;(void)ms; return haptic_enqueue_result; }
void sc2_select_status(char *t,char *a,char *o) { *t=0;strcpy(a,"default");*o=0; }
void sc2_select_title_name(char *o,size_t n) { if(n)*o=0; }
void sc2_select_active_name(char *o,size_t n) { if(n)*o=0; }
int sc2_store_valid_id(const char *id) { return !strcmp(id,"default")||!strcmp(id,"game"); }
int sc2_store_exists(const char *id) { return sc2_store_valid_id(id); }
void sc2_store_list(void (*cb)(const char*,const char*,void*),void *u) { cb("default","Default",u); }
int sc2_store_load(const char *id,sc2_profile_t *p) { (void)id; memset(p,0,sizeof(*p));return 0; }
void sc2_active_get(sc2_profile_t *p) { memset(p,0,sizeof(*p)); }
void sc2_profile_default(sc2_profile_t *p) { memset(p,0,sizeof(*p)); }
int sc2_profile_parse_checked(const char *t,sc2_profile_t *p,int c) { (void)t;(void)p;(void)c;return 0; }
int sc2_store_save(const char *id,const sc2_profile_t *p) { (void)id;(void)p;++mutations;return 0; }
int sc2_profile_format(const sc2_profile_t *p,char *o,size_t n) { (void)p;return snprintf(o,n,"name=Default\n"); }
int sc2_store_delete(const char *id) { (void)id;++mutations;return 0; }
void sc2_select_reload(void) {}
void sc2_select_override(const char *id) { (void)id; }
int game_hooks_set(int a,int b,int c) { (void)a;(void)b;(void)c; return 0; }
int game_hooks_set_audio(int a) { (void)a; return 0; }
int game_hooks_configure(int a,int b,int c,int d) { (void)a;(void)b;(void)c;(void)d; return 0; }
int game_hooks_json(char *o,size_t n) { return snprintf(o,n,"{}"); }
static int hooks_toggle_calls, hooks_toggle_value, hooks_toggle_result;
int game_hooks_set_runtime_enabled(int enable, char *message, size_t capacity) {
    hooks_toggle_calls++; hooks_toggle_value = enable;
    snprintf(message, capacity, "toggle=%d", enable);
    return hooks_toggle_result;
}
int ds_handoff_set_enabled(int on) { return on?-1:0; }
int ds_handoff_json(char *o,size_t n) { return snprintf(o,n,"{}"); }
static int bridge_requests;
void bridge_probe_request(void) { ++bridge_requests; }
int bridge_probe_json(char *o,size_t n) { return snprintf(o,n,"{}"); }
static int handoff_toggle_calls, handoff_toggle_value, handoff_toggle_result;
int runtime_feature_set_handoff(int on,char *message,size_t capacity) {
    ++handoff_toggle_calls; handoff_toggle_value=on;
    snprintf(message,capacity,"handoff=%d",on);
    return handoff_toggle_result;
}
static int bridge_toggle_calls, bridge_toggle_value, bridge_toggle_result;
int runtime_feature_set_bridge(int on,char *message,size_t capacity) {
    ++bridge_toggle_calls; bridge_toggle_value=on;
    snprintf(message,capacity,"bridge=%d",on);
    return bridge_toggle_result;
}

static int connect_client(void) {
    struct sockaddr_in address; socklen_t n=sizeof(address);
    assert(getsockname(g_listener,(struct sockaddr*)&address,&n)==0);
    address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    int fd=socket(AF_INET,SOCK_STREAM,0);assert(fd>=0);
    assert(connect(fd,(struct sockaddr*)&address,n)==0);
    struct timeval timeout={3,0};
    assert(setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout))==0);
    return fd;
}
static int request_fd(int fd,const char *wire,char *out,size_t cap) {
    assert(send(fd,wire,strlen(wire),0)==(ssize_t)strlen(wire));
    size_t used=0;ssize_t n;
    while(used+1<cap&&(n=recv(fd,out+used,cap-1-used,0))>0)used+=(size_t)n;
    out[used]=0;close(fd);int code=0;
    if (!used) return 0;
    assert(sscanf(out,"HTTP/1.1 %d",&code)==1);return code;
}
static int request(const char *wire,char *out,size_t cap) {
    return request_fd(connect_client(),wire,out,cap);
}

static int phone_request(const char *host,const char *method,const char *path,
                         const char *origin,const char *token,const char *body,
                         char *out,size_t cap) {
    char ip[16],wire[560];
    unsigned port;
    assert(sscanf(host,"%15[^:]:%u",ip,&port)==2 && port<=65535);
    struct sockaddr_in address={0};
    address.sin_family=AF_INET;
    address.sin_port=htons((uint16_t)port);
    assert(inet_pton(AF_INET,ip,&address.sin_addr)==1);
    int fd=socket(AF_INET,SOCK_STREAM,0);
    assert(fd>=0);
    struct sockaddr_in source=address;
    source.sin_port=0;
    assert(bind(fd,(struct sockaddr*)&source,sizeof(source))==0);
    assert(fd<FD_SETSIZE && fcntl(fd,F_SETFL,O_NONBLOCK)==0);
    int connected=connect(fd,(struct sockaddr*)&address,sizeof(address));
    if (connected!=0 && errno==EINPROGRESS) {
        fd_set writable;
        FD_ZERO(&writable);FD_SET(fd,&writable);
        struct timeval wait={2,0};
        int error=0;
        socklen_t error_size=sizeof(error);
        if (select(fd+1,NULL,&writable,NULL,&wait)==1 &&
            getsockopt(fd,SOL_SOCKET,SO_ERROR,&error,&error_size)==0 && !error)
            connected=0;
    }
    if (connected!=0) {
        close(fd);
        return -1;
    }
    assert(fcntl(fd,F_SETFL,0)==0);
    struct timeval timeout={3,0};
    assert(setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout))==0);
    int n=snprintf(wire,sizeof(wire),
        "%s %s HTTP/1.1\r\nHost: %s\r\n%s%s%s%s%s%s"
        "Content-Type: text/plain;charset=UTF-8\r\nContent-Length: %zu\r\n\r\n%s",
        method,path,host,origin?"Origin: ":"",origin?origin:"",origin?"\r\n":"",
        token?"Authorization: Bearer ":"",token?token:"",token?"\r\n":"",
        strlen(body),body);
    assert(n>0 && (size_t)n<sizeof(wire));
    return request_fd(fd,wire,out,cap);
}

static void test_phone_access(void) {
    char out[8192],host[22],code[9],token[65],origin[30];
    const char *enable="POST /api/phone?on=1 HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n";
    const char *disable="POST /api/phone?on=0 HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n";
    int http=request(enable,out,sizeof(out));
    if (http==503) { puts("SKIP: phone socket checks require a private test-host IPv4 interface"); return; }
    assert(http==200);
    const char *start=strstr(out,"\"url\":\"http://"),*pin=strstr(out,"\"code\":\"");
    assert(start && sscanf(start,"\"url\":\"http://%21[^/]",host)==1);
    assert(pin && sscanf(pin,"\"code\":\"%8[0-9]",code)==1 && strlen(code)==8);
    snprintf(origin,sizeof(origin),"http://%s",host);
    webui_phone_info_t stale;
    webui_phone_info(0,&stale);
    assert(!stale.enabled); /* A stale clock observation cannot revoke the new listener. */
    assert(request("GET /api/phone HTTP/1.1\r\nHost: localhost\r\n\r\n",out,sizeof(out))==200);
    assert(strstr(out,"\"enabled\":true") && strstr(out,"\"code\":\"\""));

    int index=phone_request(host,"HEAD","/",NULL,NULL,"",out,sizeof(out));
    if (index!=200) fprintf(stderr,"Phone index request returned %d\n",index);
    assert(index==200);
    assert(phone_request(host,"GET","/api/status",NULL,NULL,"",out,sizeof(out))==401);
    assert(phone_request(host,"POST","/api/phone/pair",NULL,NULL,code,out,sizeof(out))==403);
    assert(phone_request(host,"POST","/api/phone/pair","http://elsewhere.invalid",NULL,code,out,sizeof(out))==403);
    assert(phone_request(host,"POST","/api/phone/pair",origin,NULL,code,out,sizeof(out))==200);
    const char *body=strstr(out,"\r\n\r\n");
    assert(body && strlen(body+4)==64);
    memcpy(token,body+4,sizeof(token));
    assert(phone_request(host,"POST","/api/phone/pair",origin,NULL,code,out,sizeof(out))==401);
    assert(phone_request(host,"GET","/api/profiles",NULL,token,"",out,sizeof(out))==200);
    assert(phone_request(host,"GET","/api/status",NULL,token,"",out,sizeof(out))==200);
    assert(!strstr(out,"\"inputs\"") && !strstr(out,"\"battery\""));
    assert(phone_request(host,"GET","/api/diagnostics",NULL,token,"",out,sizeof(out))==403);
    assert(phone_request(host,"POST","/api/settings-tile",origin,token,SETTINGS_TILE_CONFIRM_GLOBAL,out,sizeof(out))==403);
    assert(phone_request(host,"POST","/api/pause?on=1",origin,token,"",out,sizeof(out))==403);
    assert(phone_request(host,"POST","/api/phone?on=0",origin,token,"",out,sizeof(out))==403);
    assert(phone_request(host,"POST","/api/profile?id=default",origin,NULL,"A=CROSS\n",out,sizeof(out))==401);
    assert(phone_request(host,"POST","/api/profile?id=default",NULL,token,"A=CROSS\n",out,sizeof(out))==403);
    int previous=mutations;
    assert(phone_request(host,"POST","/api/profile?id=default",origin,token,"A=CROSS\n",out,sizeof(out))==200);
    assert(mutations==previous+1);
    assert(request(enable,out,sizeof(out))==200);
    assert(phone_request(host,"GET","/api/profiles",NULL,token,"",out,sizeof(out))==401);

    assert(request(enable,out,sizeof(out))==200);
    pin=strstr(out,"\"code\":\"");
    assert(pin && sscanf(pin,"\"code\":\"%8[0-9]",code)==1);
    char wrong[9];
    memcpy(wrong,code,sizeof(wrong));
    wrong[0]=wrong[0]=='0'?'1':'0';
    for (unsigned tries=0; tries<WEBUI_PAIR_ATTEMPTS; ++tries)
        assert(phone_request(host,"POST","/api/phone/pair",origin,NULL,wrong,out,sizeof(out))==401);
    assert(phone_request(host,"POST","/api/phone/pair",origin,NULL,code,out,sizeof(out))==401);
    assert(request(enable,out,sizeof(out))==200);
    uint64_t now;
    assert(webui_monotonic_ms(NULL,&now)==0);
    webui_phone_info(now+60u*60u*1000u,&stale);
    assert(!stale.enabled);
    assert(request(disable,out,sizeof(out))==200 && strstr(out,"\"enabled\":false"));
    assert(phone_request(host,"GET","/api/profiles",NULL,token,"",out,sizeof(out))<=0);
    puts("phone sockets: opt-in, one-use pairing, attempt limit, origin, scoped save and revocation passed");
}
int main(void) {
    char out[8192];
    assert(loopback_host("localhost")); assert(loopback_host("127.0.0.1"));
    assert(!loopback_host("evil.example")); assert(!loopback_host("localhost.evil"));
    assert(!loopback_host("127.0.0.1.evil")); assert(!loopback_host("localhost:abc"));
    assert(!loopback_host("localhost:1")); assert(!loopback_host("127.0.0.1:1"));
    bind_failure=1; notification_errno=EBUSY; errno=0;
    assert(webui_start(capture_notification)==-1&&errno==EADDRINUSE);
    bind_failure=0; fail_pthread_create_call=pthread_create_calls+1; errno=0;
    assert(webui_start(capture_notification)==-1&&errno==EAGAIN);
    fail_pthread_create_call=pthread_create_calls+2;
    assert(webui_start(capture_notification)==0);
    assert(!g_tile_thread_started&&strstr(notification,"installer could not start"));
    assert(webui_stop()==0);
    fail_pthread_create_call=0; notification_errno=0;
    assert(webui_start(capture_notification)==0);
    struct sockaddr_in local; socklen_t len=sizeof(local);
    assert(getsockname(g_listener,(struct sockaddr*)&local,&len)==0);
    assert(ntohl(local.sin_addr.s_addr)==INADDR_LOOPBACK);
    assert(request("GET /api/phone HTTP/1.1\r\nHost: localhost\r\n\r\n",out,sizeof(out))==200);
    assert(strstr(out, "\"enabled\":false"));
    assert(request("POST /api/phone?on=1 HTTP/1.1\r\nHost: localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==403);
    assert(request("POST /api/phone/pair HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==403);

    {
        unsigned bound_port=(unsigned)ntohs(local.sin_port), other_port=bound_port==65535u?1u:bound_port+1u;
        char hostreq[192];
        snprintf(hostreq,sizeof(hostreq),"GET /api/status HTTP/1.1\r\nHost: localhost:%u\r\n\r\n",bound_port);
        assert(request(hostreq,out,sizeof(out))==200);
        snprintf(hostreq,sizeof(hostreq),"GET /api/status HTTP/1.1\r\nHost: localhost:%u\r\n\r\n",other_port);
        assert(request(hostreq,out,sizeof(out))==403);
    }
    assert(pthread_join(g_tile_thread,NULL)==0);g_tile_thread_started=0;
    assert(tile_requests==1 && tile_global_requests==0);
    assert(request("POST /api/gamehooks?hooks=1 HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==200);
    assert(hooks_toggle_calls == 1 && hooks_toggle_value == 1);
    assert(strstr(out,"toggle=1"));
    hooks_toggle_result = 1;
    assert(request("POST /api/gamehooks?hooks=0 HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==500);
    assert(hooks_toggle_calls == 2 && hooks_toggle_value == 0);
    hooks_toggle_result = 0;
    assert(request("POST /api/gamehooks?hooks=2 HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==400);
    assert(request("POST /api/dualsense?handoff=1 HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==200);
    assert(handoff_toggle_calls==1 && handoff_toggle_value==1 && strstr(out,"handoff=1"));
    handoff_toggle_result=1;
    assert(request("POST /api/dualsense?handoff=0 HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==500);
    assert(handoff_toggle_calls==2 && handoff_toggle_value==0);
    handoff_toggle_result=0;
    assert(request("POST /api/dualsense?handoff=2 HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==400);
    assert(request("POST /api/dualsense?on=1&handoff=1 HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==400);

    assert(request("POST /api/bridge?enable=1 HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==200);
    assert(bridge_toggle_calls==1 && bridge_toggle_value==1 && strstr(out,"bridge=1"));
    bridge_toggle_result=1;
    assert(request("POST /api/bridge?enable=0 HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==500);
    assert(bridge_toggle_calls==2 && bridge_toggle_value==0);
    bridge_toggle_result=0;
    assert(request("GET /api/bridge?enable=1 HTTP/1.1\r\nHost: localhost\r\n\r\n",out,sizeof(out))==400);
    assert(request("POST /api/bridge HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==200);
    assert(bridge_requests==1);

    assert(request("POST /api/dualsense?on=1 HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==403);
    assert(request("POST /api/dualsense?on=0 HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==200);

    assert(request("POST /api/gamehooks?input=0&vibration=1&audio=1&mode=2&hooks=1 HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==200);
    assert(hooks_toggle_calls==3 && hooks_toggle_value==1);

    assert(request("OPTIONS /api/status HTTP/1.1\r\nHost: localhost\r\n\r\n",out,sizeof(out))==204);
    assert(strstr(out,"Allow: GET, HEAD, OPTIONS"));
    assert(request("OPTIONS /api/pause HTTP/1.1\r\nHost: localhost\r\n\r\n",out,sizeof(out))==204);
    assert(strstr(out,"Allow: POST, OPTIONS"));
    assert(request("HEAD /api/status HTTP/1.1\r\nHost: localhost\r\n\r\n",out,sizeof(out))==200);
    assert(strstr(out,"Content-Length:") && !strstr(out,"\r\n\r\n{"));
    assert(request("POST /api/status HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==405);
    assert(strstr(out,"Allow: GET, HEAD, OPTIONS"));

    sc2_status_set_haptics(1, -1);
    haptic_enqueue_result = -1;
    assert(request("POST /api/haptic?kind=left HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==503);
    haptic_enqueue_result = 0;
    assert(request("POST /api/haptic?kind=left HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==200);
    sc2_status_set_haptics(0, -1);

    assert(request("POST /api/pause?on=1 HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==200);
    assert(request("POST /api/pause HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==400);
    assert(request("POST /api/override?id=default HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==200);
    assert(request("POST /api/profile?id=default HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Type: text/plain;charset=UTF-8\r\nContent-Length: 20\r\n\r\nname=Default\nA=CROSS",out,sizeof(out))==200);
    int mutations_before=mutations;
    assert(request("POST /api/delete?id=default HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==409);
    assert(request("POST /api/delete?id=game HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==200);
    assert(mutations==mutations_before+1);
    assert(request("GET /api/log HTTP/1.1\r\nHost: localhost\r\n\r\n",out,sizeof(out))==200);
    assert(request("GET /api/log?prev=2 HTTP/1.1\r\nHost: localhost\r\n\r\n",out,sizeof(out))==400);
    assert(request("GET /api/status? HTTP/1.1\r\nHost: localhost\r\n\r\n",out,sizeof(out))==400);

    assert(request("GET /api/status HTTP/1.1\r\nHost: localhost\r\n\r\n",out,sizeof(out))==200);
    assert(strstr(out,"X-Content-Type-Options: nosniff"));
    assert(request("GET / HTTP/1.1\r\nHost: localhost\r\n\r\n",out,sizeof(out))==200);
    assert(strstr(out,"X-Frame-Options: DENY"));
    strcpy(icon_fixture_path,"/tmp/sc-webui-icon-XXXXXX");
    int iconfd=mkstemp(icon_fixture_path);assert(iconfd>=0);assert(write(iconfd,"PNG",3)==3);assert(close(iconfd)==0);
    assert(request("GET /api/icon?id=default HTTP/1.1\r\nHost: localhost\r\n\r\n",out,sizeof(out))==200);
    assert(strstr(out,"Content-Type: image/png") && strstr(out,"X-Content-Type-Options: nosniff"));
    assert(unlink(icon_fixture_path)==0);
    strcpy(icon_fixture_path,"/tmp/sc-webui-icon-XXXXXX");
    iconfd=mkstemp(icon_fixture_path);assert(iconfd>=0);
    assert(ftruncate(iconfd,2*1024*1024+1)==0);assert(close(iconfd)==0);
    assert(request("GET /api/icon?id=default HTTP/1.1\r\nHost: localhost\r\n\r\n",out,sizeof(out))==500);
    assert(unlink(icon_fixture_path)==0);icon_fixture_path[0]=0;

    assert(request("GET /api/status HTTP/1.1\r\nHost: evil.example\r\n\r\n",out,sizeof(out))==403);
    assert(request("GET /api/status HTTP/1.1\r\nHost: evil.example\r\nOrigin: http://evil.example\r\n\r\n",out,sizeof(out))==403);
    assert(request("GET /api/status HTTP/1.1\r\nHost: 127.0.0.1.evil\r\n\r\n",out,sizeof(out))==403);
    assert(request("POST /api/settings-tile HTTP/1.1\r\nHost: localhost\r\nOrigin: null\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==403);

    assert(request("GET /api/status HTTP/1.1\r\nHost: localhost\r\nOrigin: http://evil.example\r\n\r\n",out,sizeof(out))==403);
    assert(request("POST /api/settings-tile HTTP/1.1\r\nHost: localhost\r\nContent-Length: 17\r\n\r\nINSTALL SCPS50001",out,sizeof(out))==403);
    assert(request("POST /api/settings-tile HTTP/1.1\r\nHost: localhost\r\nOrigin: http://evil.example\r\nContent-Type: text/plain;charset=UTF-8\r\nContent-Length: 17\r\n\r\nINSTALL SCPS50001",out,sizeof(out))==403);
    assert(request("GET /api/settings-tile HTTP/1.1\r\nHost: localhost\r\n\r\n",out,sizeof(out))==405);
    assert(request("POST /api/settings-tile HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Type: text/plain;charset=UTF-8\r\nContent-Length: 3\r\n\r\nBAD",out,sizeof(out))==400);
    assert(request("POST /api/settings-tile HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Type: text/plain;charset=UTF-8\r\nContent-Length: 17\r\n\r\nINSTALL SCPS50001",out,sizeof(out))==200);
    assert(tile_requests==2 && tile_global_requests==0);
    tile_result=SETTINGS_TILE_NEEDS_GLOBAL;
    assert(request("POST /api/settings-tile HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Type: text/plain;charset=UTF-8\r\nContent-Length: 17\r\n\r\nINSTALL SCPS50001",out,sizeof(out))==409);
    assert(tile_requests==3 && tile_global_requests==0);
    char confirmation[256];
    snprintf(confirmation,sizeof(confirmation),"POST /api/settings-tile HTTP/1.1\r\nHost: localhost\r\nOrigin: http://evil.example\r\nContent-Type: text/plain;charset=UTF-8\r\nContent-Length: %zu\r\n\r\n%s",sizeof(SETTINGS_TILE_CONFIRM_GLOBAL)-1,SETTINGS_TILE_CONFIRM_GLOBAL);
    assert(request(confirmation,out,sizeof(out))==403);
    snprintf(confirmation,sizeof(confirmation),"POST /api/settings-tile HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Type: text/plain;charset=UTF-8\r\nContent-Length: %zu\r\n\r\n%s",sizeof(SETTINGS_TILE_CONFIRM_GLOBAL)-1,SETTINGS_TILE_CONFIRM_GLOBAL);
    assert(request(confirmation,out,sizeof(out))==200);
    assert(tile_requests==4 && tile_global_requests==1);
    assert(request("POST /pair HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\nContent-Length: 0\r\n\r\n",out,sizeof(out))==404);
    assert(request("GET /does-not-exist HTTP/1.1\r\nHost: localhost\r\n\r\n",out,sizeof(out))==404);
    assert(request("GET /api/diagnostics?path=secrets HTTP/1.1\r\nHost: localhost\r\n\r\n",out,sizeof(out))==400);
    assert(request("GET /api/diagnostics HTTP/1.1\r\nHost: localhost\r\n\r\n",out,sizeof(out))==200);
    test_phone_access();
    int slow=connect_client();assert(send(slow,"G",1,0)==1);
    assert(request("GET /api/status HTTP/1.1\r\nHost: localhost\r\n\r\n",out,sizeof(out))==200);
    assert(webui_stop()==0);close(slow);assert(webui_stop()==0);
    assert(tile_requests==4 && tile_global_requests==1); /* Phone never enters installer. */
    tile_path_state=1; assert(webui_start(capture_notification)==0); assert(pthread_join(g_tile_thread,NULL)==0); g_tile_thread_started=0; assert(webui_stop()==0);
    assert(tile_requests==4); /* Existing title is never automatically replaced. */
    tile_path_state=2; assert(webui_start(capture_notification)==0); assert(pthread_join(g_tile_thread,NULL)==0); g_tile_thread_started=0; assert(webui_stop()==0);
    assert(tile_requests==4); /* Unknown access does not attempt installation. */
    tile_path_state=0; /* Platform lacks TitleDir and would need manual consent. */
    assert(webui_start(capture_notification)==0);assert(pthread_join(g_tile_thread,NULL)==0);g_tile_thread_started=0;
    assert(tile_requests==5 && tile_global_requests==1 && strstr(notification,"host registration fixture"));
    assert(request("GET /api/status HTTP/1.1\r\nHost: localhost\r\n\r\n",out,sizeof(out))==200);
    assert(webui_stop()==0);
    puts("loopback WebUI, host/origin policy, auto tile and shutdown checks passed");
    return 0;
}

int sc2_store_update(const char *id, sc2_profile_update_fn fn, void *context) {
 sc2_profile_t p; sc2_profile_default(&p); if(fn(&p,context))return -1; return sc2_store_save(id,&p);
}
int sc2_store_recover_default(void) { return -1; }
