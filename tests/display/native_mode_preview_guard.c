#define _POSIX_C_SOURCE 200809L
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wayland-server-core.h>
#include "sway/output_mode_preview.h"

static const struct sway_preview_mode old_mode = {1920, 1080, 60000};
static const struct sway_preview_mode new_mode = {2560, 1440, 120000};

struct fixture {
	struct sway_mode_snapshot actual;
	unsigned tests, applies, notifications;
	bool stale_during_test, refuse_apply, wrong_readback;
	enum sway_mode_result last_result;
};

static bool read_mode(void *data, uint64_t target, struct sway_mode_snapshot *out) {
	struct fixture *fixture = data;
	*out = fixture->actual;
	return target == out->output_id;
}

static bool allows(void *data, uint64_t target, struct sway_preview_mode mode) {
	(void)data;
	return target == 100 && (mode.width == old_mode.width || mode.width == new_mode.width);
}

static bool test_mode(void *data, const struct sway_mode_snapshot *guard,
		struct sway_preview_mode mode) {
	(void)mode;
	struct fixture *fixture = data;
	fixture->tests++;
	assert(fixture->actual.generation == guard->generation);
	if (fixture->stale_during_test) {
		fixture->actual.generation++;
	}
	return true;
}

static enum sway_mode_commit apply(void *data, const struct sway_mode_snapshot *guard,
		struct sway_preview_mode mode, struct sway_mode_snapshot *committed) {
	struct fixture *fixture = data;
	fixture->applies++;
	assert(fixture->actual.generation == guard->generation);
	if (fixture->refuse_apply) {
		return SWAY_MODE_REFUSED;
	}
	fixture->actual.generation++;
	if (!fixture->wrong_readback) {
		fixture->actual.mode = mode;
	}
	*committed = fixture->actual;
	return SWAY_MODE_APPLIED;
}

static void notice(void *data, uint64_t token, enum sway_mode_result result) {
	struct fixture *fixture = data;
	fixture->notifications++;
	assert(token != 0);
	fixture->last_result = result;
}

static uint64_t begin(struct sway_mode_preview *g, struct fixture *fixture) {
	uint64_t token = 0;
	assert(sway_mode_preview_begin(g, &fixture->actual, new_mode, &token) == SWAY_MODE_PENDING);
	assert(token && fixture->actual.mode.width == new_mode.width);
	return token;
}

int main(void) {
	struct fixture f = {.actual = {.generation = 10, .output_id = 100,
		.mode = old_mode, .eligible = true}};
	struct wl_event_loop *loop = wl_event_loop_create();
	const struct sway_mode_preview_ops ops = {read_mode, allows, test_mode, apply};
	struct sway_mode_preview *g = sway_mode_preview_create(loop, &ops, &f, notice);
	assert(g);

	uint64_t token = begin(g, &f), unused = 999;
	assert(sway_mode_preview_begin(g, &f.actual, old_mode, &unused) == SWAY_MODE_BUSY && !unused);
	assert(sway_mode_preview_decide(g, token, true) == SWAY_MODE_KEPT);
	assert(sway_mode_preview_decide(g, token, false) == SWAY_MODE_STALE);
	assert(f.applies == 1 && f.notifications == 1 && f.actual.mode.width == new_mode.width);
	puts("KEEP_ONE_SHOT_PASS");

	f.actual.mode = old_mode;
	f.actual.generation++;
	token = begin(g, &f);
	assert(sway_mode_preview_decide(g, token, false) == SWAY_MODE_REVERTED);
	assert(f.applies == 3 && f.actual.mode.width == old_mode.width);
	puts("MANUAL_REVERT_PASS");

	token = begin(g, &f);
	/* Same effective mode again, but generation excludes accidental ABA. */
	f.actual.generation += 2;
	assert(sway_mode_preview_decide(g, token, false) == SWAY_MODE_EXTERNAL_CHANGE);
	assert(f.applies == 4);
	f.actual.mode = old_mode;
	f.actual.generation++;
	token = begin(g, &f);
	f.actual.output_id = 101;
	f.actual.generation++;
	assert(sway_mode_preview_decide(g, token, false) == SWAY_MODE_EXTERNAL_CHANGE);
	assert(f.applies == 5);
	puts("EXTERNAL_CHANGE_AND_REPLUG_PASS");

	f.actual.output_id = 100;
	f.actual.mode = old_mode;
	f.actual.generation++;
	struct sway_mode_snapshot stale = f.actual;
	stale.generation--;
	assert(sway_mode_preview_begin(g, &stale, new_mode, &unused) == SWAY_MODE_STALE);
	const struct sway_preview_mode custom = {2561, 1441, 120000};
	assert(sway_mode_preview_begin(g, &f.actual, custom, &unused) == SWAY_MODE_UNSUPPORTED);
	f.stale_during_test = true;
	assert(sway_mode_preview_begin(g, &f.actual, new_mode, &unused) == SWAY_MODE_STALE);
	f.stale_during_test = false;
	assert(f.applies == 5);
	f.refuse_apply = true;
	assert(sway_mode_preview_begin(g, &f.actual, new_mode, &unused) == SWAY_MODE_APPLY_FAILED);
	f.refuse_apply = false;
	f.wrong_readback = true;
	assert(sway_mode_preview_begin(g, &f.actual, new_mode, &unused) == SWAY_MODE_INDETERMINATE);
	f.wrong_readback = false;
	puts("STALE_UNADVERTISED_REFUSED_UNVERIFIED_PASS");

	/* The child stands in for a UI that exits before giving a decision. */
	pid_t ui = fork();
	assert(ui >= 0);
	if (ui == 0) {
		_exit(0);
	}
	token = begin(g, &f);
	waitpid(ui, NULL, 0);
	assert(wl_event_loop_dispatch(loop, 1000) == 0);
	assert(f.last_result == SWAY_MODE_REVERTED && f.actual.mode.width == old_mode.width);
	assert(sway_mode_preview_decide(g, token, true) == SWAY_MODE_STALE);
	puts("COMPOSITOR_EVENT_LOOP_TIMEOUT_WITHOUT_UI_PASS");

	token = begin(g, &f);
	struct timespec pause = {.tv_nsec = 200 * 1000 * 1000};
	nanosleep(&pause, NULL);
	/* A decision callback can run before the due timer is dispatched. */
	assert(sway_mode_preview_decide(g, token, true) == SWAY_MODE_REVERTED);
	assert(f.actual.mode.width == old_mode.width);
	puts("LATE_KEEP_REFUSED_PASS");

	sway_mode_preview_destroy(g);
	wl_event_loop_destroy(loop);
	return 0;
}
