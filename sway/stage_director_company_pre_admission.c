#define _GNU_SOURCE
#include <limits.h>
#include <string.h>
#include <time.h>
#include <sys/types.h>
#include "sway/stage_director_company_pre_admission.h"

static uint64_t boot_ms(void) {
    struct timespec value = {0};
    if (clock_gettime(CLOCK_BOOTTIME, &value) || value.tv_sec < 0 ||
            (uint64_t)value.tv_sec >= UINT64_MAX / 1000u) return 0;
    return (uint64_t)value.tv_sec * 1000u + (uint64_t)value.tv_nsec / 1000000u;
}

static bool same_rect(struct stage_director_rect a, struct stage_director_rect b) {
    return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}

static bool same_actor_scope(const struct stage_director_company_actor_pair_evidence *a,
        const struct stage_director_company_actor_pair_evidence *b) {
    return a->intent.selection_epoch == b->intent.selection_epoch &&
        a->intent.sequence == b->intent.sequence &&
        a->intent.host_revision == b->intent.host_revision &&
        a->intent.observed_boot_ticks == b->intent.observed_boot_ticks &&
        a->intent.mode == b->intent.mode &&
        a->host.native_layer_ref == b->host.native_layer_ref &&
        a->host.native_layer_role_ref == b->host.native_layer_role_ref &&
        a->host.native_surface_ref == b->host.native_surface_ref &&
        a->host.native_client_ref == b->host.native_client_ref &&
        a->host.native_output_ref == b->host.native_output_ref &&
        a->host.pid == b->host.pid && a->host.uid == b->host.uid &&
        a->host.start_ticks == b->host.start_ticks &&
        a->actor.native_view_ref == b->actor.native_view_ref &&
        a->actor.native_root_surface_ref == b->actor.native_root_surface_ref &&
        a->actor.native_client_ref == b->actor.native_client_ref &&
        a->actor.pid == b->actor.pid && a->actor.uid == b->actor.uid &&
        a->actor.start_ticks == b->actor.start_ticks &&
        same_rect(a->host.host_global, b->host.host_global) &&
        same_rect(a->host.output_global, b->host.output_global) &&
        same_rect(a->viewport.frame_in_host, b->viewport.frame_in_host) &&
        same_rect(a->viewport.map_in_frame, b->viewport.map_in_frame) &&
        same_rect(a->viewport.map_in_host, b->viewport.map_in_host) &&
        same_rect(a->actor.root_global, b->actor.root_global);
}

bool stage_director_company_pre_admission_watch_private_scene(
        struct stage_director_company_pre_admission *s,
        void (*retire)(void *context), void *context) {
    if (!s || !s->active || s->mode != SD_COMPANY_PRE_ADMISSION_PRIVATE_REHEARSAL ||
            !retire || !context || s->retire_private_scene) return false;
    s->retire_private_scene = retire;
    s->retire_context = context;
    return true;
}

void stage_director_company_pre_admission_close(
        struct stage_director_company_pre_admission *s) {
    if (!s) return;
    s->active = false;
    void (*retire)(void *) = s->retire_private_scene;
    void *context = s->retire_context;
    s->retire_private_scene = NULL;
    s->retire_context = NULL;
    if (retire) retire(context);
    if (s->timeout) wl_event_source_remove(s->timeout);
    if (s->pid_exit) wl_event_source_remove(s->pid_exit);
    s->timeout = s->pid_exit = NULL;
    if (s->listeners) {
        wl_list_remove(&s->role_destroy.link);
        wl_list_remove(&s->host_destroy.link);
        wl_list_remove(&s->actor_destroy.link);
        s->listeners = false;
    }
    stage_director_company_birth_pidfd_revoke(&s->birth);
    s->role = s->host = s->actor = NULL;
    memset(&s->recorded, 0, sizeof(s->recorded));
    memset(&s->seat, 0, sizeof(s->seat));
    s->expires_ms = 0;
    /* Keep latest_choice: a dismissed/expired choice cannot be replayed. */
}

static int expire(void *data) {
    stage_director_company_pre_admission_close(data);
    return 0;
}

static int child_exit(int fd, uint32_t mask, void *data) {
    (void)fd;
    (void)mask;
    return expire(data);
}

static void role_lost(struct wl_listener *listener, void *resource) {
    (void)resource;
    struct stage_director_company_pre_admission *s = wl_container_of(listener, s, role_destroy);
    stage_director_company_pre_admission_close(s);
}

static void host_lost(struct wl_listener *listener, void *resource) {
    (void)resource;
    struct stage_director_company_pre_admission *s = wl_container_of(listener, s, host_destroy);
    stage_director_company_pre_admission_close(s);
}

static void actor_lost(struct wl_listener *listener, void *resource) {
    (void)resource;
    struct stage_director_company_pre_admission *s = wl_container_of(listener, s, actor_destroy);
    stage_director_company_pre_admission_close(s);
}

