#include <scenefx/types/wlr_scene.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <wayland-server-core.h>
#include <wlr/types/wlr_fractional_scale_v1.h>
#include <wlr/types/wlr_layer_shell_v1.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_subcompositor.h>
#include <wlr/types/wlr_xdg_shell.h>
#include "log.h"
#include "sway/scene_descriptor.h"
#include "sway/stage_director.h"
#include "sway/desktop/transaction.h"
#include "sway/input/cursor.h"
#include "sway/input/input-manager.h"
#include "sway/input/seat.h"
#include "sway/layers.h"
#include "sway/output.h"
#include "sway/server.h"
#include "sway/tree/arrange.h"
#include "sway/tree/workspace.h"

#ifdef SD_CI_NATIVE_SPATIAL_OBSERVE
/* Isolated, inherited-FD fixture. No global, IPC command, placement, focus,
 * seat, input or grouped-move capability. Only the fixture-created wl_client
 * zero can acquire its exact root + role. This is not a production protocol. */
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>

struct spatial_request {
    uint32_t op, client, root, role;
    uint64_t generation;
};
struct spatial_sample {
    uint32_t status, revision;
    uint64_t generation;
    int32_t x, y, width, height, committed_width, committed_height;
    char output[64];
};
static struct {
    struct wl_client *clients[2];
    struct wl_listener destroy[2];
    struct wl_event_source *control;
    struct sway_layer_surface *layer;
    struct wl_resource *root, *role;
    struct sway_output *output;
    uint64_t generation;
    uint32_t revision;
} spatial_ci;

