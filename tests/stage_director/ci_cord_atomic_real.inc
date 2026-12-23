/* Real disposable Wayland actor admission. Source remains runner-only. */
#include <unistd.h>
#include <math.h>
#include "sway/layers.h"

static struct {
	struct sway_container *actor;
	struct wlr_surface *actor_surface, *lead_surface;
	struct wlr_buffer *observed;
	struct sd_cord_move move;
	struct sd_cord_owner owner;
	struct wlr_scene_tree *tree, *old_actor;
	struct wlr_scene_buffer *mirrored;
	struct sway_output *output;
	unsigned step;
	struct wl_listener actor_unmap, lead_unmap, output_destroy;
	struct wl_event_source *timer;
	bool retired, seat_moved;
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

// Use the same retained-buffer pattern as the Social resize backstop,
// but outside the moving actor tree: the old module and complete old wire
// remain the only visible output cohort until both replacements are ready.
struct native_cord_copy {
	struct wlr_scene_tree *tree;
	unsigned copied;
	bool failed;
};
static bool native_cord_reject_input(struct wlr_scene_buffer *buffer,
		double *sx, double *sy) {
	(void)buffer;
	(void)sx;
	(void)sy;
	return false;
}
static void native_cord_copy_buffer(struct wlr_scene_buffer *source,
		int x, int y, void *data) {
	struct native_cord_copy *copy = data;
	if (copy->failed || !source->buffer) return;
	struct wlr_scene_buffer *node = wlr_scene_buffer_create(copy->tree, source->buffer);
	if (!node) { copy->failed = true; return; }
	wlr_scene_node_set_position(&node->node, x, y);
	wlr_scene_buffer_set_dest_size(node, source->dst_width, source->dst_height);
	wlr_scene_buffer_set_opaque_region(node, &source->opaque_region);
	wlr_scene_buffer_set_opacity(node, source->opacity);
	wlr_scene_buffer_set_filter_mode(node, source->filter_mode);
	wlr_scene_buffer_set_transfer_function(node, source->transfer_function);
	wlr_scene_buffer_set_primaries(node, source->primaries);
	wlr_scene_buffer_set_source_box(node, &source->src_box);
	wlr_scene_buffer_set_transform(node, source->transform);
	wlr_scene_buffer_set_corner_radii(node, source->corners);
	node->point_accepts_input = native_cord_reject_input;
	copy->copied++;
}

static bool native_cord_hold_actor(void) {
	struct sway_view *view = native_cord_ci.actor->view;
	int x, y, parent_x, parent_y;
	if (native_cord_ci.old_actor ||
			!wlr_scene_node_coords(&view->content_tree->node, &x, &y) ||
			!wlr_scene_node_coords(&native_cord_ci.tree->node, &parent_x, &parent_y))
		return false;
	struct wlr_scene_tree *old = wlr_scene_tree_create(native_cord_ci.tree);
	if (!old) return false;
	/* Keep the retained actor below the wire, just like the original XDG. */
	wlr_scene_node_place_below(&old->node, &native_cord_ci.mirrored->node);
	struct native_cord_copy copy = {.tree=old};
	wlr_scene_node_set_position(&old->node, x-parent_x, y-parent_y);
	wlr_scene_node_for_each_buffer(&view->content_tree->node, native_cord_copy_buffer, &copy);
	if (copy.failed || !copy.copied) {
		wlr_scene_node_destroy(&old->node);
		return false;
	}
	native_cord_ci.old_actor = old;
	wlr_scene_node_set_enabled(&view->scene_tree->node, false);
	return true;
}

static void native_cord_reveal_inside_frame(void) {
	if (!native_cord_ci.old_actor) return;
	wlr_scene_node_set_enabled(&native_cord_ci.actor->view->scene_tree->node, true);
	wlr_scene_node_destroy(&native_cord_ci.old_actor->node);
	native_cord_ci.old_actor = NULL;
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
	struct sd_cord_rect actual = native_cord_pose(native_cord_ci.actor, native_cord_ci.output);
	if (native_cord_ci.old_actor) {
		if (actual.x != f->to.x || actual.y != f->to.y ||
				actual.width != f->to.width || actual.height != f->to.height)
			return false;
	} else if (!native_cord_place(native_cord_ci.actor, native_cord_ci.output, f->to)) return false;
	wlr_scene_buffer_set_buffer(native_cord_ci.mirrored, (struct wlr_buffer *)f->buffer);
	native_cord_reveal_inside_frame();
	return true;
}

// Called only by the disposable production-seatop source overlay. Other
// actors and non-CI compositors have no path through this test seam.
bool sd_ci_native_cord_motion(struct sway_container *actor, double x, double y);
bool sd_ci_native_cord_motion(struct sway_container *actor, double x, double y) {
	if (!actor || actor != native_cord_ci.actor ||
			native_cord_ci.step != 1 || native_cord_ci.move.phase != SD_CORD_PROPOSED)
		return false;
	if (!native_cord_ci.seat_moved) {
		const struct sd_cord_rect to = native_cord_ci.move.pending.to;
		if (!isfinite(x) || !isfinite(y) ||
				fabs(x-native_cord_ci.output->lx-to.x) > .5 ||
				fabs(y-native_cord_ci.output->ly-to.y) > .5 ||
				!native_cord_hold_actor() ||
				!native_cord_place(actor, native_cord_ci.output, to)) abort();
		wlr_scene_node_set_enabled(&actor->view->scene_tree->node, false);
		native_cord_ci.seat_moved = true;
		sway_log(SWAY_INFO, "SD_CORD_ATOMIC_NATIVE exact seatop held old pixels");
	}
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
	if (native_cord_ci.old_actor)
		wlr_scene_node_set_enabled(&actor->view->scene_tree->node, false);
	if (scanned != 1 || step != native_cord_ci.step + 1 || step > 6) return;
	if (step == 1) {
		if (!sd_cord_propose(&native_cord_ci.move, native_cord_ci.owner, 1, old, next)) abort();
	} else if (step == 2) {
		// Intentionally move the actual XDG transaction ahead of its wire.
		// Only the retained XDG pixels and old wire may be seen in this frame.
		if (!native_cord_ci.seat_moved) return;
		if (committed != native_cord_ci.observed || !native_cord_ci.old_actor ||
				native_cord_pose(actor, output).y != next.y) abort();
		sway_log(SWAY_INFO, "SD_CORD_ATOMIC_NATIVE held old pixels with native current y=%d",
			native_cord_pose(actor, output).y);
	} else if (step == 5) {
		// Start a second hidden-movement trial, then drop it instead of
		// revealing a target for which the client never supplies a wire.
		if (!sd_cord_propose(&native_cord_ci.move, native_cord_ci.owner, 3, old, next) ||
				!native_cord_hold_actor() || !native_cord_place(actor, output, next)) abort();
		wlr_scene_node_set_enabled(&actor->view->scene_tree->node, false);
	} else if (step == 6) {
		if (!native_cord_ci.old_actor || committed != native_cord_ci.observed ||
				!native_cord_place(actor, output, old)) abort();
		(void)sd_cord_release(&native_cord_ci.move, native_cord_ci.owner);
		(void)sd_cord_revoke(&native_cord_ci.move, native_cord_ci.owner);
		native_cord_reveal_inside_frame();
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
					serial, from, native_cord_apply, NULL)) abort();
		wlr_buffer_unlock(native_cord_ci.observed);
		native_cord_ci.observed = staged;
	}
	native_cord_ci.step = step;
	sway_log(SWAY_INFO, "SD_CORD_ATOMIC_NATIVE step=%u", step);
}
