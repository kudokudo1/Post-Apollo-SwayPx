#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include "wlr-layer-shell-unstable-v1-client-protocol.h"

struct fixture {
    struct wl_display *d;
    struct wl_compositor *compositor;
    struct wl_shm *shm;
    struct zwlr_layer_shell_v1 *shell;
    struct wl_surface *surface;
    struct zwlr_layer_surface_v1 *role;
    struct wl_buffer *buffer;
    bool configured, closed, accepting_configures;
};
static void global(void *data, struct wl_registry *r, uint32_t name,
        const char *iface, uint32_t version) {
    (void)version;
    struct fixture *f = data;
    if (!strcmp(iface, wl_compositor_interface.name))
        f->compositor = wl_registry_bind(r,name,&wl_compositor_interface,1);
    else if (!strcmp(iface, wl_shm_interface.name))
        f->shm = wl_registry_bind(r,name,&wl_shm_interface,1);
    else if (!strcmp(iface, zwlr_layer_shell_v1_interface.name))
        f->shell = wl_registry_bind(r,name,&zwlr_layer_shell_v1_interface,1);
}
static void removed(void *data, struct wl_registry *r, uint32_t name) {
    (void)data; (void)r; (void)name;
}
static const struct wl_registry_listener globals = {global,removed};
static void configured(void *data, struct zwlr_layer_surface_v1 *role,
        uint32_t serial, uint32_t width, uint32_t height) {
    struct fixture *f = data;
    /* A null-buffer commit resets layer-shell configure serials. Ignore
     * queued notifications belonging to the retired mapping. */
    if (!f->accepting_configures) return;
    assert(width==320 && height==240);
    zwlr_layer_surface_v1_ack_configure(role,serial);
    f->configured=true;
}
static void closed(void *data, struct zwlr_layer_surface_v1 *role) {
    (void)role; ((struct fixture *)data)->closed=true;
}
static const struct zwlr_layer_surface_v1_listener events={configured,closed};
static bool map(struct fixture *f) {
    f->configured=false;
    f->accepting_configures=true;
    zwlr_layer_surface_v1_set_size(f->role,320,240);
    zwlr_layer_surface_v1_set_anchor(f->role,
        ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP|ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT);
    zwlr_layer_surface_v1_set_margin(f->role,41,0,0,53);
    zwlr_layer_surface_v1_set_exclusive_zone(f->role,0);
    zwlr_layer_surface_v1_set_keyboard_interactivity(f->role,0);
    wl_surface_commit(f->surface);
    for (int i=0;i<30 && !f->configured && !f->closed;++i)
        if (wl_display_roundtrip(f->d)<0) return false;
    if (!f->configured || f->closed) return false;
    wl_surface_attach(f->surface,f->buffer,0,0);
    wl_surface_damage(f->surface,0,0,320,240);
    wl_surface_commit(f->surface);
    return wl_display_roundtrip(f->d)>=0;
}
int main(void) {
    alarm(60);
    if (!getenv("WAYLAND_SOCKET") || !getenv("CI") || strcmp(getenv("CI"),"true") ||
        !getenv("GITHUB_ACTIONS") || strcmp(getenv("GITHUB_ACTIONS"),"true")) return 2;
    struct fixture f={0};
    f.d=wl_display_connect(NULL);
    assert(f.d);
    struct wl_registry *r=wl_display_get_registry(f.d);
    assert(r && !wl_registry_add_listener(r,&globals,&f));
    assert(wl_display_roundtrip(f.d)>=0 && f.compositor && f.shm && f.shell);
    char name[1024];
    assert(snprintf(name,sizeof name,"%s/native-spatial-buffer-XXXXXX",getenv("XDG_RUNTIME_DIR"))<(int)sizeof name);
    int fd=mkstemp(name); assert(fd>=0); assert(unlink(name)==0);
    const int bytes=320*240*4;
    assert(ftruncate(fd,bytes)==0);
    uint32_t *p=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    assert(p!=MAP_FAILED);
    for(int i=0;i<320*240;++i) p[i]=0xff55ccaa;
    assert(munmap(p,bytes)==0);
    struct wl_shm_pool *pool=wl_shm_create_pool(f.shm,fd,bytes);
    f.buffer=wl_shm_pool_create_buffer(pool,0,320,240,320*4,WL_SHM_FORMAT_ARGB8888);
    wl_shm_pool_destroy(pool); close(fd);
    assert(f.buffer);
    f.surface=wl_compositor_create_surface(f.compositor);
    f.role=zwlr_layer_shell_v1_get_layer_surface(f.shell,f.surface,NULL,
        ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY,"ci-spatial-same-namespace");
    assert(f.role && !zwlr_layer_surface_v1_add_listener(f.role,&events,&f));
    assert(map(&f));
    printf("MAPPED %u %u\n",wl_proxy_get_id((struct wl_proxy *)f.surface),
        wl_proxy_get_id((struct wl_proxy *)f.role)); fflush(stdout);
    int cmd;
    while((cmd=getchar())!=EOF && cmd!='q') {
        if(cmd=='u') {
            assert(wl_display_roundtrip(f.d)>=0);
            f.accepting_configures=false;
            wl_surface_attach(f.surface,NULL,0,0);
            wl_surface_commit(f.surface);
            assert(wl_display_roundtrip(f.d)>=0);
            assert(wl_display_roundtrip(f.d)>=0);
            puts("UNMAPPED"); fflush(stdout);
        } else if(cmd=='m') {
            assert(map(&f));
            puts("REMAPPED"); fflush(stdout);
        }
    }
    zwlr_layer_surface_v1_destroy(f.role);
    wl_surface_destroy(f.surface);
    assert(wl_display_roundtrip(f.d)>=0);
    wl_display_disconnect(f.d);
    return 0;
}
