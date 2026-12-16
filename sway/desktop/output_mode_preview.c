#define _POSIX_C_SOURCE 200809L
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>
#include <wayland-server-core.h>
#include "sway/output_mode_preview.h"

#ifndef SWAY_MODE_PREVIEW_TIMEOUT_MS
#define SWAY_MODE_PREVIEW_TIMEOUT_MS 15000
#endif

struct sway_mode_preview {
	struct sway_mode_preview_ops ops;
	void *data;
	sway_mode_notify notify;
	struct wl_event_source *timer;
	uint64_t token, last_token;
	uint64_t deadline_ms;
	struct sway_mode_snapshot before, committed;
};

static uint64_t now_ms(void) {
	struct timespec now;
	if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
		return 0;
	}
	return (uint64_t)now.tv_sec * 1000 + (uint64_t)now.tv_nsec / 1000000;
}

static bool mode_equal(struct sway_preview_mode a, struct sway_preview_mode b) {
	return a.width == b.width && a.height == b.height && a.refresh_mhz == b.refresh_mhz;
}

static bool mode_valid(struct sway_preview_mode mode) {
	return mode.width > 0 && mode.width <= 32768 && mode.height > 0
		&& mode.height <= 32768 && mode.refresh_mhz > 0 && mode.refresh_mhz <= 10000000;
}

static bool snapshot_equal(const struct sway_mode_snapshot *a, const struct sway_mode_snapshot *b) {
	return a->generation == b->generation && a->output_id == b->output_id
		&& a->eligible == b->eligible && mode_equal(a->mode, b->mode);
}

static bool still_current(struct sway_mode_preview *guard, const struct sway_mode_snapshot *snapshot) {
	struct sway_mode_snapshot actual = {0};
	return guard->ops.read(guard->data, snapshot->output_id, &actual)
		&& snapshot_equal(snapshot, &actual);
}

static bool verified_commit(const struct sway_mode_snapshot *before,
		const struct sway_mode_snapshot *after, struct sway_preview_mode mode) {
	return after->output_id == before->output_id && after->eligible
		&& after->generation > before->generation && mode_equal(after->mode, mode);
}

static enum sway_mode_result resolve(struct sway_mode_preview *guard, bool keep) {
	uint64_t token = guard->token;
	guard->token = 0;  /* consume before callbacks to prohibit duplicate decisions */
	enum sway_mode_result result = SWAY_MODE_REVERTED;
	if (!still_current(guard, &guard->committed)) {
		result = SWAY_MODE_EXTERNAL_CHANGE;
	} else if (keep && now_ms() != 0 && now_ms() < guard->deadline_ms) {
		result = SWAY_MODE_KEPT;
	} else if (!guard->ops.allows(guard->data, guard->before.output_id, guard->before.mode)
			|| !guard->ops.test(guard->data, &guard->committed, guard->before.mode)) {
		result = SWAY_MODE_ROLLBACK_FAILED;
	} else if (!still_current(guard, &guard->committed)) {
		result = SWAY_MODE_EXTERNAL_CHANGE;
	} else {
		struct sway_mode_snapshot restored = {0};
		if (guard->ops.apply(guard->data, &guard->committed, guard->before.mode, &restored)
				!= SWAY_MODE_APPLIED || !verified_commit(&guard->committed, &restored, guard->before.mode)
				|| !still_current(guard, &restored)) {
			result = SWAY_MODE_ROLLBACK_FAILED;
		}
	}
	if (guard->notify) {
		guard->notify(guard->data, token, result);
	}
	return result;
}

static int expire(void *data) {
	struct sway_mode_preview *guard = data;
	if (guard->token) {
		uint64_t now = now_ms();
		if (!now || now >= guard->deadline_ms
				|| wl_event_source_timer_update(guard->timer, (int)(guard->deadline_ms - now)) < 0) {
			resolve(guard, false);
		}
	}
	return 0;
}

struct sway_mode_preview *sway_mode_preview_create(struct wl_event_loop *loop,
		const struct sway_mode_preview_ops *ops, void *data, sway_mode_notify notify) {
	if (!loop || !ops || !ops->read || !ops->allows || !ops->test || !ops->apply) {
		return NULL;
	}
	struct sway_mode_preview *guard = calloc(1, sizeof(*guard));
	if (!guard) {
		return NULL;
	}
	guard->ops = *ops;
	guard->data = data;
	guard->notify = notify;
	guard->timer = wl_event_loop_add_timer(loop, expire, guard);
	if (!guard->timer) {
		free(guard);
		return NULL;
	}
	return guard;
}

void sway_mode_preview_destroy(struct sway_mode_preview *guard) {
	if (guard) {
		wl_event_source_remove(guard->timer);
		free(guard);
	}
}

enum sway_mode_result sway_mode_preview_begin(struct sway_mode_preview *guard,
		const struct sway_mode_snapshot *draft, struct sway_preview_mode mode, uint64_t *token) {
	if (!draft || !token) {
		return SWAY_MODE_UNSUPPORTED;
	}
	struct sway_mode_snapshot before = *draft;
	draft = &before;
	*token = 0;
	if (guard->token) {
		return SWAY_MODE_BUSY;
	}
	if (draft->generation == 0 || draft->output_id == 0 || !still_current(guard, draft)) {
		return SWAY_MODE_STALE;
	}
	if (!draft->eligible || !mode_valid(mode) || !mode_valid(draft->mode)
			|| mode_equal(draft->mode, mode)
			|| !guard->ops.allows(guard->data, draft->output_id, draft->mode)
			|| !guard->ops.allows(guard->data, draft->output_id, mode)) {
		return SWAY_MODE_UNSUPPORTED;
	}
	if (!guard->ops.test(guard->data, draft, mode)) {
		return SWAY_MODE_TEST_FAILED;
	}
	if (!still_current(guard, draft)) {
		return SWAY_MODE_STALE;
	}
	uint64_t start = now_ms();
	if (!start || guard->last_token == UINT64_MAX
			|| wl_event_source_timer_update(guard->timer, SWAY_MODE_PREVIEW_TIMEOUT_MS) < 0) {
		return SWAY_MODE_TIMER_FAILED;  /* refuse to apply without a live timer */
	}
	guard->deadline_ms = start + SWAY_MODE_PREVIEW_TIMEOUT_MS;
	struct sway_mode_snapshot committed = {0};
	enum sway_mode_commit result = guard->ops.apply(guard->data, draft, mode, &committed);
	if (result != SWAY_MODE_APPLIED || !verified_commit(draft, &committed, mode)
			|| !still_current(guard, &committed)) {
		wl_event_source_timer_update(guard->timer, 0);
		return result == SWAY_MODE_REFUSED ? SWAY_MODE_APPLY_FAILED : SWAY_MODE_INDETERMINATE;
	}
	guard->before = *draft;
	guard->committed = committed;
	guard->token = ++guard->last_token;
	*token = guard->token;
	return SWAY_MODE_PENDING;
}

enum sway_mode_result sway_mode_preview_decide(struct sway_mode_preview *guard, uint64_t token, bool keep) {
	if (!token || guard->token != token) {
		return SWAY_MODE_STALE;
	}
	wl_event_source_timer_update(guard->timer, 0);
	return resolve(guard, keep);
}
