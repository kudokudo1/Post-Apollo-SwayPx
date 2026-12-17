#include <assert.h>
#include <stdbool.h>
#include <poll.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>
#include <wayland-server.h>
#include <wayland-client.h>
#include "post-apollo-company-vector-v1-client-protocol.h"
#include "sway/stage_director_company_vector_protocol.h"
#include "sway/stage_director_company_wire_policy.h"

struct fixture {
	struct wl_display *display;
	struct wl_client *host, *foreign;
	struct wl_resource *role, *surface, *foreign_surface;
	int host_fd, foreign_fd;
	bool host_current;
	uint64_t revision;
};

static struct wl_client *client_create(struct wl_display *display, int *fd) {
	int sv[2];
	assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
	struct wl_client *c = wl_client_create(display, sv[0]);
	assert(c);
	*fd = sv[1];
	return c;
}

static struct wl_resource *resource_create(struct wl_client *client) {
	struct wl_resource *r =
		wl_resource_create(client, &wl_surface_interface, 1, 0);
	assert(r);
	return r;
}

static bool observe_native_host(void *context,
		struct stage_director_rect *host, uint64_t *revision) {
	struct fixture *f = context;
	if (!f || !f->host_current) return false;
	*host = (struct stage_director_rect){0, 0, 1000, 700};
	*revision = f->revision;
	return true;
}

static void setup(struct fixture *f) {
	*f = (struct fixture){0};
	f->display = wl_display_create();
	assert(f->display);
	f->host = client_create(f->display, &f->host_fd);
	f->foreign = client_create(f->display, &f->foreign_fd);
	f->role = resource_create(f->host);
	f->surface = resource_create(f->host);
	f->foreign_surface = resource_create(f->foreign);
	f->host_current = true;
	f->revision = 1;
	stage_director_company_vector_protocol_init(f->display);
}

static void finish(struct fixture *f) {
	stage_director_company_vector_protocol_finish();
	wl_display_destroy_clients(f->display);
	if (f->host_fd >= 0) close(f->host_fd);
	if (f->foreign_fd >= 0) close(f->foreign_fd);
	wl_display_destroy(f->display);
}

static void check_no_authority(struct stage_director_company_wire_result r) {
	assert(!r.can_launch && !r.can_render && !r.can_clip &&
		!r.can_focus && !r.can_accept_input && !r.can_show_popup);
}

static void test_bounds_and_hidden(void) {
	const struct stage_director_rect host = {0, 0, 1000, 700};
	struct stage_director_company_wire_result r =
		stage_director_company_wire_check(true,true,host,
			(struct stage_director_rect){12,9,976,679},
			(struct stage_director_rect){200,110,650,450});
	assert(r.state == SD_COMPANY_WIRE_VIEWPORT_CANDIDATE);
	assert(r.geometry_candidate);
	assert(r.map_in_host.x == 212 && r.map_in_host.y == 119);
	assert(r.map_in_host.width == 650 && r.map_in_host.height == 450);
	check_no_authority(r);
	r = stage_director_company_wire_check(false,true,host,
		(struct stage_director_rect){12,9,976,679},
		(struct stage_director_rect){200,110,650,450});
	assert(r.state == SD_COMPANY_WIRE_DENIED);
	check_no_authority(r);
	r = stage_director_company_wire_check(true,false,host,
		(struct stage_director_rect){12,9,976,679},
		(struct stage_director_rect){200,110,650,450});
	assert(r.state == SD_COMPANY_WIRE_DENIED);
	check_no_authority(r);
	r = stage_director_company_wire_check(true,true,host,
		(struct stage_director_rect){0},
		(struct stage_director_rect){0});
	assert(r.state == SD_COMPANY_WIRE_HIDDEN);
	check_no_authority(r);
	r = stage_director_company_wire_check(true,true,host,
		(struct stage_director_rect){12,9,976,679},
		(struct stage_director_rect){0});
	assert(r.state == SD_COMPANY_WIRE_INVALID_GEOMETRY);
	check_no_authority(r);
	for(int i=0;i<4;i++) {
		struct stage_director_rect frame={12,9,976,679};
		struct stage_director_rect map={200,110,650,450};
		if(i==0)frame.x=-1;
		if(i==1)map.y=-1;
		if(i==2)frame.width=INT32_MAX;
		if(i==3)map.width=INT32_MAX;
		r=stage_director_company_wire_check(true,true,host,frame,map);
		assert(r.state == SD_COMPANY_WIRE_INVALID_GEOMETRY);
		check_no_authority(r);
	}
}

