#define _GNU_SOURCE
#define WLR_USE_UNSTABLE
#include <wayland-server-core.h>
#include <wlr/types/wlr_layer_shell_v1.h>
#include "sway/projector_launch_custody.h"
#include <dlfcn.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/stat.h>
#include <unistd.h>
#include <sys/socket.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

enum { REGISTER=1, VERIFY=2, CLOSE=3, ACCEPT=1, NEED_MAP=2, WRONG_CLIENT=3, WRONG_ROOT=4, STALE=5 };
struct frame { uint32_t version, op, surface, open_epoch; };
static struct pa_projector_launch_custody owner;
static struct lease {
  struct wl_resource *root, *role;
  struct wlr_output *output;
  uint64_t epoch;
  uint32_t open_epoch;
  bool issued, invalid, open;
  struct wl_listener unmap, destroy;
} lease;
static struct wl_client *public_client;
static uint32_t public_surface;
static uint64_t private_epoch;

static void invalidate(void) {
 if(lease.issued && !lease.invalid) {
  wl_list_remove(&lease.unmap.link);
  wl_list_remove(&lease.destroy.link);
  lease.invalid=true;
  lease.root=NULL; lease.role=NULL; lease.output=NULL;
 }
}
static void on_gone(struct wl_listener *listener, void *p) { (void)listener;(void)p; invalidate(); }

static uint32_t adjudicate(struct wl_client *caller, struct frame request) {
 if(!pa_projector_launch_matches(&owner,caller,PA_PRIVATE_LAUNCH_PROJECTOR,private_epoch))
  return WRONG_CLIENT;
 if(request.version!=1 || (request.op!=REGISTER && request.op!=VERIFY && request.op!=CLOSE) || !request.surface || !request.open_epoch) return WRONG_ROOT;
 if(lease.issued && lease.invalid) return STALE;
 struct wl_resource *r=wl_client_get_object(caller,request.surface);
 if(!r || strcmp(wl_resource_get_class(r),"wl_surface")) return WRONG_ROOT;
 if(lease.issued && r!=lease.root) return WRONG_ROOT;
 struct wlr_surface *root=wlr_surface_from_resource(r);
 struct wlr_layer_surface_v1 *role=wlr_layer_surface_v1_try_from_wlr_surface(root);
 if(!role || !root->mapped || !role->output) return NEED_MAP;
 if(role->surface!=root || wl_resource_get_client(role->resource)!=caller ||
    role->current.layer!=ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY ||
    role->current.exclusive_zone!=0 ||
    role->current.keyboard_interactive==ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE)
  return WRONG_ROOT;
 if(lease.issued) {
  if(lease.epoch!=private_epoch || role->resource!=lease.role || role->output!=lease.output) {
   invalidate(); return STALE;
  }
  if(request.op==REGISTER) {
   if(lease.open) return request.open_epoch==lease.open_epoch?ACCEPT:STALE;
   if(request.open_epoch<=lease.open_epoch) return STALE;
   if(role->current.keyboard_interactive!=ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_ON_DEMAND)
    return NEED_MAP;
   lease.open_epoch=request.open_epoch;
   lease.open=true;
   return ACCEPT;
  }
  if(!lease.open || request.open_epoch!=lease.open_epoch) return STALE;
  if(request.op==CLOSE) lease.open=false;
  return ACCEPT;
 }
 if(request.op!=REGISTER) return WRONG_ROOT;
 lease.root=r;lease.role=role->resource;lease.output=role->output;lease.epoch=private_epoch;lease.issued=true;lease.open=true;lease.open_epoch=request.open_epoch;
 lease.unmap.notify=on_gone;lease.destroy.notify=on_gone;
 wl_signal_add(&root->events.unmap,&lease.unmap);wl_signal_add(&role->events.destroy,&lease.destroy);
 fprintf(stderr,"A2_NATIVE_LEASE_ACCEPTED root=%u role=%u epoch=%lu\n",request.surface,wl_resource_get_id(role->resource),(unsigned long)lease.epoch);
 return ACCEPT;
}
static int registration(int fd,uint32_t mask,void *p) {
 (void)p;
 if(!(mask&WL_EVENT_READABLE)) return 0;
 struct frame f; ssize_t n=recv(fd,&f,sizeof f,MSG_TRUNC);
 uint32_t code=n==(ssize_t)sizeof f ? adjudicate(owner.client,f) : WRONG_ROOT;
 if(n>0) send(fd,&code,sizeof code,MSG_NOSIGNAL);
 return 0;
}
static void trace(void *data,enum wl_protocol_logger_type dir,const struct wl_protocol_logger_message *m) {
 (void)data;
 if(dir!=WL_PROTOCOL_LOGGER_REQUEST||strcmp(wl_resource_get_class(m->resource),"zwlr_layer_shell_v1")||
   strcmp(m->message->name,"get_layer_surface")) return;
 struct wl_resource *r=(void*)m->arguments[1].o;
 struct wl_client *candidate=wl_resource_get_client(r);
 if(candidate!=owner.client) {
  public_client=candidate; public_surface=wl_resource_get_id(r);
 }
}
static pid_t actor_pid;
static struct wl_display *native_display;
static pid_t first_pid;
static int launch_fixture(void);
static void close_action_or_fail(posix_spawn_file_actions_t *actions, int fd, int dst, int *failure) {
 if(!*failure) *failure=posix_spawn_file_actions_adddup2(actions,fd,dst);
}
static bool validate_actor(void) {
 const char *dir=getenv("XDG_RUNTIME_DIR");
 struct stat runtime,cfg,exe;
 char cwd[4096],file[4096];
 if(!dir || !getcwd(cwd,sizeof cwd) || strcmp(cwd,dir) ||
    lstat(dir,&runtime)||!S_ISDIR(runtime.st_mode)||runtime.st_uid!=getuid()||(runtime.st_mode&0777)!=0700 ||
    snprintf(file,sizeof file,"%s/shell.qml",dir)>=(int)sizeof file ||
    lstat(file,&cfg)||!S_ISREG(cfg.st_mode)||cfg.st_uid!=getuid()||(cfg.st_mode&0777)!=0400 ||
    lstat("/usr/bin/quickshell",&exe)||!S_ISREG(exe.st_mode)||exe.st_uid!=0||(exe.st_mode&022)) return false;
 return true;
}
static void launch_actor(int wl_fd,int registration_fd) {
 const char *dir=getenv("XDG_RUNTIME_DIR");
 char actor_env[7][4200];
 // Move both descriptors above all fixed child slots; never replace source before dup.
 int a=fcntl(wl_fd,F_DUPFD_CLOEXEC,100), b=fcntl(registration_fd,F_DUPFD_CLOEXEC,100);
 if(a<0||b<0) abort();
 posix_spawn_file_actions_t act;
 if(posix_spawn_file_actions_init(&act)) abort();
 int error=0;
 close_action_or_fail(&act,a,3,&error);
 close_action_or_fail(&act,b,4,&error);
 if(!error) error=posix_spawn_file_actions_addclosefrom_np(&act,5);
 snprintf(actor_env[0],sizeof actor_env[0],"HOME=%s",dir);
 snprintf(actor_env[1],sizeof actor_env[1],"XDG_RUNTIME_DIR=%s",dir);
 snprintf(actor_env[2],sizeof actor_env[2],"XDG_CONFIG_HOME=%s",dir);
 snprintf(actor_env[3],sizeof actor_env[3],"XDG_CACHE_HOME=%s",dir);
 snprintf(actor_env[4],sizeof actor_env[4],"XDG_DATA_HOME=%s",dir);
 snprintf(actor_env[5],sizeof actor_env[5],"QML_IMPORT_PATH=%s",dir);
 snprintf(actor_env[6],sizeof actor_env[6],"PA_PROJECTOR_PRIVATE_PID=%ld",(long)getpid());
 char *args[]={"/usr/bin/quickshell","-p",(char*)dir,NULL};
 char *env[]={"PATH=/usr/bin:/bin","LANG=C.UTF-8","QT_QPA_PLATFORM=wayland",
  "QT_QUICK_BACKEND=software","WAYLAND_SOCKET=3","PA_PROJECTOR_NATIVE_REGISTRATION=4",
  "WAYLAND_DEBUG=client",actor_env[0],actor_env[1],actor_env[2],actor_env[3],actor_env[4],actor_env[5],actor_env[6],NULL};
 if(!error) error=posix_spawn(&actor_pid,args[0],&act,NULL,args,env);
 posix_spawn_file_actions_destroy(&act);
 close(a);close(b);close(wl_fd);close(registration_fd);
 if(error||actor_pid<=0) abort();
 first_pid=actor_pid;
 fprintf(stderr,"PROJECTOR_FIXED_CHILD PID=%ld PPID=%ld\n",(long)actor_pid,(long)getpid());
}
static int launch_fixture(void) {
 if(!getenv("PA_PRIVATE_LAUNCH_GATE")) return 7;
 if(first_pid) return 8;
 if(!validate_actor()) return 10;
 struct pa_projector_launch_reservation created;
 int side[2];
 if(!pa_projector_launch_reserve(&owner,native_display,PA_PRIVATE_LAUNCH_PROJECTOR,&created)||
    socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,side)) abort();
 private_epoch=created.epoch;
 if(!wl_event_loop_add_fd(wl_display_get_event_loop(native_display),side[0],WL_EVENT_READABLE,registration,NULL)) abort();
 launch_actor(created.child_fd,side[1]);
 return 9;
}

