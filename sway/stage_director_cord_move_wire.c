#include <drm_fourcc.h>
#include <string.h>
#include <wayland-server.h>
#include <wlr/types/wlr_buffer.h>
#include <wlr/types/wlr_compositor.h>
#include "sway/stage_director_cord_move_wire.h"
#include "post-apollo-cord-move-v1-protocol.h"

// This is deliberately not an always-published global or a move command.
// The owning seat adapter must provide native admission and atomic scene apply.
static struct {
	struct wl_global *global;
	struct wl_resource *manager, *session;
	struct wl_listener actor_unmap, staging_unmap;
	struct wl_listener actor_destroy, staging_destroy, client_destroy;
	struct sd_cord_wire_grant grant;
	struct sd_cord_move move;
	struct wlr_buffer *buffer;
	bool attached;
} wire;

static void failed(uint64_t serial, uint32_t reason) {
	if (wire.session) {
		post_apollo_cord_move_v1_send_failed(wire.session, serial >> 32, serial, reason);
	}
}

static bool same_owner(struct sd_cord_owner a, struct sd_cord_owner b) {
	return a.actor == b.actor && a.actor_surface == b.actor_surface &&
		a.lead_surface == b.lead_surface && a.peer == b.peer &&
		a.output == b.output && a.gesture == b.gesture &&
		a.actor_epoch == b.actor_epoch && a.lead_epoch == b.lead_epoch &&
		a.mate_revision == b.mate_revision;
}

static bool current(struct sd_cord_owner *owner, struct sd_cord_rect *shown) {
	return wire.global && wire.grant.actor->mapped && wire.grant.staging->mapped &&
		wire.grant.witness(wire.grant.ctx, owner, shown) &&
		same_owner(*owner, wire.grant.exact);
}

static void drop_buffer(void) {
	if (wire.buffer) wlr_buffer_unlock(wire.buffer);
	wire.buffer = NULL;
}

void sd_cord_wire_revoke(void) {
	if (!wire.global && !wire.attached) return;
	failed(wire.move.pending.serial, POST_APOLLO_CORD_MOVE_V1_FAILURE_REVOKED);
	if (wire.global) wl_global_destroy(wire.global);
	wire.global = NULL;
	if (wire.attached) {
		wl_list_remove(&wire.actor_unmap.link);
		wl_list_remove(&wire.staging_unmap.link);
		wl_list_remove(&wire.actor_destroy.link);
		wl_list_remove(&wire.staging_destroy.link);
		wl_list_remove(&wire.client_destroy.link);
		wire.attached = false;
	}
	drop_buffer();
	wire.session = NULL;
	wire.manager = NULL;
	(void)sd_cord_revoke(&wire.move, wire.grant.exact);
	memset(&wire.grant, 0, sizeof(wire.grant));
}

static void owner_lost(struct wl_listener *listener, void *data) {
	(void)listener;
	(void)data;
	sd_cord_wire_revoke();
}

static void session_destroyed(struct wl_resource *resource) {
	if (resource == wire.session) {
		wire.session = NULL;
		sd_cord_wire_revoke();
	}
}

static void manager_destroyed(struct wl_resource *resource) {
	if (resource == wire.manager) {
		wire.manager = NULL;
		sd_cord_wire_revoke();
	}
}

static void destroy(struct wl_client *client, struct wl_resource *resource) {
	(void)client;
	wl_resource_destroy(resource);
}

