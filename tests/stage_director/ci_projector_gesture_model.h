#ifndef SWAY_CI_PROJECTOR_GESTURE_MODEL_H
#define SWAY_CI_PROJECTOR_GESTURE_MODEL_H
#include <stdbool.h>
#include <stdint.h>

/* Synthetic policy model for the grouped-arrange witness only. It is
 * deliberately not included in sway's seat handlers or any enabled feature. */
struct ci_pg_owner {
	const void *client, *root, *role, *seat, *output;
	uint64_t connection_epoch, map_generation, seat_generation, output_generation;
};
struct ci_pg_gesture {
	struct ci_pg_owner owner;
	int press_x, press_y, origin_x, origin_y;
	bool active;
};
enum ci_pg_result { CI_PG_OK, CI_PG_BUSY, CI_PG_IDLE, CI_PG_OTHER, CI_PG_STALE, CI_PG_RANGE };

static inline bool ci_pg_exact(struct ci_pg_owner a, struct ci_pg_owner b) {
	return a.client && a.root && a.role && a.seat && a.output &&
		a.connection_epoch && a.map_generation && a.seat_generation && a.output_generation &&
		a.client == b.client && a.root == b.root && a.role == b.role &&
		a.seat == b.seat && a.output == b.output && a.connection_epoch == b.connection_epoch &&
		a.map_generation == b.map_generation && a.seat_generation == b.seat_generation &&
		a.output_generation == b.output_generation;
}

static inline enum ci_pg_result ci_pg_begin(struct ci_pg_gesture *g,
		struct ci_pg_owner registered, struct ci_pg_owner hit,
		int px, int py, int x, int y) {
	if (!ci_pg_exact(registered, hit)) {
		return CI_PG_OTHER;
	}
	if (g->active) {
		return CI_PG_BUSY;
	}
	*g = (struct ci_pg_gesture){ .owner = registered, .press_x = px,
		.press_y = py, .origin_x = x, .origin_y = y, .active = true };
	return CI_PG_OK;
}

static inline enum ci_pg_result ci_pg_validate(struct ci_pg_gesture *g,
		struct ci_pg_owner live, struct ci_pg_owner event) {
	if (!g->active) {
		return CI_PG_IDLE;
	}
	if (!ci_pg_exact(g->owner, live)) {
		*g = (struct ci_pg_gesture){0};
		return CI_PG_STALE;
	}
	return ci_pg_exact(g->owner, event) ? CI_PG_OK : CI_PG_OTHER;
}

static inline enum ci_pg_result ci_pg_delta(struct ci_pg_gesture *g,
		struct ci_pg_owner live, struct ci_pg_owner event,
		int px, int py, int *x, int *y) {
	enum ci_pg_result result = ci_pg_validate(g, live, event);
	if (result != CI_PG_OK) {
		return result;
	}
	int64_t nx = (int64_t)g->origin_x + (int64_t)px - g->press_x;
	int64_t ny = (int64_t)g->origin_y + (int64_t)py - g->press_y;
	if (nx < -10000 || nx > 10000 || ny < -10000 || ny > 10000) {
		return CI_PG_RANGE;
	}
	*x = (int)nx;
	*y = (int)ny;
	return CI_PG_OK;
}

static inline enum ci_pg_result ci_pg_end(struct ci_pg_gesture *g,
		struct ci_pg_owner live, struct ci_pg_owner event,
		int actual_x, int actual_y, int *final_x, int *final_y) {
	enum ci_pg_result result = ci_pg_validate(g, live, event);
	if (result != CI_PG_OK) {
		return result;
	}
	/* There are no release coordinates in the settlement contract. */
	*final_x = actual_x;
	*final_y = actual_y;
	*g = (struct ci_pg_gesture){0};
	return CI_PG_OK;
}
#endif
