#include <stdlib.h>
#include <string.h>
#include <linux/input-event-codes.h>
#include <wlr/config.h>
#if WLR_HAS_LIBINPUT_BACKEND
#include <wlr/backend/libinput.h>
#endif
#include <wlr/types/wlr_keyboard.h>
#include "log.h"
#include "sway/stage_director.h"
#include "sway/stage_director_news_pairing.h"

#define PAIR_WINDOW_MSEC 3000U
#define PAIR_MODIFIERS (WLR_MODIFIER_CTRL | WLR_MODIFIER_LOGO | WLR_MODIFIER_SHIFT)

/* Compositor-only, one seat at a time. Never passed through public IPC. */
#ifdef SD_AUTOSCROLL_PAIRING_READ
#include "sway/input/input-manager.h"
#include "sway/input/seat.h"
#include "sway/server.h"
#include "sway/stage_director_pairing_snapshot.h"
static uint64_t pairing_revision = 1;
static uint64_t armed_epoch, release_seat_epoch, release_device_epoch;
static uint64_t device_epoch(struct wlr_input_device *native) {
    if (!native || !server.input) return 0;
    struct sway_input_device *dev;
    wl_list_for_each(dev,&server.input->devices,link) {
        if (dev->wlr_device==native) return input_manager_autoscroll_pointer_lifetime_epoch(dev);
    }
    return 0;
}
#define PAIRING_TOUCH() do { if (pairing_revision) ++pairing_revision; } while (0)
#else
#define PAIRING_TOUCH() ((void)0)
#endif

static struct {
	struct sway_seat *armed_seat;
	uint32_t armed_at;
	bool armed;
	struct sway_seat *swallow_seat;
	struct wlr_input_device *swallow_device;
	uint32_t swallow_button;
	uint32_t swallow_at;
	bool swallow_release;
} pairing;

static void expire_swallowed_release(uint32_t now) {
	if (pairing.swallow_release &&
			(uint32_t)(now - pairing.swallow_at) > PAIR_WINDOW_MSEC) {
		pairing.swallow_release = false; PAIRING_TOUCH();
		pairing.swallow_seat = NULL;
		pairing.swallow_device = NULL;
	}
}

static bool enabled(void) {
	const char *value = getenv("POST_APOLLO_STAGE_DIRECTOR_PAIRING");
	return value && strcmp(value, "1") == 0;
}

static bool libinput_device(struct wlr_input_device *device,
		enum wlr_input_device_type type) {
#if WLR_HAS_LIBINPUT_BACKEND
	return device && device->type == type && wlr_input_device_is_libinput(device);
#else
	(void)device;
	(void)type;
	return false;
#endif
}

bool stage_director_news_pairing_key_press(struct sway_seat *seat,
		struct wlr_input_device *device, bool session_locked,
		bool shortcuts_inhibited,
		const xkb_keysym_t *raw_keysyms, size_t keysyms_len,
		uint32_t raw_modifiers, uint32_t time_msec) {
	expire_swallowed_release(time_msec);
	if (!time_msec || !enabled() || session_locked ||
			shortcuts_inhibited || !seat ||
			!libinput_device(device, WLR_INPUT_DEVICE_KEYBOARD) ||
			raw_modifiers != PAIR_MODIFIERS ||
			!raw_keysyms || keysyms_len != 1 ||
			raw_keysyms[0] != XKB_KEY_F12 ||
			pairing.swallow_release) {
		return false;
	}
	/* A fresh physical-key gesture revokes the previously selected host.
	 * The following click MUST be hit-tested, never inferred by namespace. */
	stage_director_news_pairing_clear_host();
	pairing.armed_seat = seat;
	pairing.armed_at = time_msec;
#ifdef SD_AUTOSCROLL_PAIRING_READ
    armed_epoch=seat_autoscroll_lifetime_epoch(seat);
#endif
	pairing.armed = true; PAIRING_TOUCH();
	sway_log(SWAY_INFO, "[stage-director][SD1][PAIR] armed via libinput "
			"keyboard; exact visible Weather layer required");
	return true;
}

