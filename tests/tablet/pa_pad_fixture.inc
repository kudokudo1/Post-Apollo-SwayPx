/* Private scratch-only test source. NEVER include in a production build. */
#include <wlr/interfaces/wlr_tablet_pad.h>
#include "sway/ipc-server.h"
static struct wlr_tablet_pad test_pad;
static struct wlr_tablet_pad_group test_group;
static unsigned test_buttons[]={0,1},test_rings[]={0},test_strips[]={0};
static const struct wlr_tablet_pad_impl test_impl={.name="PA pad fixture"};
static struct wl_event_source *test_timer;
static unsigned test_step;
static int test_pad_tick(void *data){
	if(!ipc_pa_pad_generation()&&test_step==0){wl_event_source_timer_update(test_timer,200);return 0;}
	const unsigned t=2000+test_step*200;
	struct wlr_tablet_pad_button_event b={.time_msec=t,.button=0,.state=WLR_BUTTON_PRESSED,.mode=0,.group=0};
	struct wlr_tablet_pad_ring_event r={.time_msec=t,.ring=0,.mode=0,.position=0};
	struct wlr_tablet_pad_strip_event z={.time_msec=t,.strip=0,.mode=0,.position=.8};
	switch(test_step++){
	case 0:case 1:wl_signal_emit_mutable(&test_pad.events.button,&b);break;
	case 2:b.state=WLR_BUTTON_RELEASED;wl_signal_emit_mutable(&test_pad.events.button,&b);break;
	case 3:b.mode=1;wl_signal_emit_mutable(&test_pad.events.button,&b);break;
	case 4:b.mode=1;b.state=WLR_BUTTON_RELEASED;wl_signal_emit_mutable(&test_pad.events.button,&b);break;
	case 5:b.button=1;wl_signal_emit_mutable(&test_pad.events.button,&b);break;
	case 6:b.button=1;b.state=WLR_BUTTON_RELEASED;wl_signal_emit_mutable(&test_pad.events.button,&b);break;
	case 7:wl_signal_emit_mutable(&test_pad.events.ring,&r);break;
	case 8:r.position=10;wl_signal_emit_mutable(&test_pad.events.ring,&r);break;
	case 9:r.position=35;wl_signal_emit_mutable(&test_pad.events.ring,&r);break;
	case 10:r.position=40;wl_signal_emit_mutable(&test_pad.events.ring,&r);break;
	case 11:r.position=-1;wl_signal_emit_mutable(&test_pad.events.ring,&r);break;
	case 12:wl_signal_emit_mutable(&test_pad.events.strip,&z);break;
	case 13:z.position=.6;wl_signal_emit_mutable(&test_pad.events.strip,&z);break;
	case 14:z.position=-1;wl_signal_emit_mutable(&test_pad.events.strip,&z);break;
	case 15:wl_list_remove(&test_group.link);wlr_tablet_pad_finish(&test_pad);return 0;
	}
	wl_event_source_timer_update(test_timer,200);return 0;
}
static void install_test_pad(struct sway_server *server){
	wlr_tablet_pad_init(&test_pad,&test_impl,"PA Synthetic Pad");
	test_pad.button_count=2;test_pad.ring_count=1;test_pad.strip_count=1;
	test_group.button_count=2;test_group.buttons=test_buttons;test_group.ring_count=1;test_group.rings=test_rings;
	test_group.strip_count=1;test_group.strips=test_strips;test_group.mode_count=2;
	wl_list_insert(&test_pad.groups,&test_group.link);
	wl_signal_emit_mutable(&server->backend->events.new_input,&test_pad.base);
	test_timer=wl_event_loop_add_timer(server->wl_event_loop,test_pad_tick,NULL);
	wl_event_source_timer_update(test_timer,200);
}