static void spatial_ci_forget(struct sway_layer_surface *layer) {
    if (layer && spatial_ci.layer == layer) {
        spatial_ci.layer = NULL;
        spatial_ci.root = NULL;
        spatial_ci.role = NULL;
        spatial_ci.output = NULL;
    }
}
static void spatial_ci_client_gone(struct wl_listener *listener, void *data) {
    (void)data;
    for (size_t i = 0; i < 2; ++i) {
        if (listener == &spatial_ci.destroy[i]) {
            if (i == 0) spatial_ci_forget(spatial_ci.layer);
            spatial_ci.clients[i] = NULL;
            wl_list_remove(&listener->link);
            return;
        }
    }
}
static struct sway_layer_surface *spatial_ci_lookup(struct wl_client *caller,
        struct wl_resource *root_res, struct wl_resource *role_res) {
    if (!caller || caller != spatial_ci.clients[0] || !root_res || !role_res ||
            wl_resource_get_client(root_res) != caller ||
            wl_resource_get_client(role_res) != caller ||
            strcmp(wl_resource_get_class(root_res), "wl_surface") ||
            strcmp(wl_resource_get_class(role_res), "zwlr_layer_surface_v1")) return NULL;
    struct wlr_surface *root = wlr_surface_from_resource(root_res);
    struct wlr_layer_surface_v1 *role = wlr_layer_surface_v1_try_from_wlr_surface(root);
    struct sway_layer_surface *layer = role ? role->data : NULL;
    if (!layer || role->resource != role_res || role->surface != root ||
            layer->layer_surface != role || !root->mapped ||
            !layer->output || !layer->output->wlr_output ||
            !layer->output->wlr_output->enabled ||
            role->output != layer->output->wlr_output ||
            layer->desc.relative != &layer->tree->node ||
            role->current.actual_width <= 0 || role->current.actual_height <= 0 ||
            root->current.width <= 0 || root->current.height <= 0) return NULL;
    return layer;
}
static struct spatial_sample spatial_ci_request(struct spatial_request request) {
    struct spatial_sample result = {0};
    if (request.client > 1 || !spatial_ci.clients[request.client]) return result;
    struct wl_client *caller = spatial_ci.clients[request.client];
    struct wl_resource *root = wl_client_get_object(caller, request.root);
    struct wl_resource *role = request.role ? wl_client_get_object(caller, request.role) : NULL;
    /* QPA exposes the same-client wl_surface, not the private layer role.
     * Resolve that role from the exact root inside the compositor, never
     * by a namespace or client-provided numeric role from another connection. */
    if (!request.role && caller == spatial_ci.clients[0] && root &&
            !strcmp(wl_resource_get_class(root), "wl_surface")) {
        struct wlr_surface *surface = wlr_surface_from_resource(root);
        struct wlr_layer_surface_v1 *native_role = wlr_layer_surface_v1_try_from_wlr_surface(surface);
        if (native_role) role = native_role->resource;
    }
    struct sway_layer_surface *layer = spatial_ci_lookup(caller, root, role);
    if (!layer) return result;
    if (request.op == 1) {
        if (spatial_ci.layer || request.generation || spatial_ci.generation == UINT64_MAX)
            return result;
        spatial_ci.layer = layer;
        spatial_ci.root = root;
        spatial_ci.role = role;
        spatial_ci.output = layer->output;
        spatial_ci.generation++;
        spatial_ci.revision = 0;
    } else if (request.op != 2 || request.generation != spatial_ci.generation ||
            layer != spatial_ci.layer || root != spatial_ci.root || role != spatial_ci.role) {
        return result;
    }
    if (layer->output != spatial_ci.output || spatial_ci.revision == UINT32_MAX) {
        spatial_ci_forget(layer);
        return result;
    }
    int x, y;
    const struct wlr_layer_surface_v1 *lr = layer->layer_surface;
    if (!wlr_scene_node_coords(&layer->tree->node, &x, &y)) {
        spatial_ci_forget(layer);
        return result;
    }
    const char *output = layer->output->wlr_output->name;
    if (!output || strlen(output) >= sizeof(result.output)) {
        spatial_ci_forget(layer);
        return result;
    }
    result.status = 1;
    result.generation = spatial_ci.generation;
    result.revision = ++spatial_ci.revision;
    result.x = x;
    result.y = y;
    result.width = lr->current.actual_width;
    result.height = lr->current.actual_height;
    result.committed_width = lr->surface->current.width;
    result.committed_height = lr->surface->current.height;
    memcpy(result.output, output, strlen(output) + 1);
    return result;
}
static int spatial_ci_control(int fd, uint32_t mask, void *data) {
    (void)data;
    if (mask & (WL_EVENT_HANGUP | WL_EVENT_ERROR)) {
        wl_event_source_remove(spatial_ci.control);
        spatial_ci.control = NULL;
        close(fd);
        return 0;
    }
    struct spatial_request request;
    ssize_t bytes = recv(fd, &request, sizeof(request), MSG_TRUNC);
    struct spatial_sample reply = {0};
    if (bytes == (ssize_t)sizeof(request)) reply = spatial_ci_request(request);
    if (bytes > 0) (void)send(fd, &reply, sizeof(reply), MSG_NOSIGNAL);
    return 0;
}
static int spatial_ci_fd(const char *name) {
    const char *value = getenv(name);
    char *end = NULL;
    if (!value || !*value) return -1;
    errno = 0;
    long fd = strtol(value, &end, 10);
    if (errno || !end || *end || fd < 3 || fd > INT_MAX) return -1;
    return (int)fd;
}
bool sway_ci_spatial_observe_init(struct wl_display *display) {
    if (!getenv("SD_CI_NATIVE_SPATIAL") || strcmp(getenv("SD_CI_NATIVE_SPATIAL"), "1"))
        return true;
    if (!getenv("CI") || strcmp(getenv("CI"), "true") ||
            !getenv("GITHUB_ACTIONS") || strcmp(getenv("GITHUB_ACTIONS"), "true"))
        return false;
    int control = spatial_ci_fd("SD_CI_SPATIAL_CONTROL");
    int a = spatial_ci_fd("SD_CI_SPATIAL_OWNER"), b = spatial_ci_fd("SD_CI_SPATIAL_OTHER");
    if (control < 0 || a < 0 || b < 0 || control == a || control == b || a == b) return false;
    int socket_type = 0;
    socklen_t len = sizeof(socket_type);
    if (getsockopt(control, SOL_SOCKET, SO_TYPE, &socket_type, &len) ||
            socket_type != SOCK_SEQPACKET) return false;
    spatial_ci.clients[0] = wl_client_create(display, a);
    spatial_ci.clients[1] = wl_client_create(display, b);
    if (!spatial_ci.clients[0] || !spatial_ci.clients[1]) return false;
    for (size_t i = 0; i < 2; ++i) {
        spatial_ci.destroy[i].notify = spatial_ci_client_gone;
        wl_client_add_destroy_listener(spatial_ci.clients[i], &spatial_ci.destroy[i]);
    }
    spatial_ci.control = wl_event_loop_add_fd(wl_display_get_event_loop(display),
        control, WL_EVENT_READABLE, spatial_ci_control, NULL);
    return spatial_ci.control != NULL;
}
#endif

#ifdef SD_CI_PROJECTOR_GROUPED_ARRANGE
/* Private test seam only. No Wayland global, IPC command, keybind, launch
 * contract or end-user setting. One prequalified fixture owner at a time. */
