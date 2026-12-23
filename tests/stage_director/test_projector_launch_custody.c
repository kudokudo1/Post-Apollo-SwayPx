#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>
#include <wayland-client-core.h>
#include "sway/projector_launch_custody.h"

int main(void) {
	struct wl_display *server = wl_display_create();
	assert(server);
	struct pa_projector_launch_custody custody = {0};
	struct pa_projector_launch_reservation child = {.child_fd = -1};
	assert(!pa_projector_launch_matches(&custody, NULL, PA_PRIVATE_LAUNCH_PROJECTOR, 0));
	assert(!pa_projector_launch_reserve(&custody, server, 0, &child));
	assert(child.child_fd == -1 && child.epoch == 0);
	assert(pa_projector_launch_reserve(&custody, server, PA_PRIVATE_LAUNCH_PROJECTOR, &child));
	assert(child.epoch == 1 && (fcntl(child.child_fd, F_GETFD) & FD_CLOEXEC));
	assert(fcntl(wl_client_get_fd(custody.client), F_GETFD) & FD_CLOEXEC);
	assert(!pa_projector_launch_reserve(&custody, server, PA_PRIVATE_LAUNCH_PROJECTOR, &child));
	assert(child.epoch == 1);
	struct wl_display *client_side = wl_display_connect_to_fd(child.child_fd);
	assert(client_side);
	assert(pa_projector_launch_matches(&custody, custody.client, PA_PRIVATE_LAUNCH_PROJECTOR, 1));
	assert(!pa_projector_launch_matches(&custody, custody.client, 0, 1));
	assert(!pa_projector_launch_matches(&custody, custody.client, PA_PRIVATE_LAUNCH_PROJECTOR, 2));

	int other_fd[2];
	assert(!socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, other_fd));
	struct wl_client *ordinary = wl_client_create(server, other_fd[0]);
	assert(ordinary);
	assert(!pa_projector_launch_matches(&custody, ordinary, PA_PRIVATE_LAUNCH_PROJECTOR, 1));
	wl_client_destroy(ordinary);
	close(other_fd[1]);

	/* A spontaneous client disconnect must retire the identity. */
	wl_display_disconnect(client_side);
	assert(wl_event_loop_dispatch(wl_display_get_event_loop(server), 0) == 0);
	assert(custody.client == NULL && custody.epoch == 1);
	assert(pa_projector_launch_reserve(&custody, server, PA_PRIVATE_LAUNCH_PROJECTOR, &child));
	assert(!pa_projector_launch_matches(&custody, custody.client, PA_PRIVATE_LAUNCH_PROJECTOR, 1));
	assert(pa_projector_launch_matches(&custody, custody.client, PA_PRIVATE_LAUNCH_PROJECTOR, 2));
	pa_projector_launch_retire(&custody);
	assert(custody.client == NULL && custody.epoch == 2);
	close(child.child_fd);
	custody.epoch = UINT64_MAX;
	assert(!pa_projector_launch_reserve(&custody, server, PA_PRIVATE_LAUNCH_PROJECTOR, &child));
	wl_display_destroy(server);
	puts("Projector launch custody PASS (real Wayland client, one role, no grant or input)");
	return 0;
}
