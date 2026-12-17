#include <assert.h>
#include <stdio.h>
#include "sway/input/post_apollo_autoscroll_os_priority.h"

static struct pa_os_scroll_event event(uint64_t sequence, uint64_t device,
		bool press, bool native) {
	return (struct pa_os_scroll_event){.seat_epoch=2, .device_epoch=device,
		.sequence=sequence, .native_callback=native, .middle_press=press};
}
static enum pa_os_button_route route(struct pa_os_controller *c,
		struct pa_os_scroll_event e, enum pa_os_shared_refusal p) {
	return pa_os_priority_middle(c,&e,NULL,p,0,0,100);
}
int main(void) {
	struct pa_os_controller c={0};
	assert(pa_os_controller_init(&c,2));
	/* No existing policy grant: even CLEAR doesn't invent a click owner. */
	assert(route(&c,event(1,7,true,true),PA_OS_SHARED_CLEAR)==PA_OS_ROUTE_ORDINARY);
	assert(route(&c,event(2,7,false,true),PA_OS_SHARED_CLEAR)==PA_OS_ROUTE_ORDINARY);
	assert(route(&c,event(3,7,true,true),PA_OS_SHARED_UNKNOWN)==PA_OS_ROUTE_ORDINARY);
	assert(route(&c,event(4,7,true,true),PA_OS_SHARED_RESERVED)==PA_OS_ROUTE_ORDINARY);
	assert(route(&c,event(5,7,true,true),PA_OS_SHARED_CONSUMED)==PA_OS_ROUTE_STAGE_DIRECTOR);
	assert(c.pending_middle_device==0);

	/* Fixture starts from a real controller's pending-debt state. It
	 * does not mint an incoming event credential or enable the runtime. */
	c.pending_middle_device=7;
	c.session.active=true;
	c.engine.active=true;
	assert(route(&c,event(6,9,false,true),PA_OS_SHARED_RESERVED)==PA_OS_ROUTE_ORDINARY);
	assert(!c.session.active && !c.engine.active && c.pending_middle_device==7);
	assert(route(&c,event(7,7,false,false),PA_OS_SHARED_RESERVED)==PA_OS_ROUTE_ORDINARY);
	assert(c.pending_middle_device==7);
	assert(route(&c,event(8,7,false,true),PA_OS_SHARED_RESERVED)==PA_OS_ROUTE_AUTOSCROLL);
	assert(c.pending_middle_device==0);
	assert(route(&c,event(9,7,false,true),PA_OS_SHARED_RESERVED)==PA_OS_ROUTE_ORDINARY);

	c.pending_middle_device=7;
	assert(route(&c,event(10,7,false,true),PA_OS_SHARED_CONSUMED)==PA_OS_ROUTE_STAGE_DIRECTOR);
	assert(c.pending_middle_device==0);
	c.pending_middle_device=7;
	struct pa_os_scroll_event foreign=event(11,7,false,true);
	foreign.seat_epoch=99;
	assert(route(&c,foreign,PA_OS_SHARED_UNKNOWN)==PA_OS_ROUTE_ORDINARY);
	assert(c.pending_middle_device==7);
	puts("Autoscroll shared refusal / exact release debt PASS (non-actuating)");
	return 0;
}