static struct {
	struct wl_client *client;
	struct wl_resource *role, *root;
	struct sway_layer_surface *layer;
	struct sway_output *output;
	uint64_t epoch;
	int requested_x, requested_y;
	bool active;
} ci_projector;

static bool ci_projector_eligible(struct sway_layer_surface *layer) {
	if (!layer || server.session_lock.lock || !layer->output ||
			!layer->output->wlr_output || !layer->output->wlr_output->enabled) {
		return false;
	}
	const struct wlr_layer_surface_v1 *role = layer->layer_surface;
	return role->surface->mapped && role->current.exclusive_zone == 0 &&
		role->current.layer == ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY &&
		role->current.keyboard_interactive == ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE;
}

static void ci_projector_forget(struct sway_layer_surface *layer) {
	if (ci_projector.layer == layer) {
		memset(&ci_projector, 0, sizeof(ci_projector));
	}
}

static void ci_projector_arrange(struct sway_layer_surface *layer,
		const struct wlr_box *usable) {
	if (ci_projector.layer != layer) {
		return;
	}
	if (!ci_projector_eligible(layer) || layer->output != ci_projector.output) {
		ci_projector_forget(layer);
		return;
	}
	if (!ci_projector.active) {
		return;
	}
	int width = layer->layer_surface->surface->current.width;
	int height = layer->layer_surface->surface->current.height;
	if (width <= 0 || height <= 0 || width > usable->width || height > usable->height) {
		ci_projector_forget(layer);
		return;
	}
	int x = ci_projector.requested_x, y = ci_projector.requested_y;
	const int max_x = usable->x + usable->width - width;
	const int max_y = usable->y + usable->height - height;
	x = x < usable->x ? usable->x : x > max_x ? max_x : x;
	y = y < usable->y ? usable->y : y > max_y ? max_y : y;
	wlr_scene_node_set_position(&layer->tree->node, x, y);
}

__attribute__((visibility("default"))) bool sway_ci_projector_bind(
		struct wl_client *trusted, struct wl_resource *root_resource,
		struct wl_resource *role_resource, uint64_t epoch) {
	if (!trusted || !root_resource || !role_resource || !epoch || ci_projector.layer ||
			wl_resource_get_client(root_resource) != trusted ||
			wl_resource_get_client(role_resource) != trusted) {
		return false;
	}
	struct wlr_surface *root_surface = wlr_surface_from_resource(root_resource);
	struct wlr_layer_surface_v1 *role = wlr_layer_surface_v1_try_from_wlr_surface(root_surface);
	struct sway_layer_surface *layer = role ? role->data : NULL;
	if (!ci_projector_eligible(layer) || role->resource != role_resource ||
			role->surface != root_surface || layer->desc.relative != &layer->tree->node) {
		return false;
	}
	ci_projector.client = trusted;
	ci_projector.root = root_resource;
	ci_projector.role = role_resource;
	ci_projector.layer = layer;
	ci_projector.output = layer->output;
	ci_projector.epoch = epoch;
	return true;
}

__attribute__((visibility("default"))) bool sway_ci_projector_move(
		struct wl_client *client, struct wl_resource *root_resource,
		struct wl_resource *role_resource, uint64_t epoch,
		int x, int y, int *out_x, int *out_y) {
	struct sway_layer_surface *layer = ci_projector.layer;
	if (!layer || client != ci_projector.client || root_resource != ci_projector.root ||
			role_resource != ci_projector.role || epoch != ci_projector.epoch ||
			!ci_projector_eligible(layer) || layer->output != ci_projector.output ||
			!out_x || !out_y || x < -10000 || x > 10000 || y < -10000 || y > 10000) {
		return false;
	}
	ci_projector.requested_x = x;
	ci_projector.requested_y = y;
	ci_projector.active = true;
	/* The normal arrange owns both scene planes. No seat/cursor operations. */
	arrange_layers(layer->output);
	return ci_projector.active &&
		wlr_scene_node_coords(&layer->tree->node, out_x, out_y);
}
__attribute__((visibility("default"))) bool sway_ci_projector_snapshot(
		struct wl_client *client, struct wl_resource *root_resource,
		struct wl_resource *role_resource, uint64_t epoch,
		struct sway_output **output, int *x, int *y, int *lx, int *ly) {
	struct sway_layer_surface *layer = ci_projector.layer;
	if (!layer || client != ci_projector.client || root_resource != ci_projector.root ||
			role_resource != ci_projector.role || epoch != ci_projector.epoch ||
			!ci_projector_eligible(layer) || layer->output != ci_projector.output) {
		return false;
	}
	*output = layer->output;
	return wlr_scene_node_coords(&layer->tree->node, x, y) &&
		wlr_scene_node_coords(&layer->tree->node.parent->node, lx, ly);
}

