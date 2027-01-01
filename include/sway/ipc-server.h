#ifndef _SWAY_IPC_SERVER_H
#define _SWAY_IPC_SERVER_H
#include <sys/socket.h>
#include "sway/config.h"
#include "sway/input/input-manager.h"
#include "sway/tree/container.h"
#include "ipc.h"
#include "sway/input/post_apollo_mouse_learn_policy.h"

struct sway_server;

void ipc_init(struct sway_server *server);

struct sockaddr_un *ipc_user_sockaddr(void);

void ipc_event_workspace(struct sway_workspace *old,
		struct sway_workspace *new, const char *change);
void ipc_event_window(struct sway_container *window, const char *change);
void ipc_event_barconfig_update(struct bar_config *bar);
void ipc_event_bar_state_update(struct bar_config *bar);
void ipc_event_mode(const char *mode, bool pango);
void ipc_event_shutdown(const char *reason);
void ipc_event_binding(struct sway_binding *binding);
void ipc_event_input(const char *change, struct sway_input_device *device);
void ipc_event_output(void);
bool ipc_pa_pad_action(struct sway_input_device *device, unsigned group,
		unsigned mode, const char *kind, unsigned index, int direction,
		uint32_t time_msec);
uint64_t ipc_pa_pad_generation(void);
bool ipc_pa_pad_bound(struct sway_input_device *device,unsigned group,unsigned mode,const char *kind,unsigned index);
void ipc_pa_pad_device_removed(struct sway_input_device *device);
bool ipc_pa_mouse_learn_eligible(struct sway_input_device *device);
void ipc_pa_mouse_learn_removed(struct sway_input_device *device);
void ipc_pa_mouse_learn_observe(struct sway_seat *seat, struct wlr_input_device *wlr,
        enum pa_mouse_learn_kind kind, uint32_t code, bool pressed);

#endif
