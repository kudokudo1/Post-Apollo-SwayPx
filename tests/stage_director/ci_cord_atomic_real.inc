/* Real disposable Wayland actor admission. Source remains runner-only. */
#include <unistd.h>
#include "sway/layers.h"

static struct {
	struct sway_container *actor;
	struct wlr_surface *actor_surface, *lead_surface;
	struct wlr_buffer *observed;
	struct sd_cord_move move;
	struct sd_cord_owner owner;
	struct wlr_scene_tree *tree;
	struct wlr_scene_buffer *mirrored;
	struct sway_output *output;
	unsigned step;
	struct wl_listener actor_unmap, lead_unmap, output_destroy;
	struct wl_event_source *timer;
	bool retired;
} native_cord_ci;

static bool native_cord_peer(struct wlr_surface *surface, long expected) {
	pid_t pid = 0;
	uid_t uid = 0;
	if (!surface || !surface->resource || expected <= 1) return false;
	wl_client_get_credentials(wl_resource_get_client(surface->resource), &pid, &uid, NULL);
	return pid == expected && uid == getuid();
}

struct native_cord_search { long pid; struct sway_container *match; unsigned count; };
static void native_cord_find_actor(struct sway_container *c, void *data) {
	struct native_cord_search *find = data;
	if (!c->node.destroying && c->view && c->view->type == SWAY_VIEW_XDG_SHELL &&
			container_is_floating(c) && native_cord_peer(c->view->surface, find->pid)) {
		find->match = c;
		find->count++;
	}
}

static struct sd_cord_rect native_cord_pose(struct sway_container *c, struct sway_output *o) {
	return (struct sd_cord_rect){c->current.x - o->lx, c->current.y - o->ly,
		c->current.width, c->current.height};
}

// The run is idle and fixed-size: no configure wait is permitted in this
// disposable fixture. Any surprise aborts before it can paint a split frame.
static bool native_cord_place(struct sway_container *c, struct sway_output *o,
		struct sd_cord_rect target) {
	if (server.queued_transaction || server.pending_transaction) return false;
	c->animation_state.seat_is_moving_float = true;
	container_floating_move_to(c, target.x + o->lx, target.y + o->ly);
	transaction_commit_dirty();
	c->animation_state.seat_is_moving_float = false;
	struct sd_cord_rect now = native_cord_pose(c,o);
	if (server.queued_transaction || now.x != target.x || now.y != target.y ||
			now.width != target.width || now.height != target.height) abort();
	return true;
}

static int native_cord_schedule(void *data) {
	(void)data;
	wlr_output_schedule_frame(native_cord_ci.output->wlr_output);
	wl_event_source_timer_update(native_cord_ci.timer, 20);
	return 0;
}

static void native_cord_forget(struct wl_listener *listener, void *data) {
	(void)listener;
	(void)data;
	wl_list_remove(&native_cord_ci.actor_unmap.link);
	wl_list_remove(&native_cord_ci.lead_unmap.link);
	wl_list_remove(&native_cord_ci.output_destroy.link);
	if (native_cord_ci.timer) wl_event_source_remove(native_cord_ci.timer);
	if (native_cord_ci.tree) wlr_scene_node_destroy(&native_cord_ci.tree->node);
	if (native_cord_ci.observed) wlr_buffer_unlock(native_cord_ci.observed);
	(void)sd_cord_revoke(&native_cord_ci.move, native_cord_ci.owner);
	memset(&native_cord_ci, 0, sizeof(native_cord_ci));
	native_cord_ci.retired = true;
}

static bool native_cord_apply(void *data, const struct sd_cord_frame *f) {
	(void)data;
	if (!native_cord_place(native_cord_ci.actor, native_cord_ci.output, f->to)) return false;
	wlr_scene_buffer_set_buffer(native_cord_ci.mirrored, (struct wlr_buffer *)f->buffer);
	return true;
}