#endif

struct wlr_layer_surface_v1 *toplevel_layer_surface_from_surface(
		struct wlr_surface *surface) {
	struct wlr_layer_surface_v1 *layer;
	do {
		if (!surface) {
			return NULL;
		}
		// Topmost layer surface
		if ((layer = wlr_layer_surface_v1_try_from_wlr_surface(surface))) {
			return layer;
		}
		// Layer subsurface
		if (wlr_subsurface_try_from_wlr_surface(surface)) {
			surface = wlr_surface_get_root_surface(surface);
			continue;
		}

		// Layer surface popup
		struct wlr_xdg_surface *xdg_surface = NULL;
		if ((xdg_surface = wlr_xdg_surface_try_from_wlr_surface(surface)) &&
				xdg_surface->role == WLR_XDG_SURFACE_ROLE_POPUP && xdg_surface->popup != NULL) {
			if (!xdg_surface->popup->parent) {
				return NULL;
			}
			surface = wlr_surface_get_root_surface(xdg_surface->popup->parent);
			continue;
		}

		// Return early if the surface is not a layer/xdg_popup/sub surface
		return NULL;
	} while (true);
}

void layer_apply_criteria(struct sway_layer_surface *surface, struct layer_criteria *criteria) {
	if (criteria) {
		surface->corner_radius = criteria->corner_radius;
		surface->blur_enabled = criteria->blur_enabled;
		surface->blur_xray = criteria->blur_xray;
		surface->blur_ignore_transparent = criteria->blur_ignore_transparent;
		surface->shadow_enabled = criteria->shadow_enabled;
	} else {
		// Reset
		surface->corner_radius = 0;
		surface->blur_enabled = false;
		surface->blur_xray = false;
		surface->blur_ignore_transparent = false;
		surface->shadow_enabled = false;
	}
}

static void layer_parse_criteria(struct sway_layer_surface *surface) {
	if (!surface || !surface->layer_surface
			|| surface->layer_surface->current.layer < ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM) {
		return;
	}
	struct layer_criteria *criteria = layer_criteria_for_namespace(surface->layer_surface->namespace);
	layer_apply_criteria(surface, criteria);
}

static void arrange_surface(struct sway_output *output, const struct wlr_box *full_area,
		struct wlr_box *usable_area, struct wlr_scene_tree *tree, bool exclusive) {
	struct wlr_scene_node *node;
	wl_list_for_each(node, &tree->children, link) {
		struct sway_layer_surface *surface = scene_descriptor_try_get(node,
			SWAY_SCENE_DESC_LAYER_SHELL);
		// surface could be null during destruction
		if (!surface) {
			continue;
		}

		if (!surface->scene->layer_surface->initialized) {
			continue;
		}

		if ((surface->scene->layer_surface->current.exclusive_zone > 0) != exclusive) {
			continue;
		}

		wlr_scene_node_set_enabled(&surface->blur_node->node, surface->blur_enabled);
		wlr_scene_blur_set_size(surface->blur_node, surface->layer_surface->surface->current.width,
			surface->layer_surface->surface->current.height);

		wlr_scene_node_set_enabled(&surface->shadow_node->node, surface->shadow_enabled);

		if (surface->shadow_enabled) {
			// Adjust the size and position of the shadow node
			wlr_scene_shadow_set_size(surface->shadow_node,
					surface->layer_surface->surface->current.width + config->shadow_blur_sigma * 2,
					surface->layer_surface->surface->current.height + config->shadow_blur_sigma * 2);
			int x = config->shadow_offset_x - config->shadow_blur_sigma;
			int y = config->shadow_offset_y - config->shadow_blur_sigma;
			wlr_scene_node_set_position(&surface->shadow_node->node, x, y);

			wlr_scene_shadow_set_clipped_region(surface->shadow_node, (struct clipped_region) {
					.corners = corner_radii_all(surface->corner_radius),
					.area = {
						.x = -x,
						.y = -y,
						.width = surface->layer_surface->surface->current.width,
						.height = surface->layer_surface->surface->current.height,
					},
			});
		}

		wlr_scene_layer_surface_v1_configure(surface->scene, full_area, usable_area);
#ifdef SD_CI_PROJECTOR_GROUPED_ARRANGE
		ci_projector_arrange(surface, usable_area);
#endif
	}
}