static void stage(struct wl_client *client, struct wl_resource *resource,
		uint32_t hi, uint32_t lo, struct wl_resource *buffer_resource) {
	uint64_t serial = ((uint64_t)hi << 32) | lo;
	struct sd_cord_owner owner;
	struct sd_cord_rect shown;
	if (wire.session != resource || client != wire.grant.peer) {
		post_apollo_cord_move_v1_send_failed(resource, hi, lo,
			POST_APOLLO_CORD_MOVE_V1_FAILURE_DENIED);
		return;
	}
	if (!current(&owner, &shown)) {
		sd_cord_wire_revoke();
		return;
	}
	if (wire.move.phase != SD_CORD_PROPOSED || serial != wire.move.pending.serial) {
		failed(serial, POST_APOLLO_CORD_MOVE_V1_FAILURE_STALE);
		return;
	}
	// Typed Wayland resource ownership alone isn't selection. Both the live
	// native grant and exact extents must have passed before we retain it.
	if (!buffer_resource || wl_resource_get_client(buffer_resource) != client) {
		failed(serial, POST_APOLLO_CORD_MOVE_V1_FAILURE_INVALID_BUFFER);
		return;
	}
	// The renderer initializes wlroots' wl_shm global. Ask the
	// native buffer for verified SHM attributes after acquiring its ref.
	struct wlr_buffer *buffer = wlr_buffer_try_from_resource(buffer_resource);
	struct wlr_shm_attributes shm;
	if (!buffer || !wlr_buffer_get_shm(buffer, &shm) ||
			shm.format != DRM_FORMAT_ARGB8888 ||
			buffer->width != (int)wire.grant.buffer_width ||
			buffer->height != (int)wire.grant.buffer_height ||
			shm.stride != (int)wire.grant.buffer_width * 4) {
		if (buffer) wlr_buffer_unlock(buffer);
		failed(serial, POST_APOLLO_CORD_MOVE_V1_FAILURE_INVALID_BUFFER);
		return;
	}
	struct sd_cord_frame prepared = wire.move.pending;
	prepared.buffer = (uintptr_t)buffer;
	if (!sd_cord_stage(&wire.move, prepared)) {
		wlr_buffer_unlock(buffer);
		failed(serial, POST_APOLLO_CORD_MOVE_V1_FAILURE_STALE);
		return;
	}
	wire.buffer = buffer;
	wire.grant.request_frame(wire.grant.ctx);
}

static const struct post_apollo_cord_move_v1_interface session_impl = {
	.stage = stage, .destroy = destroy,
};

static void create(struct wl_client *client, struct wl_resource *resource,
		uint32_t id, struct wl_resource *actor, struct wl_resource *staging) {
	struct sd_cord_owner owner;
	struct sd_cord_rect shown;
	struct wl_resource *session = wl_resource_create(client,
		&post_apollo_cord_move_v1_interface, 1, id);
	if (!session) { wl_client_post_no_memory(client); return; }
	wl_resource_set_implementation(session, &session_impl, NULL, session_destroyed);
	if (resource != wire.manager || client != wire.grant.peer || wire.session ||
			!current(&owner, &shown) || actor != wire.grant.actor->resource ||
			staging != wire.grant.staging->resource) {
		post_apollo_cord_move_v1_send_failed(session, 0, 0,
			POST_APOLLO_CORD_MOVE_V1_FAILURE_DENIED);
		return;
	}
	wire.session = session;
	uint64_t gen = wire.grant.exact.gesture;
	post_apollo_cord_move_v1_send_ready(session, gen >> 32, gen,
		wire.grant.buffer_width, wire.grant.buffer_height);
}

static const struct post_apollo_cord_move_manager_v1_interface manager_impl = {
	.create = create, .destroy = destroy,
};

static void bind(struct wl_client *client, void *data, uint32_t version, uint32_t id) {
	(void)data;
	if (version != 1 || client != wire.grant.peer || !wire.global || wire.manager) {
		wl_client_post_implementation_error(client, "Stage Director cord cohort unavailable");
		return;
	}
	wire.manager = wl_resource_create(client, &post_apollo_cord_move_manager_v1_interface, 1, id);
	if (!wire.manager) { wl_client_post_no_memory(client); return; }
	wl_resource_set_implementation(wire.manager, &manager_impl, NULL, manager_destroyed);
}

bool sd_cord_wire_is_global(const struct wl_global *global) {
	return global && wl_global_get_interface(global) ==
		&post_apollo_cord_move_manager_v1_interface;
}

bool sd_cord_wire_selected_client(const struct wl_client *client) {
	// wl_global_create advertises synchronously before the returned pointer
	// is assigned, so do not test wire.global here (matches WATCH pattern).
	return wire.attached && client && client == wire.grant.peer;
}

