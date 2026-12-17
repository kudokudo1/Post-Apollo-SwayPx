#ifndef SWAY_PROJECTOR_LAUNCH_CUSTODY_H
#define SWAY_PROJECTOR_LAUNCH_CUSTODY_H
#include <stdbool.h>
#include <stdint.h>
#include <wayland-server-core.h>

/* Compositor-internal transport reservation only. No global or config/IPC
 * entry point; no window/keyboard/motion authority is conferred. */
enum pa_private_launch_role {
	PA_PRIVATE_LAUNCH_PROJECTOR = 1,
};
struct pa_projector_launch_custody {
	struct wl_client *client;
	struct wl_listener destroy;
	uint64_t epoch;
};
struct pa_projector_launch_reservation {
	int child_fd;
	uint64_t epoch;
};
/* Zero-initialize owner, keep it on compositor thread, and retire before free.
 * Caller owns the returned close-on-exec child_fd. On exec it must explicitly
 * pass this FD only to the reviewed Projector-capable actor; close in parent. */
bool pa_projector_launch_reserve(
	struct pa_projector_launch_custody *owner, struct wl_display *display,
	enum pa_private_launch_role role, struct pa_projector_launch_reservation *out);
bool pa_projector_launch_matches(
	const struct pa_projector_launch_custody *owner, const struct wl_client *client,
	enum pa_private_launch_role role, uint64_t epoch);
void pa_projector_launch_retire(struct pa_projector_launch_custody *owner);
#endif