void arrange_layers(struct sway_output *output) {
	struct wlr_box usable_area = { 0 };
	wlr_output_effective_resolution(output->wlr_output,
			&usable_area.width, &usable_area.height);
	const struct wlr_box full_area = usable_area;

	arrange_surface(output, &full_area, &usable_area, output->layers.shell_overlay, true);
	arrange_surface(output, &full_area, &usable_area, output->layers.shell_top, true);
	arrange_surface(output, &full_area, &usable_area, output->layers.shell_bottom, true);
	arrange_surface(output, &full_area, &usable_area, output->layers.shell_background, true);

	arrange_surface(output, &full_area, &usable_area, output->layers.shell_overlay, false);
	arrange_surface(output, &full_area, &usable_area, output->layers.shell_top, false);
	arrange_surface(output, &full_area, &usable_area, output->layers.shell_bottom, false);
	arrange_surface(output, &full_area, &usable_area, output->layers.shell_background, false);

	if (!wlr_box_equal(&usable_area, &output->usable_area)) {
		sway_log(SWAY_DEBUG, "Usable area changed, rearranging output");
		output->usable_area = usable_area;
		arrange_output(output);
	} else {
		arrange_popups(root->layers.popup);
	}

	// Find topmost keyboard interactive layer, if such a layer exists
	struct wlr_scene_tree *layers_above_shell[] = {
		output->layers.shell_overlay,
		output->layers.shell_top,
	};
	size_t nlayers = sizeof(layers_above_shell) / sizeof(layers_above_shell[0]);
	struct wlr_scene_node *node;
	struct sway_layer_surface *topmost = NULL;
	for (size_t i = 0; i < nlayers; ++i) {
		wl_list_for_each_reverse(node,
				&layers_above_shell[i]->children, link) {
			struct sway_layer_surface *surface = scene_descriptor_try_get(node,
				SWAY_SCENE_DESC_LAYER_SHELL);
			if (surface && surface->layer_surface->current.keyboard_interactive
					== ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE &&
					surface->layer_surface->surface->mapped) {
				topmost = surface;
				break;
			}
		}
		if (topmost != NULL) {
			break;
		}
	}

	struct sway_seat *seat;
	wl_list_for_each(seat, &server.input->seats, link) {
		seat->has_exclusive_layer = false;
		if (topmost != NULL) {
			seat_set_focus_layer(seat, topmost->layer_surface);
		} else if (seat->focused_layer &&
				seat->focused_layer->current.keyboard_interactive
					!= ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE) {
			seat_set_focus_layer(seat, NULL);
		}
	}
}

static struct wlr_scene_tree *sway_layer_get_scene(struct sway_output *output,
		enum zwlr_layer_shell_v1_layer type) {
	switch (type) {
	case ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND:
		return output->layers.shell_background;
	case ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM:
		return output->layers.shell_bottom;
	case ZWLR_LAYER_SHELL_V1_LAYER_TOP:
		return output->layers.shell_top;
	case ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY:
		return output->layers.shell_overlay;
	}

	sway_assert(false, "unreachable");
	return NULL;
}

static struct sway_layer_surface *sway_layer_surface_create(
		struct wlr_scene_layer_surface_v1 *scene) {
	struct sway_layer_surface *surface = calloc(1, sizeof(*surface));
	if (!surface) {
		sway_log(SWAY_ERROR, "Could not allocate a scene_layer surface");
		return NULL;
	}

	struct wlr_scene_tree *popups = wlr_scene_tree_create(root->layers.popup);
	if (!popups) {
		sway_log(SWAY_ERROR, "Could not allocate a scene_layer popup node");
		free(surface);
		return NULL;
	}

	surface->desc.relative = &scene->tree->node;

	if (!scene_descriptor_assign(&popups->node,
			SWAY_SCENE_DESC_POPUP, &surface->desc)) {
		sway_log(SWAY_ERROR, "Failed to allocate a popup scene descriptor");
		wlr_scene_node_destroy(&popups->node);
		free(surface);
		return NULL;
	}

	surface->tree = scene->tree;
	surface->scene = scene;
	surface->layer_surface = scene->layer_surface;
	surface->popups = popups;
	surface->layer_surface->data = surface;

	// Effects
	surface->corner_radius = 0;
	surface->blur_enabled = false;
	surface->blur_xray = false;
	surface->blur_ignore_transparent = false;
	surface->shadow_enabled = false;

	bool failed = false;
	surface->blur_node = alloc_scene_blur(surface->tree, 0, 0, &failed);
	surface->shadow_node = alloc_scene_shadow(surface->tree, 0, 0,
			0, config->shadow_blur_sigma, config->shadow_color, &failed);
	if (failed) {
		sway_log(SWAY_ERROR, "Failed to allocate a shadow node");
		wlr_scene_node_destroy(&popups->node);
		free(surface);
		return NULL;
	}

	return surface;
}