bool sd_cord_wire_offer(const struct sd_cord_wire_grant *grant) {
#ifdef SD_STAGE_DIRECTOR_CORD_MOVE_EXPERIMENT
	const bool experiment_enabled = true;
#else
	const bool experiment_enabled = false;
#endif
	if (!experiment_enabled || wire.global || !grant || !grant->display || !grant->peer ||
			!grant->actor || !grant->staging || grant->actor == grant->staging ||
			!grant->actor->mapped || !grant->staging->mapped ||
			grant->exact.actor_surface != (uintptr_t)grant->actor ||
			grant->exact.lead_surface != (uintptr_t)grant->staging ||
			grant->exact.peer != (uintptr_t)grant->peer ||
			wl_resource_get_client(grant->actor->resource) != grant->peer ||
			wl_resource_get_client(grant->staging->resource) != grant->peer ||
			!grant->witness || !grant->request_frame || grant->buffer_width == 0 ||
			grant->buffer_height == 0 || grant->buffer_width > 4096 ||
			grant->buffer_height > 4096 ||
			!sd_cord_arm(&wire.move, grant->exact, grant->extent, grant->shown)) {
		return false;
	}
	wire.grant = *grant;
	wire.actor_unmap.notify = owner_lost;
	wire.staging_unmap.notify = owner_lost;
	wire.actor_destroy.notify = owner_lost;
	wire.staging_destroy.notify = owner_lost;
	wire.client_destroy.notify = owner_lost;
	wl_signal_add(&grant->actor->events.unmap, &wire.actor_unmap);
	wl_signal_add(&grant->staging->events.unmap, &wire.staging_unmap);
	wl_signal_add(&grant->actor->events.destroy, &wire.actor_destroy);
	wl_signal_add(&grant->staging->events.destroy, &wire.staging_destroy);
	wl_client_add_destroy_listener(grant->peer, &wire.client_destroy);
	wire.attached = true;
	wire.global = wl_global_create(grant->display,
		&post_apollo_cord_move_manager_v1_interface, 1, NULL, bind);
	if (!wire.global) { sd_cord_wire_revoke(); return false; }
	return true;
}

bool sd_cord_wire_ready(void) {
	struct sd_cord_owner owner;
	struct sd_cord_rect shown;
	return wire.session && current(&owner, &shown);
}

bool sd_cord_wire_in_flight(void) {
	return wire.move.phase == SD_CORD_PROPOSED || wire.move.phase == SD_CORD_STAGED;
}

bool sd_cord_wire_propose(uint64_t serial, struct sd_cord_rect target) {
	struct sd_cord_owner owner;
	struct sd_cord_rect shown;
	if (!wire.session || !current(&owner, &shown)) {
		if (wire.session) sd_cord_wire_revoke();
		return false;
	}
	if (!sd_cord_propose(&wire.move, owner, serial, shown, target)) return false;
	drop_buffer();
	post_apollo_cord_move_v1_send_proposal(wire.session, serial >> 32, serial,
		shown.x, shown.y, target.x, target.y, target.width, target.height);
	return true;
}

bool sd_cord_wire_commit(sd_cord_install install, void *ctx) {
	struct sd_cord_owner owner;
	struct sd_cord_rect shown;
	if (!wire.buffer) return false;
	if (!current(&owner, &shown)) { sd_cord_wire_revoke(); return false; }
	uint64_t serial = wire.move.pending.serial;
	bool installed = sd_cord_commit(&wire.move, owner, serial, shown, install, ctx);
	if (!installed && wire.move.phase == SD_CORD_STAGED) {
		// Preflight failed before the gate could retire the staged serial.
		sd_cord_wire_revoke();
		return false;
	}
	if (installed && wire.session) {
		post_apollo_cord_move_v1_send_installed(wire.session, serial >> 32, serial);
	} else {
		failed(serial, POST_APOLLO_CORD_MOVE_V1_FAILURE_STALE);
	}
	drop_buffer(); // Scene retains its distinct lock only on successful install.
	return installed;
}
