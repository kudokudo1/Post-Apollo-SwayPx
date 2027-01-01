#ifndef SWAY_TIMEW_SESSION_IDENTITY_H
#define SWAY_TIMEW_SESSION_IDENTITY_H
#include <stdbool.h>
struct wl_display;
struct wl_global;
struct wl_client;
struct wlr_xdg_toplevel;
void timew_identity_init(struct wl_display *display);
void timew_identity_finish(void);
bool timew_identity_global(const struct wl_global *global);
bool timew_identity_peer(const struct wl_client *client);
const char *timew_identity_observe(struct wlr_xdg_toplevel *toplevel);
#endif