static bool native_resources(struct wl_resource *role, struct wl_resource *host,
        struct wl_resource *actor, const struct stage_director_company_actor_pair_evidence *e) {
    if (!e || !role || !host || !actor || role == host || host == actor || role == actor ||
            (uintptr_t)role != e->host.native_layer_role_ref ||
            (uintptr_t)host != e->host.native_surface_ref ||
            (uintptr_t)actor != e->actor.native_root_surface_ref) return false;
    struct wl_client *host_client = wl_resource_get_client(host);
    struct wl_client *actor_client = wl_resource_get_client(actor);
    if (!host_client || !actor_client || host_client == actor_client ||
            host_client != wl_resource_get_client(role) ||
            (uintptr_t)host_client != e->host.native_client_ref ||
            (uintptr_t)actor_client != e->actor.native_client_ref) return false;
    pid_t hp = -1, ap = -1;
    uid_t hu = 0, au = 0;
    wl_client_get_credentials(host_client, &hp, &hu, NULL);
    wl_client_get_credentials(actor_client, &ap, &au, NULL);
    return hp == e->host.pid && ap == e->actor.pid && hu != 0 &&
        hu == au && hu == e->host.uid && au == e->actor.uid;
}

static bool exact_pair(const struct stage_director_company_actor_pair_evidence *e,
        struct stage_director_company_birth_pidfd *birth) {
    if (!e || !birth || !birth->held || birth->selection_epoch != e->intent.selection_epoch ||
            birth->intent_sequence != e->intent.sequence ||
            birth->host_revision != e->intent.host_revision || birth->mode != e->intent.mode)
        return false;
    if (stage_director_company_actor_pair_probe(e).status != SD_COMPANY_PAIR_EXACT_ELF_CANDIDATE_ONLY)
        return false;
    return stage_director_company_birth_pidfd_match_actor(birth, &e->host, &e->actor,
        &e->lineage, stage_director_read_linux_process, NULL).status ==
            SD_COMPANY_BIRTH_ACTOR_CANDIDATE_ONLY;
}

bool stage_director_company_pre_admission_begin(
        struct stage_director_company_pre_admission *s,
        struct wl_event_loop *loop, struct wl_resource *role, struct wl_resource *host,
        struct wl_resource *actor, const struct stage_director_company_pre_admission_seat *seat,
        const struct stage_director_company_actor_pair_evidence *fresh,
        struct stage_director_company_birth_pidfd *source_birth, uint32_t timeout_ms) {
    if (!s || s->mode != SD_COMPANY_PRE_ADMISSION_PRIVATE_REHEARSAL ||
            s->active || !loop || !seat || !seat->native_seat_ref ||
            !seat->seat_generation || seat->operator_choice_generation <= s->latest_choice ||
            timeout_ms == 0 || timeout_ms > SD_COMPANY_PRE_ADMISSION_MAX_MS ||
            !native_resources(role, host, actor, fresh) ||
            !exact_pair(fresh, source_birth)) return false;
    const uint64_t now = boot_ms();
    if (!now || UINT64_MAX - now < timeout_ms) return false;
    stage_director_company_birth_pidfd_init(&s->birth);
    if (stage_director_company_birth_pidfd_record(&s->birth, source_birth->fd,
            fresh->actor.pid, &fresh->intent, &fresh->host,
            stage_director_read_linux_process, NULL).status !=
            SD_COMPANY_BIRTH_HELD_CANDIDATE_ONLY || !exact_pair(fresh, &s->birth)) {
        stage_director_company_pre_admission_close(s);
        return false;
    }
    s->timeout = wl_event_loop_add_timer(loop, expire, s);
    s->pid_exit = wl_event_loop_add_fd(loop, s->birth.fd,
        WL_EVENT_READABLE | WL_EVENT_HANGUP | WL_EVENT_ERROR, child_exit, s);
    if (!s->timeout || !s->pid_exit || wl_event_source_timer_update(s->timeout, (int)timeout_ms)) {
        stage_director_company_pre_admission_close(s);
        return false;
    }
    s->role = role;
    s->host = host;
    s->actor = actor;
    s->role_destroy.notify = role_lost;
    s->host_destroy.notify = host_lost;
    s->actor_destroy.notify = actor_lost;
    wl_resource_add_destroy_listener(role, &s->role_destroy);
    wl_resource_add_destroy_listener(host, &s->host_destroy);
    wl_resource_add_destroy_listener(actor, &s->actor_destroy);
    s->listeners = true;
    s->recorded = *fresh;
    s->seat = *seat;
    s->latest_choice = seat->operator_choice_generation;
    s->expires_ms = now + timeout_ms;
    s->active = true;
    return true;
}

bool stage_director_company_pre_admission_current(
        struct stage_director_company_pre_admission *s,
        const struct stage_director_company_pre_admission_seat *seat,
        const struct stage_director_company_actor_pair_evidence *fresh,
        struct stage_director_company_birth_pidfd *source_birth) {
    if (!s || !s->active) return false;
    const uint64_t now = boot_ms();
    if (s->mode != SD_COMPANY_PRE_ADMISSION_PRIVATE_REHEARSAL ||
            !now || now >= s->expires_ms || !seat ||
            seat->native_seat_ref != s->seat.native_seat_ref ||
            seat->seat_generation != s->seat.seat_generation ||
            seat->operator_choice_generation != s->seat.operator_choice_generation ||
            !native_resources(s->role, s->host, s->actor, fresh) ||
            !exact_pair(fresh, source_birth) || !exact_pair(fresh, &s->birth) || !same_actor_scope(&s->recorded, fresh)) {
        stage_director_company_pre_admission_close(s);
        return false;
    }
    return true;
}
