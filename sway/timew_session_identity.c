/* Chromium 152 XX protocol trial. Identity only; never configure or move a window. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <poll.h>
#if defined(__linux__) && !defined(SO_PEERPIDFD)
/* Linux UAPI asm-generic/socket.h, introduced in Linux 6.5. */
#define SO_PEERPIDFD 77
#endif
#include <wayland-server-core.h>
#include <wlr/types/wlr_xdg_shell.h>
#include "sway/timew_session_identity.h"
#include "sway/timew_session_identity_store.h"
#include "xx-session-management-v1-protocol.h"
struct session {
	struct wl_list link;
	struct wl_resource *resource;
	struct wl_listener client_destroy;
	char id[33];
	bool client_gone;
};
struct binding {
	struct wl_list link;
	struct session *session;
	struct wlr_xdg_toplevel *toplevel;
	struct wl_listener destroy;
	struct wl_resource *resource;
	char name[11], identity[33], transfer[33];
	bool restore, registered;
};
static struct tw_identity_store store;
static struct wl_list sessions, bindings;
static struct wl_global *global;
static char *exe,*app;
static bool enabled;
static size_t binding_count;

bool timew_identity_global(const struct wl_global*g) {
	return g&&wl_global_get_interface(g)==&xx_session_manager_v1_interface;
}
bool timew_identity_peer(const struct wl_client *client) {
	if(!enabled||!client||!exe)return false;
	pid_t pid;uid_t uid;gid_t gid;
	wl_client_get_credentials(client,&pid,&uid,&gid);
	if(pid<=0||uid!=geteuid())return false;
#ifndef SO_PEERPIDFD
	return false;
#else
	int pidfd=-1;socklen_t len=sizeof(pidfd);
	if(getsockopt(wl_client_get_fd((struct wl_client *)client),SOL_SOCKET,SO_PEERPIDFD,&pidfd,&len)||len!=sizeof(pidfd)||pidfd<0)return false;
	struct pollfd lifetime={.fd=pidfd,.events=POLLIN};
	if(poll(&lifetime,1,0)!=0){close(pidfd);return false;}
	char path[64],resolved[4097];
	snprintf(path,sizeof(path),"/proc/%ld/exe",(long)pid);
	ssize_t n=readlink(path,resolved,sizeof(resolved)-1);
	bool ok=false;
	if(n>0&&n<(ssize_t)sizeof(resolved)-1){
		resolved[n]=0;struct stat running,expected;
		ok=!strcmp(resolved,exe)&&stat(path,&running)==0&&stat(exe,&expected)==0&&
			running.st_dev==expected.st_dev&&running.st_ino==expected.st_ino&&poll(&lifetime,1,0)==0;
	}
	close(pidfd);return ok;
#endif
}
static bool live_session(struct session*s,struct wl_client*client){
	return s&&s->resource&&wl_resource_get_client(s->resource)==client&&timew_identity_peer(client)&&store.healthy;
}
static struct binding *find_surface(struct wlr_xdg_toplevel*t) {
	struct binding*b;
	wl_list_for_each(b,&bindings,link)if(b->toplevel==t)return b;
	return NULL;
}
static bool name_live(struct session*s,const char*n,struct binding*except){
	struct binding*b;wl_list_for_each(b,&bindings,link)
		if(b!=except&&b->session==s&&b->registered&&!strcmp(b->name,n))return true;
	return false;
}
static void clear_binding(struct binding*b){
	if(b->resource)wl_resource_set_user_data(b->resource,NULL);
	wl_list_remove(&b->destroy.link);wl_list_remove(&b->link);binding_count--;free(b);
}
static void handle_toplevel_destroy(struct wl_listener*l,void*data){
	struct binding*b=wl_container_of(l,b,destroy);
	/* Actual protocol explicit toplevel destruction removes its name.
	 * Session/client/compositor teardown retires this listener first. */
	if(b->registered)tw_store_delete(&store,b->session->id,b->name);
	clear_binding(b);
}
static void drop_session_bindings(struct session*s){
	struct binding*b,*tmp;
	wl_list_for_each_safe(b,tmp,&bindings,link)if(b->session==s)clear_binding(b);
}
static void destroy_resource(struct wl_client*c,struct wl_resource*r){wl_resource_destroy(r);}
static void binding_resource_destroy(struct wl_resource*r){
	struct binding*b=wl_resource_get_user_data(r);if(b)b->resource=NULL;
}
static void remove_binding(struct wl_client*c,struct wl_resource*r){
	struct binding*b=wl_resource_get_user_data(r);
	if(b&&live_session(b->session,c)){
		/* Chromium 152 replaces the old name after its first configure.
		 * Only an unmapped exact native surface can carry this one-use
		 * affinity; removal of an already mapped or dummy surface revokes. */
		if(b->restore&&b->registered&&b->toplevel->app_id&&!strcmp(b->toplevel->app_id,app)&&b->toplevel->base->initialized&&
			!b->toplevel->base->surface->mapped)
			strcpy(b->transfer,b->identity);
		else b->transfer[0]=0;
		if(b->registered)tw_store_delete(&store,b->session->id,b->name);
		b->registered=false;b->identity[0]=0;b->name[0]=0;b->restore=false;
	}
	wl_resource_destroy(r);
}
static const struct xx_toplevel_session_v1_interface binding_impl={
	.destroy=destroy_resource,.remove=remove_binding,
};
static void track(struct wl_client*c,struct wl_resource*r,uint32_t id,struct wl_resource*tr,const char*n,bool restore){
	struct session*s=wl_resource_get_user_data(r);
	if(!live_session(s,c)){wl_client_post_implementation_error(c,"session identity unavailable");return;}
	struct wlr_xdg_toplevel*t=wlr_xdg_toplevel_from_resource(tr);
	/* An inert xdg object or another client's object never creates a record. */
	if(!t||wl_resource_get_client(tr)!=c||!tw_store_name(n)){
		wl_resource_post_error(r,XX_SESSION_V1_ERROR_NAME_IN_USE,"invalid identity");return;
	}
	if(restore&&t->base->initialized){
		wl_resource_post_error(r,XX_SESSION_V1_ERROR_ALREADY_MAPPED,"restore after initial commit");return;
	}
	struct binding*b=find_surface(t);
	if(name_live(s,n,b)||(b&&(b->session!=s||b->registered||b->resource))){
		wl_resource_post_error(r,XX_SESSION_V1_ERROR_NAME_IN_USE,"identity already in use");return;
	}
	if(!b){
		if(binding_count>=TW_MAX_WINDOWS){wl_resource_post_no_memory(r);return;}
		b=calloc(1,sizeof(*b));if(!b){wl_resource_post_no_memory(r);return;}
		b->session=s;b->toplevel=t;b->destroy.notify=handle_toplevel_destroy;
		wl_signal_add(&t->events.destroy,&b->destroy);wl_list_insert(&bindings,&b->link);binding_count++;
	}
	b->resource=wl_resource_create(c,&xx_toplevel_session_v1_interface,1,id);
	if(!b->resource){clear_binding(b);wl_client_post_no_memory(c);return;}
	wl_resource_set_implementation(b->resource,&binding_impl,b,binding_resource_destroy);
	/* The exact app id is checked on publication and admission. The Chromium
	 * dummy removes may omit app_id; allow only restore then remove on that
	 * authenticated browser connection and never publish an unbound receipt. */
	bool admitted=t->app_id&&!strcmp(t->app_id,app);
	const char *old=tw_store_lookup(&store,s->id,n);
	if(restore){
		b->restore=true;
		if(old){strcpy(b->identity,old);strcpy(b->name,n);b->registered=true;}
		/* No .restored event: no WM geometry was restored by this identity-only
		 * trial. The browser still completes its normal first configure. */
	}else if(admitted){
		/* Stale numeric name alone is never continuity for an ADD. */
		if(old&&!tw_store_delete(&store,s->id,n))return;
		const char*carry=b->transfer[0]?b->transfer:NULL;
		if(tw_store_add(&store,s->id,n,carry,b->identity)){
			strcpy(b->name,n);b->registered=true;
		}
		b->transfer[0]=0;
	}
}
static void add(struct wl_client*c,struct wl_resource*r,uint32_t id,struct wl_resource*t,const char*n){track(c,r,id,t,n,false);}
static void restore(struct wl_client*c,struct wl_resource*r,uint32_t id,struct wl_resource*t,const char*n){track(c,r,id,t,n,true);}
static void session_resource_destroy(struct wl_resource*r){
	struct session*s=wl_resource_get_user_data(r);if(!s)return;
	drop_session_bindings(s);if(!s->client_gone)wl_list_remove(&s->client_destroy.link);
	wl_list_remove(&s->link);free(s);
}
static void client_destroyed(struct wl_listener*l,void*data){
	struct session*s=wl_container_of(l,s,client_destroy);
	/* Connection retirement preserves durable names; all native resources
	 * become inert before their destruction callbacks can erase records. */
	s->client_gone=true;drop_session_bindings(s);
}
static void remove_session(struct wl_client*c,struct wl_resource*r){
	struct session*s=wl_resource_get_user_data(r);
	if(live_session(s,c))tw_store_delete_session(&store,s->id);
	wl_resource_destroy(r);
}
static const struct xx_session_v1_interface session_impl={
	.destroy=destroy_resource,.remove=remove_session,.add_toplevel=add,.restore_toplevel=restore,
};
static void get_session(struct wl_client*c,struct wl_resource*r,uint32_t id,uint32_t reason,const char*requested){
	if(!timew_identity_peer(c)||!store.healthy||reason<1||reason>3){wl_client_post_implementation_error(c,"session identity unavailable");return;}
	bool restored=tw_store_session(&store,requested);
	struct session*p;size_t count=0;
	wl_list_for_each(p,&sessions,link){
		count++;
		if(restored&&!strcmp(p->id,requested)){
			/* Never take a live browser's session over in this explicit trial. */
			if(wl_resource_get_client(p->resource)==c){
				wl_resource_post_error(r,XX_SESSION_MANAGER_V1_ERROR_IN_USE,"session in use");return;
			}
			restored=false;
		}
	}
	if(count>=TW_MAX_SESSIONS){wl_resource_post_no_memory(r);return;}
	struct session*s=calloc(1,sizeof(*s));if(!s){wl_resource_post_no_memory(r);return;}
	if(restored)strcpy(s->id,requested);
	else if(!tw_store_create(&store,s->id)){free(s);wl_client_post_implementation_error(c,"session identity store unavailable");return;}
	s->resource=wl_resource_create(c,&xx_session_v1_interface,1,id);
	if(!s->resource){free(s);wl_client_post_no_memory(c);return;}
	wl_resource_set_implementation(s->resource,&session_impl,s,session_resource_destroy);
	s->client_destroy.notify=client_destroyed;wl_client_add_destroy_listener(c,&s->client_destroy);
	wl_list_insert(&sessions,&s->link);
	if(restored)xx_session_v1_send_restored(s->resource);else xx_session_v1_send_created(s->resource,s->id);
}
static const struct xx_session_manager_v1_interface manager_impl={.destroy=destroy_resource,.get_session=get_session};
static void bind_manager(struct wl_client*c,void*data,uint32_t version,uint32_t id){
	if(!timew_identity_peer(c)){wl_client_post_implementation_error(c,"session identity peer unavailable");return;}
	struct wl_resource*r=wl_resource_create(c,&xx_session_manager_v1_interface,1,id);
	if(!r){wl_client_post_no_memory(c);return;}
	wl_resource_set_implementation(r,&manager_impl,NULL,NULL);
}
void timew_identity_init(struct wl_display*d){
	const char *flag=getenv("SWAYPX_TIMEW_XX_IDENTITY"),*dir=getenv("SWAYPX_TIMEW_XX_STATE_DIR");
	const char *x=getenv("SWAYPX_TIMEW_XX_CLIENT_EXE"),*a=getenv("SWAYPX_TIMEW_XX_APP_ID");
	if(!flag||strcmp(flag,"1")||!x||*x!='/'||!a||!*a)return;
	struct stat st;if(stat(x,&st)||!S_ISREG(st.st_mode)||(st.st_mode&022))return;
	/* Installed root-owned executable, or an explicitly isolated CI fixture.
	 * This remains a runtime continuity witness, not protected UC authority. */
	const char*ci=getenv("CI"),*gha=getenv("GITHUB_ACTIONS");
	if(st.st_uid!=0&&!(ci&&gha&&!strcmp(ci,"true")&&!strcmp(gha,"true")&&st.st_uid==geteuid()))return;
	exe=strdup(x);app=strdup(a);
	if(!exe||!app||!tw_store_open(&store,dir,app,exe)){free(exe);free(app);exe=app=NULL;return;}
	wl_list_init(&sessions);wl_list_init(&bindings);enabled=true;
	global=wl_global_create(d,&xx_session_manager_v1_interface,1,NULL,bind_manager);
	if(!global)timew_identity_finish();
}
void timew_identity_finish(void){
	if(!enabled)return;
	enabled=false;
	if(global)wl_global_destroy(global);
	global=NULL;
	struct session*s,*tmp;
	wl_list_for_each_safe(s,tmp,&sessions,link)wl_resource_destroy(s->resource);
	tw_store_close(&store);free(exe);free(app);exe=app=NULL;
}
const char *timew_identity_observe(struct wlr_xdg_toplevel*t){
	if(!enabled||!store.healthy||!t||!t->base->surface->mapped||!t->app_id||strcmp(t->app_id,app)||
		!timew_identity_peer(wl_resource_get_client(t->resource)))return NULL;
	struct binding*b=find_surface(t);
	if(!b||!b->registered||b->restore||!b->session||!b->session->resource)return NULL;
	const char*stored=tw_store_lookup(&store,b->session->id,b->name);
	return stored&&!strcmp(stored,b->identity)?b->identity:NULL;
}
