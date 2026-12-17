/* Unlinked Stage Director/Autoscroll arbitration, no input dispatch. */
#include <stddef.h>
#include "sway/input/post_apollo_autoscroll_os_priority.h"

enum pa_os_button_route pa_os_priority_middle(
		struct pa_os_controller *controller, const struct pa_os_scroll_event *event,
		const struct pa_os_scroll_scene *scene, enum pa_os_shared_refusal refusal,
		double x, double y, uint64_t now_ms) {
	bool owns_event = controller && event && event->native_callback &&
		event->device_epoch && event->seat_epoch == controller->session.seat_epoch;
	if (refusal == PA_OS_SHARED_CLEAR && owns_event) {
		return pa_os_controller_middle(controller, event, scene, x, y, now_ms)
			? PA_OS_ROUTE_AUTOSCROLL : PA_OS_ROUTE_ORDINARY;
	}
	/* Do not draw frames after a competing claim. The already-consumed
	 * middle press still owes a release on exactly its live device. */
	pa_os_controller_cancel(controller);
	if (owns_event && !event->middle_press &&
			controller->pending_middle_device == event->device_epoch) {
		if (pa_os_controller_middle(controller, event, scene, x, y, now_ms)) {
			return refusal == PA_OS_SHARED_CONSUMED
				? PA_OS_ROUTE_STAGE_DIRECTOR : PA_OS_ROUTE_AUTOSCROLL;
		}
	}
	return refusal == PA_OS_SHARED_CONSUMED
		? PA_OS_ROUTE_STAGE_DIRECTOR : PA_OS_ROUTE_ORDINARY;
}