static void test_protected_publishing_and_lifetime(void) {
	struct fixture f;
	setup(&f);
	assert(!stage_director_company_vector_protocol_is_global(NULL));
	assert(!stage_director_company_vector_protocol_selected_client(f.host));
	assert(!stage_director_company_vector_protocol_publish(
		f.role, f.foreign_surface, observe_native_host, &f));
	assert(!stage_director_company_vector_protocol_publish(
		f.role, f.role, observe_native_host, &f));
	f.host_current=false;
	assert(!stage_director_company_vector_protocol_publish(
		f.role, f.surface, observe_native_host, &f));
	assert(!stage_director_company_vector_protocol_selected_client(f.host));
	f.host_current=true;
	assert(stage_director_company_vector_protocol_publish(
		f.role, f.surface, observe_native_host, &f));
	assert(stage_director_company_vector_protocol_selected_client(f.host));
	assert(!stage_director_company_vector_protocol_selected_client(f.foreign));
	/* M32a: selection alone is not a valid Company map rectangle. The
	 * viewport requires the same client's bound protocol, a live intent,
	 * and its explicit, validated report. Foreign and unbound callers
	 * must see zeroed snapshots, never stale renderer geometry. */
	struct stage_director_company_viewport_snapshot viewport = {
		.candidate_only = true,
	};
	assert(!stage_director_company_vector_protocol_viewport_snapshot(
		f.host, &viewport));
	assert(!viewport.candidate_only && !viewport.map_in_host.width);
	viewport.candidate_only = true;
	assert(!stage_director_company_vector_protocol_viewport_snapshot(
		f.foreign, &viewport));
	assert(!viewport.candidate_only && !viewport.map_in_host.width);
	assert(!stage_director_company_vector_protocol_publish(
		f.role, f.surface, observe_native_host, &f));
	/* Destroy exact host wl_surface. Revocation must occur before reused
	 * Wayland client and new resource can act as the old selection. */
	wl_resource_destroy(f.surface);
	assert(!stage_director_company_vector_protocol_selected_client(f.host));
	f.surface=resource_create(f.host);
	assert(stage_director_company_vector_protocol_publish(
		f.role, f.surface, observe_native_host, &f));
	wl_resource_destroy(f.role);
	assert(!stage_director_company_vector_protocol_selected_client(f.host));
	f.role=resource_create(f.host);
	assert(stage_director_company_vector_protocol_publish(
		f.role, f.surface, observe_native_host, &f));
	stage_director_company_vector_protocol_revoke();
	assert(!stage_director_company_vector_protocol_selected_client(f.host));
	viewport.candidate_only = true;
	assert(!stage_director_company_vector_protocol_viewport_snapshot(
		f.host, &viewport));
	assert(!viewport.candidate_only && !viewport.map_in_host.width);
	stage_director_company_vector_protocol_revoke();
	finish(&f);
}

/* Only these two socketpair clients participate. No compositor, device,
 * window, launch, or scene test hooks are introduced. */
struct client_receipt {
	uint32_t advertised, removed, name, version;
	uint32_t results, status;
	uint64_t epoch, revision;
};

