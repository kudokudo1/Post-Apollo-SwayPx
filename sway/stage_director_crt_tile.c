#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <wayland-server-core.h>
#include "sway/commands.h"
#include "sway/config.h"
#include "sway/input/input-manager.h"
#include "sway/input/seat.h"
#include "sway/tree/arrange.h"
#include "sway/tree/container.h"
#include "sway/tree/root.h"
#include "sway/tree/view.h"
#include "sway/stage_director_crt_tile.h"

#define CRT_LIMIT 16
/* A bounded native owner registry. These are ordinary Sway layout units,
 * not grants attached to Wayland globals or titles. Only the exact
 * supervisor-admitted native pair can enter the registry. */
struct crt_pair {
	struct sway_container *group,*host,*guest;
	struct sway_view *host_view,*guest_view;
	struct wlr_surface *host_surface,*guest_surface;
	struct wl_client *host_client,*guest_client;
};
static struct crt_pair pairs[CRT_LIMIT];

static bool known(struct crt_pair *p) {
	return p->group && p->host && p->guest &&
		!p->group->node.destroying && !p->host->node.destroying &&
		!p->guest->node.destroying && p->host->view==p->host_view &&
		p->guest->view==p->guest_view && p->host_view->surface==p->host_surface &&
		p->guest_view->surface==p->guest_surface &&
		p->host_surface && p->guest_surface &&
		wl_resource_get_client(p->host_surface->resource)==p->host_client &&
		wl_resource_get_client(p->guest_surface->resource)==p->guest_client &&
		p->host->pending.parent==p->group && p->guest->pending.parent==p->group &&
		p->group->pending.children->length==2;
}

struct sway_container *stage_director_crt_unit(struct sway_container *con) {
	if(!con)return NULL;
	for(int i=0;i<CRT_LIMIT;i++)
		if(known(&pairs[i]) && (con==pairs[i].host || con==pairs[i].guest))
			return pairs[i].group;
	return con;
}

bool stage_director_crt_is_unit(struct sway_container *con) {
	for(int i=0;i<CRT_LIMIT;i++)
		if(con==pairs[i].group && known(&pairs[i]))return true;
	return false;
}

void stage_director_crt_container_lost(struct sway_container *con) {
	for(int i=0;i<CRT_LIMIT;i++)
		if(pairs[i].group && (con==pairs[i].group || con==pairs[i].host || con==pairs[i].guest))
			memset(&pairs[i],0,sizeof(pairs[i]));
}

void stage_director_crt_view_lost(struct sway_view *view) {
	for(int i=0;i<CRT_LIMIT;i++)
		if(pairs[i].group && (view==pairs[i].host_view || view==pairs[i].guest_view))
			memset(&pairs[i],0,sizeof(pairs[i]));
}

void stage_director_crt_aperture(int w,int h,struct wlr_box *box) {
	int pct=(int)((int64_t)w*100/1390);
	if((int64_t)h*100/830<pct)pct=(int)((int64_t)h*100/830);
	if(pct>100)pct=100;
	if(pct<1)pct=1;
	int inset=(30*pct+50)/100,side=(210*pct+50)/100,deck=(220*pct+50)/100;
	box->x=inset;box->y=inset;
	box->width=w-side-2*inset;box->height=h-deck-2*inset;
	if(box->width<1)box->width=1;
	if(box->height<1)box->height=1;
}

bool stage_director_crt_pending(struct sway_container *group) {
	for(int i=0;i<CRT_LIMIT;i++) {
		struct crt_pair *p=&pairs[i];
		if(group!=p->group || !known(p))continue;
		struct wlr_box a;
		stage_director_crt_aperture(group->pending.width,group->pending.height,&a);
		p->host->pending.x=group->pending.x;p->host->pending.y=group->pending.y;
		p->host->pending.width=group->pending.width;p->host->pending.height=group->pending.height;
		p->guest->pending.x=group->pending.x+a.x;p->guest->pending.y=group->pending.y+a.y;
		p->guest->pending.width=a.width;p->guest->pending.height=a.height;
		arrange_container(p->host);arrange_container(p->guest);
		return true;
	}
	return false;
}

bool stage_director_crt_scene(struct sway_container *group,
		struct sway_container **host,struct sway_container **guest) {
	for(int i=0;i<CRT_LIMIT;i++) {
		struct crt_pair *p=&pairs[i];
		if(group!=p->group || !known(p) || !group->current.children ||
		   group->current.children->length!=2 ||
		   group->current.children->items[0]!=p->host ||
		   group->current.children->items[1]!=p->guest)continue;
		*host=p->host;*guest=p->guest;return true;
	}
	return false;
}

