/*
 * Internal SwayPX primitive for a mode-only transaction. No IPC registration.
 * The backend runs on the compositor event loop and must not dispatch nested
 * events. Output identity is a compositor-issued lifetime token, not a pointer,
 * connector name or user-supplied string.
 */
#ifndef SWAY_OUTPUT_MODE_PREVIEW_H
#define SWAY_OUTPUT_MODE_PREVIEW_H

#include <stdbool.h>
#include <stdint.h>

struct wl_event_loop;
struct sway_mode_preview;

struct sway_preview_mode {
	int32_t width, height, refresh_mhz;
};

struct sway_mode_snapshot {
	uint64_t generation;  /* increments on external topology/mode/policy changes */
	uint64_t output_id;
	struct sway_preview_mode mode;
	bool eligible;       /* currently powered, physical and advertised mode */
};

enum sway_mode_commit {
	SWAY_MODE_APPLIED,    /* synchronized readback belongs to this commit */
	SWAY_MODE_REFUSED,    /* known no mutation */
	SWAY_MODE_UNVERIFIED, /* could have mutated, mutation ownership unknown */
};

struct sway_mode_preview_ops {
	bool (*read)(void *data, uint64_t output_id, struct sway_mode_snapshot *out);
	bool (*allows)(void *data, uint64_t output_id, struct sway_preview_mode mode);
	bool (*test)(void *data, const struct sway_mode_snapshot *guard,
		struct sway_preview_mode mode);
	enum sway_mode_commit (*apply)(void *data, const struct sway_mode_snapshot *guard,
		struct sway_preview_mode mode, struct sway_mode_snapshot *committed);
};

enum sway_mode_result {
	SWAY_MODE_PENDING, SWAY_MODE_STALE, SWAY_MODE_UNSUPPORTED, SWAY_MODE_BUSY,
	SWAY_MODE_TEST_FAILED, SWAY_MODE_APPLY_FAILED, SWAY_MODE_INDETERMINATE,
	SWAY_MODE_KEPT, SWAY_MODE_REVERTED, SWAY_MODE_EXTERNAL_CHANGE,
	SWAY_MODE_ROLLBACK_FAILED, SWAY_MODE_TIMER_FAILED,
};

typedef void (*sway_mode_notify)(void *data, uint64_t token, enum sway_mode_result result);

/* One guard per compositor. The ops/data/notification must outlive it. */
struct sway_mode_preview *sway_mode_preview_create(struct wl_event_loop *loop,
	const struct sway_mode_preview_ops *ops, void *data, sway_mode_notify notify);
void sway_mode_preview_destroy(struct sway_mode_preview *guard);

enum sway_mode_result sway_mode_preview_begin(struct sway_mode_preview *guard,
	const struct sway_mode_snapshot *draft, struct sway_preview_mode mode, uint64_t *token);

/* No retained IPC client is required. The compositor owns the timer. */
enum sway_mode_result sway_mode_preview_decide(struct sway_mode_preview *guard,
	uint64_t token, bool keep);

#endif
