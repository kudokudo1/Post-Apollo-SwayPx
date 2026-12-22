#ifndef SWAY_STAGE_DIRECTOR_CORD_MOVE_H
#define SWAY_STAGE_DIRECTOR_CORD_MOVE_H

#include <stdbool.h>
#include <stdint.h>

// Pure admission/state core. Values come from an in-process native adapter,
// never a title, process label, or client-supplied pointer. This header has
// no IPC, Wayland globals, scene operations, grant issuer or compositor hook.
struct sd_cord_rect { int x, y, width, height; };
struct sd_cord_owner {
	uintptr_t actor, actor_surface, lead_surface, peer, output;
	uint64_t gesture, actor_epoch, lead_epoch, mate_revision;
};
struct sd_cord_frame {
	struct sd_cord_owner owner;
	uint64_t serial;
	struct sd_cord_rect from, to;
	uintptr_t buffer;
};
enum sd_cord_phase {
	SD_CORD_IDLE, SD_CORD_READY, SD_CORD_PROPOSED, SD_CORD_STAGED,
	SD_CORD_APPLYING,
};
struct sd_cord_move {
	enum sd_cord_phase phase;
	uint64_t last_gesture;
	bool released;
	struct sd_cord_rect output_extent, shown;
	struct sd_cord_frame pending;
};

// Own the actual wlr_buffer reference outside this value-only core. Callback
// is synchronous/non-reentrant. It may return true only once both drawables
// have been installed before the same output build; false leaves both old.
// A true result reports installed state, not actual output presentation.
typedef bool (*sd_cord_install)(void *ctx, const struct sd_cord_frame *frame);

bool sd_cord_arm(struct sd_cord_move *move, struct sd_cord_owner owner,
	struct sd_cord_rect output_extent, struct sd_cord_rect shown);
bool sd_cord_propose(struct sd_cord_move *move, struct sd_cord_owner owner,
	uint64_t serial, struct sd_cord_rect from, struct sd_cord_rect to);
bool sd_cord_stage(struct sd_cord_move *move, struct sd_cord_frame frame);
bool sd_cord_commit(struct sd_cord_move *move, struct sd_cord_owner current,
	uint64_t serial, struct sd_cord_rect actual_shown,
	sd_cord_install install, void *ctx);
bool sd_cord_release(struct sd_cord_move *move, struct sd_cord_owner owner);
bool sd_cord_revoke(struct sd_cord_move *move, struct sd_cord_owner owner);

#endif
