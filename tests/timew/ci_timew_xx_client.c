/* Actual Wayland client for the Chromium 152 remove/add migration sequence. */
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"
#include "xx-session-management-v1-client-protocol.h"
static struct wl_compositor *compositor;
static struct wl_shm *shm;
static struct xdg_wm_base *wm;
static struct xx_session_manager_v1 *manager;
static struct xx_session_v1 *session;
static struct wl_buffer *buffer;
static bool restoring, ready;
static char sid[128];
struct window {struct wl_surface *wl;struct xdg_surface *xdg;struct xdg_toplevel*top;
	struct xx_toplevel_session_v1 *identity;const char*old,*next;bool drawn;};
static void ping(void*d,struct xdg_wm_base*w,uint32_t serial){xdg_wm_base_pong(w,serial);}
static const struct xdg_wm_base_listener wm_listener={.ping=ping};
static void global(void*d,struct wl_registry*r,uint32_t name,const char*interface,uint32_t version){
	if(!strcmp(interface,"wl_compositor"))compositor=wl_registry_bind(r,name,&wl_compositor_interface,1);
	else if(!strcmp(interface,"wl_shm"))shm=wl_registry_bind(r,name,&wl_shm_interface,1);
	else if(!strcmp(interface,"xdg_wm_base"))wm=wl_registry_bind(r,name,&xdg_wm_base_interface,1);
	else if(!strcmp(interface,"xx_session_manager_v1"))manager=wl_registry_bind(r,name,&xx_session_manager_v1_interface,1);
}
static void global_remove(void*d,struct wl_registry*r,uint32_t name){}
static const struct wl_registry_listener registry_listener={.global=global,.global_remove=global_remove};
static void created(void*d,struct xx_session_v1*s,const char*id){
	assert(!restoring);assert(strlen(id)==32);strcpy(sid,id);ready=true;
}
static void restored(void*d,struct xx_session_v1*s){assert(restoring);ready=true;}
static void replaced(void*d,struct xx_session_v1*s){abort();}
static const struct xx_session_v1_listener session_listener={.created=created,.restored=restored,.replaced=replaced};
static void toplevel_configure(void*d,struct xdg_toplevel*t,int32_t w,int32_t h,struct wl_array*states){}
static void toplevel_close(void*d,struct xdg_toplevel*t){exit(0);}
static const struct xdg_toplevel_listener top_listener={.configure=toplevel_configure,.close=toplevel_close};
static void surface_configure(void*d,struct xdg_surface*s,uint32_t serial){
	struct window*w=d;xdg_surface_ack_configure(s,serial);
	if(w->drawn)return;
	if(restoring)xx_toplevel_session_v1_remove(w->identity);
	w->identity=xx_session_v1_add_toplevel(session,w->top,w->next);
	wl_surface_attach(w->wl,buffer,0,0);
	wl_surface_damage(w->wl,0,0,320,200);
	wl_surface_commit(w->wl);w->drawn=true;
}
static const struct xdg_surface_listener surface_listener={.configure=surface_configure};
static void open_window(struct window*w,const char*title,const char*old,const char*next){
	w->old=old;w->next=next;w->wl=wl_compositor_create_surface(compositor);
	w->xdg=xdg_wm_base_get_xdg_surface(wm,w->wl);xdg_surface_add_listener(w->xdg,&surface_listener,w);
	w->top=xdg_surface_get_toplevel(w->xdg);xdg_toplevel_add_listener(w->top,&top_listener,w);
	xdg_toplevel_set_title(w->top,title);xdg_toplevel_set_app_id(w->top,"pa-timew-xx-ci");
	if(restoring)w->identity=xx_session_v1_restore_toplevel(session,w->top,old);
	wl_surface_commit(w->wl);
}
int main(int argc,char **argv){
	assert(argc==3||argc==2);bool denied=argc==2&&!strcmp(argv[1],"denied");
	restoring=!strcmp(argv[1],"restore");
	struct wl_display*d=wl_display_connect(NULL);assert(d);
	struct wl_registry*r=wl_display_get_registry(d);wl_registry_add_listener(r,&registry_listener,NULL);
	assert(wl_display_roundtrip(d)>=0);
	if(denied){assert(!manager);wl_display_disconnect(d);return 0;}
	assert(manager&&wm&&compositor&&shm);
	xdg_wm_base_add_listener(wm,&wm_listener,NULL);
	if(restoring){FILE*f=fopen(argv[2],"r");assert(f&&fscanf(f,"%32s",sid)==1);fclose(f);}
	session=xx_session_manager_v1_get_session(manager,XX_SESSION_MANAGER_V1_REASON_LAUNCH,restoring?sid:NULL);
	xx_session_v1_add_listener(session,&session_listener,NULL);
	assert(wl_display_roundtrip(d)>=0&&ready);
	if(!restoring){FILE*f=fopen(argv[2],"w");assert(f);fprintf(f,"%s\n",sid);fclose(f);}
	char file[]="/tmp/pa-timew-xx-render.XXXXXX";int fd=mkstemp(file);assert(fd>=0);unlink(file);
	size_t size=320*200*4;assert(ftruncate(fd,size)==0);
	unsigned int*pix=mmap(NULL,size,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);assert(pix!=MAP_FAILED);
	for(size_t i=0;i<size/4;i++)pix[i]=0xff513081U;
	struct wl_shm_pool*pool=wl_shm_create_pool(shm,fd,size);
	buffer=wl_shm_pool_create_buffer(pool,0,320,200,320*4,WL_SHM_FORMAT_ARGB8888);
	wl_shm_pool_destroy(pool);close(fd);
	struct window a={0},b={0};
	open_window(&a,"XX fixture A","11",restoring?"21":"11");
	open_window(&b,"XX fixture B","12",restoring?"22":"12");
	while(wl_display_dispatch(d)>=0){}
	return 0;
}