static void native_cord_before_scene(struct sway_output *output, const char *peers) {
	if (native_cord_ci.retired) return;
	FILE *input = fopen(peers, "r");
	if (!input) return;
	long actor_pid = 0, lead_pid = 0;
	int fields = fscanf(input, "%ld %ld", &actor_pid, &lead_pid);
	fclose(input);
	if (fields != 2 || actor_pid <= 1 || lead_pid <= 1 || actor_pid == lead_pid) return;
	struct sway_layer_surface *lead = NULL, *layer;
	unsigned found = 0;
	wl_list_for_each(layer, &output->layer_surfaces, link) {
		if (!layer->mapped || !native_cord_peer(layer->layer_surface->surface, lead_pid)) continue;
		if (strcmp(layer->layer_surface->namespace, "post-apollo-ci-cord-buffer")) continue;
		wlr_scene_node_set_enabled(&layer->scene->tree->node, false);
		lead = layer;
		found++;
	}
	// Hide exact source before first draw; never hide or admit a same-name spoof.
	struct native_cord_search find = {.pid = actor_pid};
	root_for_each_container(native_cord_find_actor, &find);
	struct sway_container *actor = find.match;
	bool exact = found == 1 && find.count == 1 && actor &&
		actor->current.workspace && actor->current.workspace->output == output;
	struct wlr_surface *surface = exact ? lead->layer_surface->surface : NULL;
	if (native_cord_ci.actor && (!exact || native_cord_ci.actor != actor ||
			native_cord_ci.actor_surface != actor->view->surface ||
			native_cord_ci.lead_surface != surface || native_cord_ci.output != output)) {
		abort(); // CI only: no late frame after losing exact lifetime.
	}
	if (!exact || !surface->buffer || surface->current.width != 224 ||
			surface->current.height != 133) return;
	struct wlr_buffer *committed = &surface->buffer->base;
	const struct sd_cord_rect old = {60, 50, 50, 24}, next = {60, 100, 50, 24};
	if (!native_cord_ci.actor) {
		struct sd_cord_rect actual = native_cord_pose(actor, output);
		if (actual.width != old.width || actual.height != old.height ||
				!native_cord_place(actor, output, old)) return;
		native_cord_ci.actor = actor;
		native_cord_ci.actor_surface = actor->view->surface;
		native_cord_ci.lead_surface = surface;
		native_cord_ci.output = output;
		native_cord_ci.tree = wlr_scene_tree_create(root->layers.popup);
		if (!native_cord_ci.tree) abort();
		wlr_scene_node_set_position(&native_cord_ci.tree->node, output->lx, output->ly);
		native_cord_ci.mirrored = wlr_scene_buffer_create(native_cord_ci.tree, committed);
		if (!native_cord_ci.mirrored) abort();
		native_cord_ci.observed = wlr_buffer_lock(committed);
		native_cord_ci.actor_unmap.notify = native_cord_forget;
		native_cord_ci.lead_unmap.notify = native_cord_forget;
		native_cord_ci.output_destroy.notify = native_cord_forget;
		wl_signal_add(&actor->view->surface->events.unmap, &native_cord_ci.actor_unmap);
		wl_signal_add(&surface->events.unmap, &native_cord_ci.lead_unmap);
		wl_signal_add(&output->wlr_output->events.destroy, &native_cord_ci.output_destroy);
		native_cord_ci.timer = wl_event_loop_add_timer(wl_display_get_event_loop(server.wl_display),
			native_cord_schedule, NULL);
		if (!native_cord_ci.timer) abort();
		wl_event_source_timer_update(native_cord_ci.timer, 20);
		native_cord_ci.owner = (struct sd_cord_owner){
			.actor=(uintptr_t)actor, .actor_surface=(uintptr_t)actor->view->surface,
			.lead_surface=(uintptr_t)surface, .peer=(uintptr_t)&native_cord_ci,
			.output=(uintptr_t)output, .gesture=1, .actor_epoch=1, .lead_epoch=1, .mate_revision=1,
		};
		if (!sd_cord_arm(&native_cord_ci.move, native_cord_ci.owner,
				(struct sd_cord_rect){0,0,224,140}, old)) abort();
		sway_log(SWAY_INFO, "SD_CORD_ATOMIC_NATIVE step=0");
	}
	input = fopen(getenv("POST_APOLLO_CI_CORD_STEP"), "r");
	if (!input) return;
	unsigned step = 0;
	int scanned = fscanf(input, "%u", &step);
	fclose(input);
	if (scanned != 1 || step != native_cord_ci.step + 1 || step > 4) return;
	if (step == 1) {
		if (!sd_cord_propose(&native_cord_ci.move, native_cord_ci.owner, 1, old, next)) abort();
	} else if (step == 2) {
		// Delayed layer commit: previous real actor and mirrored wire must stay.
		if (committed != native_cord_ci.observed) abort();
	} else {
		// No buffer, or same old buffer, is not staged readiness.
		if (committed == native_cord_ci.observed) return;
		struct sd_cord_rect from = step == 3 ? old : next;
		struct sd_cord_rect to = step == 3 ? next : old;
		uint64_t serial = step == 3 ? 1 : 2;
		if (step == 4 && !sd_cord_propose(&native_cord_ci.move, native_cord_ci.owner,
				serial, from, to)) abort();
		struct wlr_buffer *staged = wlr_buffer_lock(committed);
		if (!sd_cord_stage(&native_cord_ci.move, (struct sd_cord_frame){
				native_cord_ci.owner, serial, from, to, (uintptr_t)staged}) ||
				!sd_cord_commit(&native_cord_ci.move, native_cord_ci.owner,
					serial, native_cord_pose(actor, output), native_cord_apply, NULL)) abort();
		wlr_buffer_unlock(native_cord_ci.observed);
		native_cord_ci.observed = staged;
	}
	native_cord_ci.step = step;
	sway_log(SWAY_INFO, "SD_CORD_ATOMIC_NATIVE step=%u", step);
	if (step == 4) { (void)sd_cord_release(&native_cord_ci.move, native_cord_ci.owner); }
}