static int controls(int fd,uint32_t mask,void *p) {
 (void)p;
 if(!(mask&WL_EVENT_READABLE)) return 0;
 char cmd[64]; ssize_t n=recv(fd,cmd,sizeof cmd-1,0);
 if(n<=0) return 0;
 cmd[n]=0; uint32_t code=WRONG_ROOT;
 if(!strcmp(cmd,"launch")) {
  code=launch_fixture();
 } else if(!strcmp(cmd,"public")) {
  if(public_client) code=adjudicate(public_client,(struct frame){1,REGISTER,public_surface,1}); else code=NEED_MAP;
 } else if(!strcmp(cmd,"stale")) {
  if(lease.issued&&lease.invalid) code=STALE;
 }
 send(fd,&code,sizeof code,MSG_NOSIGNAL);
 return 0;
}
struct wl_display *wl_display_create(void) {
 struct wl_display *(*real)(void)=dlsym(RTLD_NEXT,"wl_display_create");
 struct wl_display *d=real();
 const char *key=getenv("PA_PRIVATE_REGISTRATION_FD"); if(!d||!key) abort();
 const int control=atoi(key); if(control<3) abort();
 native_display=d;
 if(!wl_event_loop_add_fd(wl_display_get_event_loop(d),control,WL_EVENT_READABLE,controls,NULL)||
    !wl_display_add_protocol_logger(d,trace,NULL)) abort();
 return d;
}
