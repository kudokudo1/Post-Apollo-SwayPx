#include <sys/socket.h>
#include <unistd.h>
#include "sway/projector_launch_custody.h"

static void client_destroyed(struct wl_listener *listener, void *data) {
	struct pa_projector_launch_custody *owner = wl_container_of(listener, owner, destroy);
	wl_list_remove(&listener->link);
	wl_list_init(&listener->link);
	owner->client = NULL;
}

bool pa_projector_launch_reserve(
		struct pa_projector_launch_custody *owner, struct wl_display *display,
		enum pa_private_launch_role role, struct pa_projector_launch_reservation *out) {
	if (!owner || !display || !out || owner->client || owner->epoch == UINT64_MAX ||
			role != PA_PRIVATE_LAUNCH_PROJECTOR) {
		return false;
	}
	int pair[2];
	if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair) != 0) {
		return false;
	}
	struct wl_client *client = wl_client_create(display, pair[0]);
	if (!client) {
		close(pair[0]);
		close(pair[1]);
		return false;
	}
	owner->client = client;
	owner->epoch++;
	owner->destroy.notify = client_destroyed;
	wl_client_add_destroy_listener(client, &owner->destroy);
	*out = (struct pa_projector_launch_reservation){.child_fd = pair[1], .epoch = owner->epoch};
	return true;
}

bool pa_projector_launch_matches(
		const struct pa_projector_launch_custody *owner, const struct wl_client *client,
		enum pa_private_launch_role role, uint64_t epoch) {
	return owner && client && owner->client == client &&
		role == PA_PRIVATE_LAUNCH_PROJECTOR && epoch && owner->epoch == epoch;
}

void pa_projector_launch_retire(struct pa_projector_launch_custody *owner) {
	if (owner && owner->client) {
		wl_client_destroy(owner->client);
	}
}