static struct sway_layer_surface *find_mapped_layer_by_client(
		struct wl_client *client, struct sway_output *ignore_output) {
	for (int i = 0; i < root->outputs->length; ++i) {
		struct sway_output *output = root->outputs->items[i];
		if (output == ignore_output) {
			continue;
		}
		// For now we'll only check the overlay layer
		struct wlr_scene_node *node;
		wl_list_for_each (node, &output->layers.shell_overlay->children, link) {
			struct sway_layer_surface *surface = scene_descriptor_try_get(node,
				SWAY_SCENE_DESC_LAYER_SHELL);
			if (!surface) {
				continue;
			}

			struct wlr_layer_surface_v1 *layer_surface = surface->layer_surface;
			struct wl_resource *resource = layer_surface->resource;
			if (wl_resource_get_client(resource) == client
					&& layer_surface->surface->mapped) {
				return surface;
			}
		}
	}
	return NULL;
}

static void handle_node_destroy(struct wl_listener *listener, void *data) {
	struct sway_layer_surface *layer =
		wl_container_of(listener, layer, node_destroy);

	#ifdef SD_CI_PROJECTOR_GROUPED_ARRANGE
	ci_projector_forget(layer);
#endif
	#ifdef SD_CI_NATIVE_SPATIAL_OBSERVE
	spatial_ci_forget(layer);
#endif
	stage_director_layer_destroyed(layer);

	// destroy the scene descriptor straight away if it exists, otherwise
	// we will try to reflow still considering the destroyed node.
	scene_descriptor_destroy(&layer->tree->node, SWAY_SCENE_DESC_LAYER_SHELL);

	// Determine if this layer is being used by an exclusive client. If it is,
	// try and find another layer owned by this client to pass focus to.
	struct sway_seat *seat = input_manager_get_default_seat();
	struct wl_client *client =
		wl_resource_get_client(layer->layer_surface->resource);
	if (!server.session_lock.lock) {
		struct sway_layer_surface *consider_layer =
			find_mapped_layer_by_client(client, layer->output);
		if (consider_layer) {
			seat_set_focus_layer(seat, consider_layer->layer_surface);
		}
	}

	struct wlr_layer_surface_v1 *wlr_layer_surface = layer->layer_surface;
	if (wlr_layer_surface->current.layer == ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND ||
		wlr_layer_surface->current.layer == ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM) {
		if (layer->output) {
			wlr_scene_optimized_blur_mark_dirty(layer->output->layers.blur_layer);
		}
	}

	if (layer->output) {
		arrange_layers(layer->output);
		transaction_commit_dirty();
	}

	wlr_scene_node_destroy(&layer->popups->node);

	wl_list_remove(&layer->map.link);
	wl_list_remove(&layer->unmap.link);
	wl_list_remove(&layer->surface_commit.link);
	wl_list_remove(&layer->node_destroy.link);
	wl_list_remove(&layer->new_popup.link);

	layer->layer_surface->data = NULL;

	wl_list_remove(&layer->link);
	free(layer);
}

static void handle_surface_commit(struct wl_listener *listener, void *data) {
	struct sway_layer_surface *surface =
		wl_container_of(listener, surface, surface_commit);

	struct wlr_layer_surface_v1 *layer_surface = surface->layer_surface;

	// Rerender the optimized blur on change
	if (layer_surface->current.layer ==
			ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND ||
		layer_surface->current.layer == ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM) {
		if (surface->output) {
			wlr_scene_optimized_blur_mark_dirty(surface->output->layers.blur_layer);
		}
	}

	uint32_t committed = layer_surface->current.committed;
	if (layer_surface->initialized && committed & WLR_LAYER_SURFACE_V1_STATE_LAYER) {
		enum zwlr_layer_shell_v1_layer layer_type = layer_surface->current.layer;
		struct wlr_scene_tree *output_layer = sway_layer_get_scene(
			surface->output, layer_type);
		wlr_scene_node_reparent(&surface->scene->tree->node, output_layer);
	}

	if (layer_surface->initial_commit || committed || layer_surface->surface->mapped != surface->mapped) {
		surface->mapped = layer_surface->surface->mapped;
		arrange_layers(surface->output);
		transaction_commit_dirty();
	}

	stage_director_layer_committed(surface);
}

