#include <string.h>
#include <strings.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <wlr/config.h>
#include "sway/server.h"
#include "sway/output.h"
#include "sway/input/seat.h"
#if WLR_HAS_LIBINPUT_BACKEND
#include <wlr/backend/libinput.h>
#endif
#include "sway/commands.h"
#include "sway/input/input-manager.h"
#include "sway/input/keyboard.h"
#include "log.h"
#include "stringop.h"

static bool tablet_uint64(const char *text, uint64_t *out) {
	if (!text || !*text) return false;
	for (const char *p=text; *p; p++) if (*p<'0'||*p>'9') return false;
	errno=0;char *end=NULL;unsigned long long n=strtoull(text,&end,10);
	if (errno||!end||*end||!n||n==UINT64_MAX) return false;
	*out=(uint64_t)n;return true;
}

/* Single event-loop compare-and-set; never accepts a wildcard device or
 * unverified previous automatic mapping. Config and application remain in
 * the ordinary input owner. Caller still requires synchronized readback. */
static struct cmd_results *input_cmd_post_apollo_tablet_map(int argc,char **argv) {
	struct input_config *draft=config->handler_context.input_config;
	uint64_t incarnation=0,generation=0,output_epoch=0;
	if (config->reading||!draft||argc<5||!tablet_uint64(argv[0],&incarnation)||
			!tablet_uint64(argv[1],&generation)||!tablet_uint64(argv[4],&output_epoch))
		return cmd_results_new(CMD_FAILURE,"Invalid tablet receipt");
	struct sway_input_device *device=NULL,*iter=NULL;
	wl_list_for_each(iter,&server.input->devices,link) {
		if (strcmp(iter->identifier,draft->identifier)!=0) continue;
		if (device) return cmd_results_new(CMD_FAILURE,"Ambiguous tablet identifier");
		device=iter;
	}
	if (!device||device->is_virtual||device->wlr_device->type!=WLR_INPUT_DEVICE_TABLET||
			device->tablet_mapping_generation!=generation||
			pa_autoscroll_lifetime_epoch(&device->autoscroll_lifetime,PA_LIFETIME_DEVICE)!=incarnation)
		return cmd_results_new(CMD_FAILURE,"Stale tablet receipt");
	struct sway_seat *seat=NULL;struct sway_seat_device *old=NULL,*candidate=NULL;
	wl_list_for_each(seat,&server.input->seats,link) {
		wl_list_for_each(candidate,&seat->devices,link) {
			if (candidate->input_device!=device) continue;
			if (old) return cmd_results_new(CMD_FAILURE,"Multi-seat tablet");
			old=candidate;
		}
	}
	if (!old||old->tablet_mapping_kind==MAPPED_TO_DEFAULT)
		return cmd_results_new(CMD_FAILURE,"Previous mapping unverified");
	if (old->tablet_mapping_kind==MAPPED_TO_OUTPUT) {
		struct sway_output *previous=output_by_name_or_id(old->tablet_mapping_output);
		if (!previous||!previous->enabled||output_autoscroll_lifetime_epoch(previous)!=old->tablet_mapping_output_epoch)
			return cmd_results_new(CMD_FAILURE,"Previous output changed");
	}
	struct sway_output *output=output_by_name_or_id(argv[3]);
	if (!output||!output->enabled||strcmp(output->wlr_output->name,argv[3])!=0||
			output_autoscroll_lifetime_epoch(output)!=output_epoch)
		return cmd_results_new(CMD_FAILURE,"Stale output receipt");
	const bool region=strcmp(argv[2],"region")==0, whole=strcmp(argv[2],"output")==0;
	const int base=region?9:5;
	if ((!region&&!whole)||(argc!=base&&argc!=base+6))
		return cmd_results_new(CMD_FAILURE,"Invalid tablet mapping shape");
	if (region) {
		struct wlr_box bounds;output_get_box(output,&bounds);
		long v[4];for (int i=0;i<4;i++) {
			errno=0;char *end=NULL;v[i]=strtol(argv[5+i],&end,10);
			if (errno||!end||end==argv[5+i]||*end||v[i]<-1000000||v[i]>1000000)
				return cmd_results_new(CMD_FAILURE,"Invalid tablet region");
		}
		if (v[2]<=0||v[3]<=0||v[0]<bounds.x||v[1]<bounds.y||
				v[0]+v[2]>(long)bounds.x+bounds.width||v[1]+v[3]>(long)bounds.y+bounds.height)
			return cmd_results_new(CMD_FAILURE,"Tablet region outside selected output");
	}
	if (argc==base+6) {
#if WLR_HAS_LIBINPUT_BACKEND
		if (!wlr_input_device_is_libinput(device->wlr_device)||
				!libinput_device_config_calibration_has_matrix(wlr_libinput_get_device_handle(device->wlr_device)))
			return cmd_results_new(CMD_FAILURE,"Tablet calibration unavailable");
#else
		return cmd_results_new(CMD_FAILURE,"Tablet calibration unavailable");
#endif
		double m[6];for (int i=0;i<6;i++) {
			errno=0;char *end=NULL;m[i]=strtod(argv[base+i],&end);
			if (errno||!end||end==argv[base+i]||*end||!isfinite(m[i])||fabs(m[i])>4)
				return cmd_results_new(CMD_FAILURE,"Invalid tablet matrix");
		}
		if (fabs(m[0]*m[4]-m[1]*m[3])<=.05)
			return cmd_results_new(CMD_FAILURE,"Singular tablet matrix");
		struct cmd_results *r=input_cmd_calibration_matrix(6,argv+base);
		if (r&&r->status!=CMD_SUCCESS) return r;
		if (r) free_cmd_results(r);
	}
	return region?input_cmd_map_to_region(4,argv+5):input_cmd_map_to_output(1,argv+3);
}

