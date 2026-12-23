#include <assert.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include "sway/stage_director_cord_move.h"

struct scene {
	unsigned attempts;
	int x, y;
	uintptr_t buffer;
	bool ready;
};

static bool install(void *ctx, const struct sd_cord_frame *frame) {
	struct scene *scene = ctx;
	scene->attempts++;
	// All resources checked before any scene write. A real wlr scene callback
	// must do this on the compositor thread and leave nothing half installed.
	if (!scene->ready) { return false; }
	scene->x = frame->to.x;
	scene->y = frame->to.y;
	scene->buffer = frame->buffer;
	return true;
}

int main(void) {
	const struct sd_cord_rect output = {-900, 12, 900, 800};
	const struct sd_cord_rect origin = {-500, 70, 289, 417};
	const struct sd_cord_rect first = {-401, 127, 289, 417};
	const struct sd_cord_rect reverse = {-452, 109, 289, 417};
	const struct sd_cord_owner owner = {
		.actor = 77, .actor_surface = 10, .lead_surface = 20,
		.peer = 19, .output = 9, .gesture = 1, .actor_epoch = 2,
		.lead_epoch = 3, .mate_revision = 4,
	};
	struct sd_cord_owner wrong = owner;
	wrong.lead_surface = owner.actor_surface;
	struct sd_cord_move move = {0};
	struct scene scene = {.x = origin.x, .y = origin.y, .buffer = 1, .ready = true};
	assert(!sd_cord_arm(&move, wrong, output, origin));
	assert(sd_cord_arm(&move, owner, output, origin));
	assert(!sd_cord_arm(&move, owner, output, origin));
	assert(!sd_cord_propose(&move, wrong, 1, origin, first));
	const struct sd_cord_rect overflow = {INT_MAX, 15, 289, 417};
	assert(!sd_cord_propose(&move, owner, 1, origin, overflow));
	struct sd_cord_rect wrong_size = first;
	wrong_size.width++;
	assert(!sd_cord_propose(&move, owner, 1, origin, wrong_size));
	assert(!sd_cord_propose(&move, owner, 1, first, reverse));
	assert(sd_cord_propose(&move, owner, 1, origin, first));
	assert(!sd_cord_commit(&move, owner, 1, origin, install, &scene));
	struct sd_cord_frame receipt = {owner, 1, origin, first, 51};
	assert(sd_cord_stage(&move, receipt));
	// Reverse before presentation: later pointer intent retires the staged
	// forward pose, and its late buffer/commit can never shift the module.
	assert(sd_cord_propose(&move, owner, 2, origin, reverse));
	assert(!sd_cord_stage(&move, receipt));
	assert(!sd_cord_commit(&move, owner, 1, origin, install, &scene));
	receipt.serial = 2;
	assert(!sd_cord_stage(&move, receipt)); // wrong target despite correct serial
	receipt.to = reverse;
	receipt.buffer = 52;
	assert(sd_cord_stage(&move, receipt));
	assert(!sd_cord_stage(&move, receipt));
	wrong = owner;
	wrong.mate_revision++;
	assert(!sd_cord_commit(&move, wrong, 2, origin, install, &scene));
	assert(!sd_cord_commit(&move, owner, 2, first, install, &scene));
	assert(scene.attempts == 0 && scene.x == origin.x && scene.buffer == 1);
	assert(sd_cord_commit(&move, owner, 2, origin, install, &scene));
	assert(scene.attempts == 1 && scene.x == reverse.x && scene.y == reverse.y && scene.buffer == 52);
	assert(!sd_cord_commit(&move, owner, 2, origin, install, &scene));
	assert(!sd_cord_propose(&move, owner, 3, origin, first));
	assert(sd_cord_propose(&move, owner, 3, reverse, first));
	receipt = (struct sd_cord_frame){owner, 3, reverse, first, 53};
	assert(sd_cord_stage(&move, receipt));
	scene.ready = false;
	assert(!sd_cord_commit(&move, owner, 3, reverse, install, &scene));
	assert(scene.attempts == 2 && scene.x == reverse.x && scene.buffer == 52);
	scene.ready = true;
	assert(!sd_cord_commit(&move, owner, 3, reverse, install, &scene));
	assert(sd_cord_propose(&move, owner, 4, reverse, first));
	receipt = (struct sd_cord_frame){owner, 4, reverse, first, 54};
	assert(sd_cord_stage(&move, receipt));
	assert(!sd_cord_revoke(&move, wrong));
	assert(sd_cord_revoke(&move, owner)); // exact old owner unmaps
	assert(!sd_cord_commit(&move, owner, 4, reverse, install, &scene));
	assert(!sd_cord_arm(&move, owner, output, reverse));
	wrong = owner;
	wrong.gesture++;
	wrong.actor_epoch++;
	assert(sd_cord_arm(&move, wrong, output, reverse));
	assert(sd_cord_propose(&move, wrong, 4, reverse, first));
	assert(!sd_cord_stage(&move, receipt)); // prior lifetime, same serial/pose
	receipt.owner = wrong;
	assert(sd_cord_release(&move, wrong));
	assert(!sd_cord_release(&move, wrong));
	assert(!sd_cord_propose(&move, wrong, 5, reverse, origin));
	assert(sd_cord_stage(&move, receipt));
	assert(sd_cord_commit(&move, wrong, 4, reverse, install, &scene));
	assert(move.phase == SD_CORD_IDLE);
	assert(!sd_cord_arm(&move, wrong, output, first));
	assert(scene.attempts == 3 && scene.x == first.x && scene.buffer == 54);
	puts("PASS staged native cord policy: reversal/replay, exact owner and mate, clip and size, callback failure, unmap, replacement");
}