static bool company_filter(const struct wl_client *client,
		const struct wl_global *global, void *data) {
	(void)data;
	return !stage_director_company_vector_protocol_is_global(global) ||
		stage_director_company_vector_protocol_selected_client(
			(struct wl_client *)client);
}

static void record_global(void *data, struct wl_registry *registry,
		uint32_t name, const char *interface, uint32_t version) {
	(void)registry;
	struct client_receipt *r = data;
	if (!strcmp(interface, post_apollo_company_vector_v1_interface.name)) {
		r->advertised++;
		r->name = name;
		r->version = version;
	}
}

static void record_remove(void *data, struct wl_registry *registry,
		uint32_t name) {
	(void)registry;
	struct client_receipt *r = data;
	if (r->advertised && name == r->name) r->removed++;
}

static const struct wl_registry_listener registry_listener = {
	.global = record_global,
	.global_remove = record_remove,
};

static void record_result(void *data, struct post_apollo_company_vector_v1 *vector,
		uint32_t status, uint32_t epoch_hi, uint32_t epoch_lo,
		uint32_t revision_hi, uint32_t revision_lo) {
	(void)vector;
	struct client_receipt *r = data;
	r->results++;
	r->status = status;
	r->epoch = ((uint64_t)epoch_hi << 32) | epoch_lo;
	r->revision = ((uint64_t)revision_hi << 32) | revision_lo;
}

static void record_birth(void *data, struct post_apollo_company_vector_v1 *vector,
		uint32_t status) {
	(void)data;
	(void)vector;
	(void)status;
	assert(!"unexpected child authority result");
}

static const struct post_apollo_company_vector_v1_listener vector_listener = {
	.result = record_result,
	.birth_result = record_birth,
};

static void sync_done(void *data, struct wl_callback *callback,
		uint32_t serial) {
	(void)serial;
	*(bool *)data = true;
	wl_callback_destroy(callback);
}

static void receipt_roundtrip(struct fixture *f, struct wl_display *client) {
	bool done = false;
	struct wl_callback *callback = wl_display_sync(client);
	assert(callback);
	const struct wl_callback_listener listener = { .done = sync_done };
	assert(wl_callback_add_listener(callback, &listener, &done) == 0);
	assert(wl_display_flush(client) >= 0);
	assert(wl_event_loop_dispatch(wl_display_get_event_loop(f->display), 0) == 0);
	wl_display_flush_clients(f->display);

	/* Everything covered by sync is already flushed. Bound the wait so
	 * missing callbacks fail the fixture instead of hanging CI. */
	for (int attempt = 0; !done && attempt < 3; ++attempt) {
		struct pollfd socket = { .fd = wl_display_get_fd(client), .events = POLLIN };
		assert(wl_display_dispatch_pending(client) >= 0);
		if (done) break;
		assert(poll(&socket, 1, 1000) == 1 && (socket.revents & POLLIN));
		assert(wl_display_dispatch(client) >= 0);
	}
	assert(done);
}