// must be in order for the bsearch
static const struct cmd_handler input_handlers[] = {
	{ "accel_profile", input_cmd_accel_profile },
	{ "calibration_matrix", input_cmd_calibration_matrix },
	{ "click_method", input_cmd_click_method },
	{ "clickfinger_button_map", input_cmd_clickfinger_button_map },
	{ "drag", input_cmd_drag },
	{ "drag_lock", input_cmd_drag_lock },
	{ "dwt", input_cmd_dwt },
	{ "dwtp", input_cmd_dwtp },
	{ "events", input_cmd_events },
	{ "left_handed", input_cmd_left_handed },
	{ "map_from_region", input_cmd_map_from_region },
	{ "map_to_output", input_cmd_map_to_output },
	{ "map_to_region", input_cmd_map_to_region },
	{ "middle_emulation", input_cmd_middle_emulation },
	{ "natural_scroll", input_cmd_natural_scroll },
	{ "pointer_accel", input_cmd_pointer_accel },
	{ "post_apollo_tablet_map", input_cmd_post_apollo_tablet_map },
	{ "repeat_delay", input_cmd_repeat_delay },
	{ "repeat_rate", input_cmd_repeat_rate },
	{ "rotation_angle", input_cmd_rotation_angle },
	{ "scroll_button", input_cmd_scroll_button },
	{ "scroll_button_lock", input_cmd_scroll_button_lock },
	{ "scroll_factor", input_cmd_scroll_factor },
	{ "scroll_method", input_cmd_scroll_method },
	{ "tap", input_cmd_tap },
	{ "tap_button_map", input_cmd_tap_button_map },
	{ "tool_mode", input_cmd_tool_mode },
	{ "xkb_file", input_cmd_xkb_file },
	{ "xkb_layout", input_cmd_xkb_layout },
	{ "xkb_model", input_cmd_xkb_model },
	{ "xkb_options", input_cmd_xkb_options },
	{ "xkb_rules", input_cmd_xkb_rules },
	{ "xkb_switch_layout", input_cmd_xkb_switch_layout },
	{ "xkb_variant", input_cmd_xkb_variant },
};

// must be in order for the bsearch
static const struct cmd_handler input_config_handlers[] = {
	{ "xkb_capslock", input_cmd_xkb_capslock },
	{ "xkb_numlock", input_cmd_xkb_numlock },
};

struct cmd_results *cmd_input(int argc, char **argv) {
	struct cmd_results *error = NULL;
	if ((error = checkarg(argc, "input", EXPECTED_AT_LEAST, 2))) {
		return error;
	}

	sway_log(SWAY_DEBUG, "entering input block: %s", argv[0]);

	config->handler_context.input_config = new_input_config(argv[0]);
	if (!config->handler_context.input_config) {
		return cmd_results_new(CMD_FAILURE, "Couldn't allocate config");
	}

	struct cmd_results *res;

	if (find_handler(argv[1], input_config_handlers,
			sizeof(input_config_handlers))) {
		if (config->reading) {
			res = config_subcommand(argv + 1, argc - 1,
				input_config_handlers, sizeof(input_config_handlers));
		} else {
			res = cmd_results_new(CMD_FAILURE,
				"Can only be used in config file.");
		}
	} else {
		res = config_subcommand(argv + 1, argc - 1,
			input_handlers, sizeof(input_handlers));
	}

	if ((!res || res->status == CMD_SUCCESS) &&
			strcmp(argv[1], "xkb_switch_layout") != 0) {
		char *error = NULL;
		struct input_config *ic =
			store_input_config(config->handler_context.input_config, &error);
		if (!ic) {
			free_input_config(config->handler_context.input_config);
			if (res) {
				free_cmd_results(res);
			}
			res = cmd_results_new(CMD_FAILURE, "Failed to compile keymap: %s",
					error ? error : "(details unavailable)");
			free(error);
			return res;
		}

		if (!config->reading) {
			input_manager_apply_input_config(ic);
		}
	} else {
		free_input_config(config->handler_context.input_config);
	}

	config->handler_context.input_config = NULL;

	return res;
}