static void handle_map(struct wl_listener *listener, void *data) {
	struct sway_layer_surface *surface = wl_container_of(listener,
			surface, map);

	struct wlr_layer_surface_v1 *layer_surface =
				surface->scene->layer_surface;

	layer_parse_criteria(surface);
	wlr_scene_node_lower_to_bottom(&surface->shadow_node->node);
	wlr_scene_node_lower_to_bottom(&surface->blur_node->node);

	// focus on new surface
	if (layer_surface->current.keyboard_interactive &&
			(layer_surface->current.layer == ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY ||
			layer_surface->current.layer == ZWLR_LAYER_SHELL_V1_LAYER_TOP)) {
		struct sway_seat *seat;
		wl_list_for_each(seat, &server.input->seats, link) {
			// but only if the currently focused layer has a lower precedence
			if (!seat->focused_layer ||
					seat->focused_layer->current.layer >= layer_surface->current.layer) {
				seat_set_focus_layer(seat, layer_surface);
			}
		}
		arrange_layers(surface->output);
	}

	stage_director_layer_mapped(surface);
	cursor_rebase_all();
}

static void handle_unmap(struct wl_listener *listener, void *data) {
	struct sway_layer_surface *surface = wl_container_of(
			listener, surface, unmap);

	#ifdef SD_CI_PROJECTOR_GROUPED_ARRANGE
	ci_projector_forget(surface);
#endif
	#ifdef SD_CI_NATIVE_SPATIAL_OBSERVE
	spatial_ci_forget(surface);
#endif
	stage_director_layer_unmapped(surface);

	struct sway_seat *seat;
	wl_list_for_each(seat, &server.input->seats, link) {
		if (seat->focused_layer == surface->layer_surface) {
			seat_set_focus_layer(seat, NULL);
		}
	}

	cursor_rebase_all();
}

static void popup_handle_destroy(struct wl_listener *listener, void *data) {
	struct sway_layer_popup *popup =
		wl_container_of(listener, popup, destroy);

	wl_list_remove(&popup->destroy.link);
	wl_list_remove(&popup->new_popup.link);
	wl_list_remove(&popup->commit.link);
	wl_list_remove(&popup->reposition.link);
	free(popup);
}

static void popup_unconstrain(struct sway_layer_popup *popup) {
	struct wlr_xdg_popup *wlr_popup = popup->wlr_popup;
	struct sway_output *output = popup->toplevel->output;

	// if a client tries to create a popup while we are in the process of destroying
	// its output, don't crash.
	if (!output) {
		return;
	}

	int lx, ly;
	wlr_scene_node_coords(&popup->toplevel->scene->tree->node, &lx, &ly);

	// the output box expressed in the coordinate system of the toplevel parent
	// of the popup
	struct wlr_box output_toplevel_sx_box = {
		.x = output->lx - lx,
		.y = output->ly - ly,
		.width = output->width,
		.height = output->height,
	};

	wlr_xdg_popup_unconstrain_from_box(wlr_popup, &output_toplevel_sx_box);
}

static void popup_handle_commit(struct wl_listener *listener, void *data) {
	struct sway_layer_popup *popup = wl_container_of(listener, popup, commit);
	if (popup->wlr_popup->base->initial_commit) {
		popup_unconstrain(popup);
	}
}

static void popup_handle_reposition(struct wl_listener *listener, void *data) {
	struct sway_layer_popup *popup = wl_container_of(listener, popup, reposition);
	popup_unconstrain(popup);
}

static void popup_handle_new_popup(struct wl_listener *listener, void *data);

static struct sway_layer_popup *create_popup(struct wlr_xdg_popup *wlr_popup,
		struct sway_layer_surface *toplevel, struct wlr_scene_tree *parent) {
	struct sway_layer_popup *popup = calloc(1, sizeof(*popup));
	if (popup == NULL) {
		return NULL;
	}

	popup->toplevel = toplevel;
	popup->wlr_popup = wlr_popup;
	popup->scene = wlr_scene_xdg_surface_create(parent,
		wlr_popup->base);

	if (!popup->scene) {
		free(popup);
		return NULL;
	}

	popup->destroy.notify = popup_handle_destroy;
	wl_signal_add(&wlr_popup->events.destroy, &popup->destroy);
	popup->new_popup.notify = popup_handle_new_popup;
	wl_signal_add(&wlr_popup->base->events.new_popup, &popup->new_popup);
	popup->commit.notify = popup_handle_commit;
	wl_signal_add(&wlr_popup->base->surface->events.commit, &popup->commit);
	popup->reposition.notify = popup_handle_reposition;
	wl_signal_add(&wlr_popup->events.reposition, &popup->reposition);

	return popup;
}