bool stage_director_news_pairing_pointer_button(struct sway_seat *seat,
		struct wlr_input_device *device, uint32_t time_msec,
		bool session_locked, uint32_t button,
		enum wl_pointer_button_state state,
		double lx, double ly) {
	expire_swallowed_release(time_msec);
	/* A swallowed press also swallows exactly its matching release. */
	if (state == WL_POINTER_BUTTON_STATE_RELEASED &&
			pairing.swallow_release && pairing.swallow_seat == seat &&
			pairing.swallow_device == device &&
			pairing.swallow_button == button) {
		pairing.swallow_release = false; PAIRING_TOUCH();
		pairing.swallow_seat = NULL;
		pairing.swallow_device = NULL;
		return true;
	}
	if (!pairing.armed || state != WL_POINTER_BUTTON_STATE_PRESSED) {
		return false;
	}
	const bool fresh = (uint32_t)(time_msec - pairing.armed_at) <=
		PAIR_WINDOW_MSEC;
	const bool same_seat = seat == pairing.armed_seat;
	/* One pointer press, successful or not, consumes the ceremony. */
	pairing.armed = false; PAIRING_TOUCH();
	pairing.armed_seat = NULL;
	if (session_locked || !time_msec || !fresh || !same_seat ||
			!enabled() ||
			!libinput_device(device, WLR_INPUT_DEVICE_POINTER)) {
		sway_log(SWAY_DEBUG, "[stage-director][SD1][PAIR] denied: "
				"expired, seat mismatch or non-libinput pointer");
		return false;
	}
	/* Require left click and exact compositor scene hit; no transparent
	 * rectangle fallback, namespace scan, or focused-layer inference. */
	const bool selected = button == BTN_LEFT &&
		stage_director_news_pairing_select_at(seat, lx, ly);
	pairing.swallow_release = true; PAIRING_TOUCH();
	pairing.swallow_seat = seat;
	pairing.swallow_device = device;
	pairing.swallow_button = button;
	pairing.swallow_at = time_msec;
#ifdef SD_AUTOSCROLL_PAIRING_READ
    release_seat_epoch=seat_autoscroll_lifetime_epoch(seat);
    release_device_epoch=device_epoch(device);
#endif
	sway_log(SWAY_INFO, "[stage-director][SD1][PAIR] physical click "
			"selection %s; WATCH and all compositor actuation denied",
			selected ? "native-candidate" : "denied");
	return true;
}

#ifdef SD_AUTOSCROLL_PAIRING_READ
struct sd_pairing_snapshot stage_director_news_pairing_snapshot(
        struct sway_seat *seat, struct wlr_input_device *device,
        uint32_t button, uint32_t now) {
    uint64_t epoch=seat ? seat_autoscroll_lifetime_epoch(seat) : 0;
    struct sd_pairing_snapshot out={.revision=pairing_revision};
    if (!epoch || !now || !pairing_revision) return out;
    out.armed=pairing.armed && pairing.armed_seat==seat &&
        (uint32_t)(now-pairing.armed_at)<=PAIR_WINDOW_MSEC;
    out.release_pending=pairing.swallow_release && pairing.swallow_seat==seat &&
        (uint32_t)(now-pairing.swallow_at)<=PAIR_WINDOW_MSEC;
    if ((out.armed && epoch!=armed_epoch) ||
        (out.release_pending && (epoch!=release_seat_epoch || !release_device_epoch))) return out;
    if (out.release_pending && device && pairing.swallow_device==device &&
        button==pairing.swallow_button) {
        if (device_epoch(device)!=release_device_epoch) return out;
        out.exact_release=true;
    }
    out.valid=true;
    return out;
}
#endif
