/* Disposable-runner fixture. Included only by the CI source overlay. */
#include <drm_fourcc.h>
#include <stdio.h>
#include <wlr/interfaces/wlr_buffer.h>
#include <wlr/types/wlr_buffer.h>
#include "sway/stage_director_cord_move.h"
#include "../stage_director_cord_move.c"

struct cord_ci_buffer {
	struct wlr_buffer base;
	uint32_t pixels[224 * 133];
};
static void cord_ci_drop(struct wlr_buffer *base) {
	struct cord_ci_buffer *b = wl_container_of(base, b, base);
	free(b);
}
static bool cord_ci_access(struct wlr_buffer *base, uint32_t flags,
		void **data, uint32_t *format, size_t *stride) {
	(void)flags;
	struct cord_ci_buffer *b = wl_container_of(base, b, base);
	*data = b->pixels;
	*format = DRM_FORMAT_ARGB8888;
	*stride = 224 * sizeof(uint32_t);
	return true;
}
static void cord_ci_noop(struct wlr_buffer *base) { (void)base; }
static const struct wlr_buffer_impl cord_ci_buffer_impl = {
	.destroy = cord_ci_drop, .begin_data_ptr_access = cord_ci_access,
	.end_data_ptr_access = cord_ci_noop,
};
static struct wlr_buffer *cord_ci_texture(int y) {
	struct cord_ci_buffer *b = calloc(1, sizeof(*b));
	if (!b || (y != 62 && y != 112)) { free(b); return NULL; }
	// One stationary termination, two possible native moving junctions.
	for (int h = y - 2; h <= y + 2; h++) {
		for (int x = 109; x <= 212; x++) {
			b->pixels[h * 224 + x] = 0xff27f275;
		}
	}
	for (int h = y - 2; h <= 124; h++) {
		for (int x = 208; x <= 212; x++) {
			b->pixels[h * 224 + x] = 0xff27f275;
		}
	}
	wlr_buffer_init(&b->base, &cord_ci_buffer_impl, 224, 133);
	return &b->base;
}

static struct {
	struct sway_output *output;
	struct wl_listener destroy;
	struct wl_event_source *timer;
	struct wlr_scene_tree *tree;
	struct wlr_scene_rect *body;
	struct wlr_scene_buffer *wire;
	struct sd_cord_move move;
	struct sd_cord_owner owner;
	unsigned step;
	const char *file;
} cord_ci;

static bool cord_ci_install(void *data, const struct sd_cord_frame *f) {
	(void)data;
	struct wlr_buffer *buffer = (struct wlr_buffer *)f->buffer;
	if (!cord_ci.body || !cord_ci.wire || !buffer) { return false; }
	// Real scene changes performed synchronously inside the same display
	// repaint. A headless screencopy can observe their rendered pixels.
	wlr_scene_buffer_set_buffer(cord_ci.wire, buffer);
	wlr_scene_node_set_position(&cord_ci.body->node, f->to.x, f->to.y);
	return true;
}

static int cord_ci_schedule(void *data) {
	(void)data;
	wlr_output_schedule_frame(cord_ci.output->wlr_output);
	wl_event_source_timer_update(cord_ci.timer, 20);
	return 0;
}

static void cord_ci_destroy(struct wl_listener *listener, void *data) {
	(void)data;
	wl_list_remove(&listener->link);
	if (cord_ci.timer) { wl_event_source_remove(cord_ci.timer); }
	wlr_scene_node_destroy(&cord_ci.tree->node);
	(void)sd_cord_revoke(&cord_ci.move, cord_ci.owner);
	cord_ci.output = NULL;
	cord_ci.timer = NULL;
	cord_ci.file = NULL;
}

static void cord_ci_before_build(struct sway_output *output) {
	const char *file = getenv("POST_APOLLO_CI_CORD_STEP");
	if (!file || (cord_ci.output && cord_ci.output != output)) { return; }
	struct sd_cord_rect old = {60, 50, 50, 24};
	struct sd_cord_rect next = {60, 100, 50, 24};
	if (!cord_ci.output) {
		const float color[4] = {0.21f, 0.58f, 0.99f, 1.f};
		cord_ci.output = output;
		cord_ci.file = file;
		cord_ci.tree = wlr_scene_tree_create(root->layers.popup);
		if (!cord_ci.tree) { abort(); }
		wlr_scene_node_set_position(&cord_ci.tree->node, output->lx, output->ly);
		cord_ci.body = wlr_scene_rect_create(cord_ci.tree, 50, 24, color);
		cord_ci.wire = wlr_scene_buffer_create(cord_ci.tree, NULL);
		if (!cord_ci.body || !cord_ci.wire) { abort(); }
		cord_ci.owner = (struct sd_cord_owner){
			.actor = (uintptr_t)cord_ci.body,
			.actor_surface = (uintptr_t)cord_ci.body,
			.lead_surface = (uintptr_t)cord_ci.wire,
			.peer = 1, .output = (uintptr_t)output,
			.gesture = 1, .actor_epoch = 1, .lead_epoch = 1, .mate_revision = 1,
		};
		if (!sd_cord_arm(&cord_ci.move, cord_ci.owner,
			(struct sd_cord_rect){0, 0, 224, 140}, old)) { abort(); }
		struct wlr_buffer *b = cord_ci_texture(62);
		if (!b || !cord_ci_install(NULL, &(struct sd_cord_frame){.to=old, .buffer=(uintptr_t)b})) { abort(); }
		wlr_buffer_drop(b);
		cord_ci.destroy.notify = cord_ci_destroy;
		wl_signal_add(&output->wlr_output->events.destroy, &cord_ci.destroy);
		cord_ci.timer = wl_event_loop_add_timer(wl_display_get_event_loop(server.wl_display),
			cord_ci_schedule, NULL);
		if (!cord_ci.timer) { abort(); }
		wl_event_source_timer_update(cord_ci.timer, 20);
		sway_log(SWAY_INFO, "SD_CORD_ATOMIC_CI step=0");
	}
	FILE *input = fopen(cord_ci.file, "r");
	if (!input) { return; }
	unsigned step = 0;
	int scanned = fscanf(input, "%u", &step);
	fclose(input);
	if (scanned != 1 || step != cord_ci.step + 1 || step > 4) { return; }
	if (step == 1) {
		if (!sd_cord_propose(&cord_ci.move, cord_ci.owner, 1, old, next)) { abort(); }
	} else if (step == 2) {
		// A client buffer from a wrong serial must leave both old nodes.
		if (sd_cord_stage(&cord_ci.move, (struct sd_cord_frame){
				cord_ci.owner, 9, old, next, 1})) { abort(); }
	} else {
		struct sd_cord_rect from = step == 3 ? old : next;
		struct sd_cord_rect to = step == 3 ? next : old;
		uint64_t serial = step == 3 ? 1 : 2;
		if (step == 4 && !sd_cord_propose(&cord_ci.move, cord_ci.owner, serial, from, to)) { abort(); }
		struct wlr_buffer *b = cord_ci_texture(to.y + 12);
		if (!b || !sd_cord_stage(&cord_ci.move, (struct sd_cord_frame){
				cord_ci.owner, serial, from, to, (uintptr_t)b}) ||
				!sd_cord_commit(&cord_ci.move, cord_ci.owner, serial, from,
					cord_ci_install, NULL)) { abort(); }
		wlr_buffer_drop(b);
	}
	cord_ci.step = step;
	sway_log(SWAY_INFO, "SD_CORD_ATOMIC_CI step=%u", step);
}