static bool by_id(struct sway_container *con,void *data) {
	return con && !con->node.destroying && con->node.id==*(size_t *)data;
}
static bool number(const char *s,size_t *out) {
	if(!s || !*s || strspn(s,"0123456789")!=strlen(s))return false;
	errno=0; char *end=NULL; unsigned long long n=strtoull(s,&end,10);
	if(errno || *end || !n || n>SIZE_MAX)return false;
	*out=(size_t)n;return true;
}
static bool native(struct sway_container *c,size_t pid) {
	if(!c || c->node.destroying || !c->view || !c->view->surface ||
		!c->view->surface->resource || !c->pending.workspace ||
		c->pending.fullscreen_mode!=FULLSCREEN_NONE || c->scratchpad ||
		!view_get_shell(c->view) || strcmp(view_get_shell(c->view),"xdg_shell"))return false;
	struct wl_client *client=wl_resource_get_client(c->view->surface->resource);
	pid_t p;uid_t u;gid_t g;
	wl_client_get_credentials(client,&p,&u,&g);
	return p>0 && (size_t)p==pid && u==getuid() && (size_t)c->view->pid==pid;
}

struct cmd_results *cmd_stage_director_crt(int argc,char **argv) {
	if(!config->active || config->reading)return cmd_results_new(CMD_FAILURE,"CRT native runtime only");
	if(argc==1 && !strcmp(argv[0],"capability"))return cmd_results_new(CMD_SUCCESS,NULL);
	if(argc!=6 || strcmp(argv[0],"pair") || strlen(argv[1])!=16 ||
		strspn(argv[1],"0123456789abcdef")!=16)
		return cmd_results_new(CMD_INVALID,"Expected CRT pair token host-id guest-id host-pid guest-pid");
	size_t hi,gi,hp,gp;
	if(!number(argv[2],&hi)||!number(argv[3],&gi)||!number(argv[4],&hp)||!number(argv[5],&gp)||hi==gi||hp==gp)
		return cmd_results_new(CMD_FAILURE,"Invalid CRT actor identity");
	struct sway_container *h=root_find_container(by_id,&hi),*g=root_find_container(by_id,&gi);
	char title[64],app[64];snprintf(title,sizeof(title),"Post Apollo CRT %s",argv[1]);
	snprintf(app,sizeof(app),"post-apollo-crt-daily-%s",argv[1]);
	if(!native(h,hp)||!native(g,gp)||!view_get_title(h->view)||!view_get_app_id(g->view)||
	   strcmp(view_get_title(h->view),title)||strcmp(view_get_app_id(g->view),app)||
	   h->pending.workspace!=g->pending.workspace||container_is_floating_or_child(h)||
	   stage_director_crt_unit(h)!=h||stage_director_crt_unit(g)!=g)
		return cmd_results_new(CMD_FAILURE,"Exact CRT actors refused");
	struct crt_pair *p=NULL;
	for(int i=0;i<CRT_LIMIT;i++)if(!pairs[i].group){p=&pairs[i];break;}
	if(!p)return cmd_results_new(CMD_FAILURE,"CRT tile capacity");
	struct sway_workspace *ws=h->pending.workspace;
	struct sway_container *old_parent=g->pending.parent;
	struct sway_container *group=container_create(NULL);
	if(!group)return cmd_results_new(CMD_FAILURE,"CRT tile allocation");
	group->pending.x=h->pending.x;group->pending.y=h->pending.y;
	group->pending.width=h->pending.width;group->pending.height=h->pending.height;
	group->pending.layout=L_HORIZ;
	container_replace(h,group);
	container_add_child(group,h);container_add_child(group,g);
	if(old_parent && old_parent!=group)container_reap_empty(old_parent);
	h->pending.border=g->pending.border=B_NONE;
	h->pending.border_thickness=g->pending.border_thickness=0;
	view_set_tiled(h->view,true);view_set_tiled(g->view,true);
	*p=(struct crt_pair){group,h,g,h->view,g->view,h->view->surface,g->view->surface,
		wl_resource_get_client(h->view->surface->resource),wl_resource_get_client(g->view->surface->resource)};
	struct sway_seat *seat=input_manager_current_seat();
	seat_set_raw_focus(seat,&group->node);seat_set_focus(seat,&g->node);
	arrange_workspace(ws);
	return cmd_results_new(CMD_SUCCESS,NULL);
}
