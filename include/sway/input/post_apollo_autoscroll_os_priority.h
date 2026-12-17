#ifndef SWAY_INPUT_POST_APOLLO_AUTOSCROLL_OS_PRIORITY_H
#define SWAY_INPUT_POST_APOLLO_AUTOSCROLL_OS_PRIORITY_H
#include "sway/input/post_apollo_autoscroll_os_controller.h"

/* Compositor-internal result for the already evaluated exact event. Unknown
 * is fail-closed, not equivalent to "both owner callbacks returned false".
 * CONSUMED must come from actual scene owner dispatch, never an app. */
enum pa_os_shared_refusal {
	PA_OS_SHARED_UNKNOWN,
	PA_OS_SHARED_CLEAR,
	PA_OS_SHARED_RESERVED,
	PA_OS_SHARED_CONSUMED,
};
enum pa_os_button_route {
	PA_OS_ROUTE_ORDINARY,
	PA_OS_ROUTE_STAGE_DIRECTOR,
	PA_OS_ROUTE_AUTOSCROLL,
};
/* This is not dispatch or admission. Caller retains the native event, must
 * remove runtime timer on cancellation, and forwards only ORDINARY packets
 * through the untouched compositor path. */
enum pa_os_button_route pa_os_priority_middle(
	struct pa_os_controller *, const struct pa_os_scroll_event *,
	const struct pa_os_scroll_scene *, enum pa_os_shared_refusal,
	double x, double y, uint64_t now_ms);
#endif
