#include <wlr/interfaces/wlr_buffer.h>
#include <wlr/types/wlr_scene.h>

/* A disconnected stock-wlroots scene analogue, no compositor startup,
 * output capture, actual XDG/MapLibre crop, focus or input event. The buffer
 * dimensions are synthetic; these operations touch real wlroots scene nodes.
 * Production's SceneFX wlr_scene_subsurface_tree_set_clip remains separate. */
struct fixture_scene {
    struct wl_resource *bound_root;
    struct wlr_scene_tree *actor, *source_parent, *overlay, *popup;
    struct wlr_scene_buffer *buffer;
    unsigned retires, popup_destroys;
    struct wl_listener popup_destroy;
};

static void mock_destroy(struct wlr_buffer *buffer) { (void)buffer; }
static const struct wlr_buffer_impl mock_buffer = {.destroy = mock_destroy};

static bool deny_input(struct wlr_scene_buffer *buffer, double *x, double *y) {
    (void)buffer;
    (void)x;
    (void)y;
    return false;
}

static void popup_destroyed(struct wl_listener *listener, void *event) {
    (void)event;
    struct fixture_scene *view = wl_container_of(listener, view, popup_destroy);
    view->popup_destroys++;
    wl_list_remove(&listener->link);
}

static void fixture_scene_retire(void *context) {
    struct fixture_scene *view = context;
    view->retires++;
    wlr_scene_node_set_enabled(&view->actor->node, false);
    if (view->popup) {
        wlr_scene_node_destroy(&view->popup->node);
        view->popup = NULL;
    }
    wlr_scene_node_reparent(&view->actor->node, view->source_parent);
    wlr_scene_node_set_position(&view->actor->node, 20, 25);
}

static bool fixture_scene_place(struct fixture_scene *view,
        struct stage_director_company_pre_admission *lease,
        struct wlr_scene_tree *requested,
        struct wl_resource *resource,
        const struct stage_director_company_pre_admission_seat *seat,
        const struct stage_director_company_actor_pair_evidence *fresh,
        struct stage_director_company_birth_pidfd *source_birth) {
    if (!view || requested != view->actor || !resource ||
            resource != view->bound_root || resource != lease->actor ||
            !requested->node.enabled || requested->node.parent != view->source_parent ||
            !stage_director_company_pre_admission_current(lease, seat, fresh, source_birth))
        return false;
    const struct stage_director_company_actor_pair_result pair =
        stage_director_company_actor_pair_probe(fresh);
    const struct stage_director_rect target = pair.viewport_global;
    if (pair.status != SD_COMPANY_PAIR_EXACT_ELF_CANDIDATE_ONLY ||
            target.width <= 0 || target.height <= 0 ||
            target.width > view->buffer->buffer->width || target.height > view->buffer->buffer->height)
        return false;
    int ox = 0, oy = 0;
    if (!wlr_scene_node_coords(&view->overlay->node, &ox, &oy) ||
            !stage_director_company_pre_admission_watch_private_scene(lease, fixture_scene_retire, view))
        return false;
    wlr_scene_node_set_enabled(&requested->node, false);
    wlr_scene_node_reparent(&requested->node, view->overlay);
    wlr_scene_node_set_position(&requested->node, target.x - ox, target.y - oy);
    const struct wlr_fbox src = {.width = target.width, .height = target.height};
    wlr_scene_buffer_set_source_box(view->buffer, &src);
    wlr_scene_buffer_set_dest_size(view->buffer, target.width, target.height);
    view->buffer->point_accepts_input = deny_input;
    wlr_scene_node_set_enabled(&requested->node, true);
    return true;
}

static void witness_stock_scene(struct stage_director_company_pre_admission *s,
        struct wl_event_loop *loop, struct wl_resource *role,
        struct wl_resource *host, struct wl_resource *actor, struct wl_resource *neighbor,
        struct stage_director_company_pre_admission_seat *seat,
        const struct stage_director_company_actor_pair_evidence *fresh,
        struct stage_director_company_birth_pidfd *birth) {
    struct wlr_scene *scene = wlr_scene_create();
    assert(scene);
    struct fixture_scene view = {.bound_root = actor,
        .source_parent = wlr_scene_tree_create(&scene->tree),
        .overlay = wlr_scene_tree_create(&scene->tree)};
    assert(view.source_parent && view.overlay);
    view.actor = wlr_scene_tree_create(view.source_parent);
    struct wlr_scene_tree *adjacent = wlr_scene_tree_create(view.source_parent);
    assert(view.actor && adjacent);
    wlr_scene_node_set_position(&view.overlay->node, 19, 21);
    wlr_scene_node_set_position(&view.actor->node, 20, 25);
    wlr_scene_node_set_position(&adjacent->node, 810, 22);
    struct wlr_buffer stock = {0};
    wlr_buffer_init(&stock, &mock_buffer, 680, 470);
    view.buffer = wlr_scene_buffer_create(view.actor, &stock);
    assert(view.buffer);
    assert(!fixture_scene_place(&view,s,view.actor,actor,seat,fresh,birth)); /* off before begin */
    assert(stage_director_company_pre_admission_begin(s,loop,role,host,actor,seat,fresh,birth,250));
    assert(!fixture_scene_place(&view,s,adjacent,actor,seat,fresh,birth));
    assert(!fixture_scene_place(&view,s,view.actor,neighbor,seat,fresh,birth));
    wlr_scene_node_set_enabled(&view.actor->node, false);
    assert(!fixture_scene_place(&view,s,view.actor,actor,seat,fresh,birth));
    wlr_scene_node_set_enabled(&view.actor->node, true);
    assert(fixture_scene_place(&view,s,view.actor,actor,seat,fresh,birth));
    int x, y;
    assert(wlr_scene_node_coords(&view.actor->node, &x, &y) && x == 312 && y == 159);
    assert(view.actor->node.parent == view.overlay &&
        view.buffer->src_box.width == 650 && view.buffer->src_box.height == 450 &&
        view.buffer->dst_width == 650 && view.buffer->dst_height == 450);
    assert(adjacent->node.parent == view.source_parent && adjacent->node.enabled &&
        adjacent->node.x == 810 && adjacent->node.y == 22);
    double sx, sy;
    assert(!wlr_scene_node_at(&scene->tree.node, 320, 200, &sx, &sy)); /* no hit/input grant */
    view.popup = wlr_scene_tree_create(view.actor);
    assert(view.popup);
    view.popup_destroy.notify = popup_destroyed;
    wl_signal_add(&view.popup->node.events.destroy, &view.popup_destroy);
    /* Actual Wayland timer closes the lease and synchronously retires the
     * exact branch and its owned popup; adjacent client is unchanged. */
    for (int i = 0; s->active && i < 4; ++i) assert(wl_event_loop_dispatch(loop, 100) >= 0);
    assert(!s->active && !view.actor->node.enabled && view.actor->node.parent == view.source_parent &&
        view.retires == 1 && view.popup_destroys == 1 && !view.popup && adjacent->node.enabled);
    assert(!fixture_scene_place(&view,s,view.actor,actor,seat,fresh,birth));
    stage_director_company_pre_admission_close(s);
    assert(view.retires == 1);
    wlr_scene_node_destroy(&scene->tree.node);
    wlr_buffer_drop(&stock);
    seat->operator_choice_generation++;
    puts("COMPANY_PRIVATE_STOCK_SCENE_EXACT_CROP_NO_INPUT_REVOKE_PASS");
}