static void popup_handle_new_popup(struct wl_listener *listener, void *data) {
	struct sway_layer_popup *sway_layer_popup =
		wl_container_of(listener, sway_layer_popup, new_popup);
	struct wlr_xdg_popup *wlr_popup = data;
	create_popup(wlr_popup, sway_layer_popup->toplevel, sway_layer_popup->scene);
}

static void handle_new_popup(struct wl_listener *listener, void *data) {
	struct sway_layer_surface *sway_layer_surface =
		wl_container_of(listener, sway_layer_surface, new_popup);
	struct wlr_xdg_popup *wlr_popup = data;
	create_popup(wlr_popup, sway_layer_surface, sway_layer_surface->popups);
}

void handle_layer_shell_surface(struct wl_listener *listener, void *data) {
	struct wlr_layer_surface_v1 *layer_surface = data;
	sway_log(SWAY_DEBUG, "new layer surface: namespace %s layer %d anchor %" PRIu32
			" size %" PRIu32 "x%" PRIu32 " margin %" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",",
		layer_surface->namespace,
		layer_surface->pending.layer,
		layer_surface->pending.anchor,
		layer_surface->pending.desired_width,
		layer_surface->pending.desired_height,
		layer_surface->pending.margin.top,
		layer_surface->pending.margin.right,
		layer_surface->pending.margin.bottom,
		layer_surface->pending.margin.left);

	if (!layer_surface->output) {
		// Assign last active output
		struct sway_output *output = NULL;
		struct sway_seat *seat = input_manager_get_default_seat();
		if (seat) {
			struct sway_workspace *ws = seat_get_focused_workspace(seat);
			if (ws != NULL) {
				output = ws->output;
			}
		}
		if (!output || output == root->fallback_output) {
			if (!root->outputs->length) {
				sway_log(SWAY_ERROR,
						"no output to auto-assign layer surface '%s' to",
						layer_surface->namespace);
				wlr_layer_surface_v1_destroy(layer_surface);
				return;
			}
			output = root->outputs->items[0];
		}
		layer_surface->output = output->wlr_output;
	}

	struct sway_output *output = layer_surface->output->data;

	enum zwlr_layer_shell_v1_layer layer_type = layer_surface->pending.layer;
	struct wlr_scene_tree *output_layer = sway_layer_get_scene(
		output, layer_type);
	struct wlr_scene_layer_surface_v1 *scene_surface =
		wlr_scene_layer_surface_v1_create(output_layer, layer_surface);
	if (!scene_surface) {
		sway_log(SWAY_ERROR, "Could not allocate a layer_surface_v1");
		return;
	}

	struct sway_layer_surface *surface =
		sway_layer_surface_create(scene_surface);
	if (!surface) {
		wlr_layer_surface_v1_destroy(layer_surface);

		sway_log(SWAY_ERROR, "Could not allocate a sway_layer_surface");
		return;
	}

	if (!scene_descriptor_assign(&scene_surface->tree->node,
			SWAY_SCENE_DESC_LAYER_SHELL, surface)) {
		sway_log(SWAY_ERROR, "Failed to allocate a layer surface descriptor");
		// destroying the layer_surface will also destroy its corresponding
		// scene node
		wlr_layer_surface_v1_destroy(layer_surface);
		return;
	}

	surface->output = output;
	wl_list_insert(&output->layer_surfaces, &surface->link);

	// now that the surface's output is known, we can advertise its scale
	wlr_fractional_scale_v1_notify_scale(surface->layer_surface->surface,
		layer_surface->output->scale);
	wlr_surface_set_preferred_buffer_scale(surface->layer_surface->surface,
		ceil(layer_surface->output->scale));

	surface->surface_commit.notify = handle_surface_commit;
	wl_signal_add(&layer_surface->surface->events.commit,
		&surface->surface_commit);
	surface->map.notify = handle_map;
	wl_signal_add(&layer_surface->surface->events.map, &surface->map);
	surface->unmap.notify = handle_unmap;
	wl_signal_add(&layer_surface->surface->events.unmap, &surface->unmap);
	surface->new_popup.notify = handle_new_popup;
	wl_signal_add(&layer_surface->events.new_popup, &surface->new_popup);

	surface->node_destroy.notify = handle_node_destroy;
	wl_signal_add(&scene_surface->tree->node.events.destroy, &surface->node_destroy);
}

void destroy_layers(struct sway_output *output) {
	struct sway_layer_surface *layer, *layer_tmp;
	wl_list_for_each_safe(layer, layer_tmp, &output->layer_surfaces, link) {
		layer->output = NULL;
		wlr_layer_surface_v1_destroy(layer->layer_surface);
	}
}
