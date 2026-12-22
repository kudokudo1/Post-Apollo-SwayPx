#ifndef SWAY_STAGE_DIRECTOR_CORD_MOVE_WIRE_H
#define SWAY_STAGE_DIRECTOR_CORD_MOVE_WIRE_H

#include "sway/stage_director_cord_move.h"

struct wl_client;
struct wl_display;
struct wl_global;
struct wl_resource;
struct wlr_surface;

// Only a compositor-owned selection/seat adapter may offer a grant. Never
// call this based on app id/title, namespace, app-reported port data, or PID.
struct sd_cord_wire_grant {
	struct wl_display *display;
	struct wl_client *peer;
	struct wlr_surface *actor, *staging;
	struct sd_cord_owner exact;
	struct sd_cord_rect extent, shown;
	// First gate is SHM on a scale-one normal-transform output only.
	unsigned buffer_width, buffer_height;
	// Revalidate effective output/roles/mapping/mate + return exact live pose.
	bool (*witness)(void *ctx, struct sd_cord_owner *owner,
		struct sd_cord_rect *shown);
	void (*request_frame)(void *ctx);
	void *ctx;
};

bool sd_cord_wire_offer(const struct sd_cord_wire_grant *grant);
bool sd_cord_wire_is_global(const struct wl_global *global);
bool sd_cord_wire_selected_client(const struct wl_client *client);
bool sd_cord_wire_ready(void);
bool sd_cord_wire_in_flight(void);
bool sd_cord_wire_propose(uint64_t serial, struct sd_cord_rect target);
bool sd_cord_wire_commit(sd_cord_install install, void *ctx);
void sd_cord_wire_revoke(void);

#endif