static void test_selected_client_wire_receipt(void) {
	struct fixture f;
	setup(&f);
	f.revision = 7;
	wl_display_set_global_filter(f.display, company_filter, NULL);
	struct wl_display *host = wl_display_connect_to_fd(f.host_fd);
	struct wl_display *foreign = wl_display_connect_to_fd(f.foreign_fd);
	assert(host && foreign);
	f.host_fd = f.foreign_fd = -1; /* client display owns both descriptors */
	struct client_receipt h = {0}, other = {0};
	struct wl_registry *host_registry = wl_display_get_registry(host);
	struct wl_registry *foreign_registry = wl_display_get_registry(foreign);
	assert(host_registry && foreign_registry);
	assert(wl_registry_add_listener(host_registry, &registry_listener, &h) == 0);
	assert(wl_registry_add_listener(foreign_registry, &registry_listener, &other) == 0);
	receipt_roundtrip(&f, host);
	receipt_roundtrip(&f, foreign);
	assert(h.advertised == 0 && other.advertised == 0);

	assert(stage_director_company_vector_protocol_publish(f.role, f.surface,
		observe_native_host, &f));
	receipt_roundtrip(&f, host);
	receipt_roundtrip(&f, foreign);
	assert(h.advertised == 1 && h.version == 2 && other.advertised == 0);
	struct post_apollo_company_vector_v1 *vector = wl_registry_bind(host_registry,
		h.name, &post_apollo_company_vector_v1_interface, 2);
	assert(vector && post_apollo_company_vector_v1_add_listener(
		vector, &vector_listener, &h) == 0);
	receipt_roundtrip(&f, host);

	/* Request only passive observation: this generated wire method starts
	 * no process and cannot lease, place, render or focus any map actor. */
	post_apollo_company_vector_v1_launch_intent(vector,
		POST_APOLLO_COMPANY_VECTOR_V1_MODE_OFFLINE);
	receipt_roundtrip(&f, host);
	assert(h.results == 1 &&
		h.status == POST_APOLLO_COMPANY_VECTOR_V1_STATUS_LAUNCH_CANDIDATE &&
		h.epoch != 0 && h.revision == 7);
	const uint64_t epoch = h.epoch;
	post_apollo_company_vector_v1_report_viewport(vector,
		12, 9, 976, 679, 200, 110, 650, 450);
	receipt_roundtrip(&f, host);
	assert(h.results == 2 &&
		h.status == POST_APOLLO_COMPANY_VECTOR_V1_STATUS_VIEWPORT_CANDIDATE &&
		h.epoch == epoch && h.revision == 7);
	struct stage_director_company_viewport_snapshot viewport = {0};
	assert(stage_director_company_vector_protocol_viewport_snapshot(
		f.host, &viewport));
	assert(viewport.candidate_only && viewport.host_revision == 7 &&
		viewport.selection_epoch == epoch && viewport.intent_sequence > 0 &&
		viewport.native_host_client_ref == (uintptr_t)f.host);
	assert(viewport.map_in_host.x == 212 && viewport.map_in_host.y == 119 &&
		viewport.map_in_host.width == 650 && viewport.map_in_host.height == 450);
	assert(!stage_director_company_vector_protocol_viewport_snapshot(
		f.foreign, &viewport) && !viewport.candidate_only);

	/* The compositor-owned surface lifetime, not the client voluntarily
	 * closing its proxy, revokes the selected global and the geometry. */
	wl_resource_destroy(f.surface);
	receipt_roundtrip(&f, host);
	receipt_roundtrip(&f, foreign);
	assert(h.removed == 1 && other.advertised == 0 && other.removed == 0);
	assert(!stage_director_company_vector_protocol_selected_client(f.host));
	assert(!stage_director_company_vector_protocol_viewport_snapshot(
		f.host, &viewport) && !viewport.candidate_only && !viewport.map_in_host.width);
	post_apollo_company_vector_v1_report_viewport(vector,
		12, 9, 976, 679, 200, 110, 650, 450);
	receipt_roundtrip(&f, host);
	assert(h.results == 3 && h.status == POST_APOLLO_COMPANY_VECTOR_V1_STATUS_DENIED &&
		h.epoch == 0 && h.revision == 0);

	post_apollo_company_vector_v1_destroy(vector);
	wl_registry_destroy(host_registry);
	wl_registry_destroy(foreign_registry);
	wl_display_disconnect(host);
	wl_display_disconnect(foreign);
	finish(&f);
	puts("SD_COMPANY_M23_WIRE PASS selected_bind=1 receipt=1 exact_rect=1 foreign_invisible=1 revoke=1 stale_denied=1");
}

int main(void) {
	test_bounds_and_hidden();
	test_protected_publishing_and_lifetime();
	test_selected_client_wire_receipt();
	puts("STAGE_DIRECTOR_COMPANY_M23: PASS native selected client, resource revocation, no authority");
	return 0;
}
