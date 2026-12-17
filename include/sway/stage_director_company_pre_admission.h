#ifndef _SWAY_COMPANY_PRE_ADMISSION_H
#define _SWAY_COMPANY_PRE_ADMISSION_H

#include <wayland-server-core.h>
#include "sway/stage_director_company_actor_pair.h"
#include "sway/stage_director_company_birth_pidfd.h"

/* Disconnected Company-only custody before scene admission. No wire hooks,
 * no production caller, no policy issuer and no positioning/input API.
 * Call only from the compositor event loop; an active ledger owns listeners
 * and a pidfd and cannot be copied. Default construction is disabled. */
#define SD_COMPANY_PRE_ADMISSION_MAX_MS 5000u

enum stage_director_company_pre_admission_mode {
    SD_COMPANY_PRE_ADMISSION_OFF = 0,
    SD_COMPANY_PRE_ADMISSION_PRIVATE_REHEARSAL,
};

/* Internal compositor-only scope. Future producer must observe the active
 * seat and assigned selection, not read ids/booleans from the Company client.
 * References are ephemeral exact native objects, never published or used as
 * names. A seat generation change or resource destruction revokes. */
struct stage_director_company_pre_admission_seat {
    uintptr_t native_seat_ref;
    uint64_t seat_generation;
    uint64_t operator_choice_generation;
};

struct stage_director_company_pre_admission {
    enum stage_director_company_pre_admission_mode mode;
    bool active;
    bool listeners;
    uint64_t latest_choice;
    uint64_t expires_ms;
    struct stage_director_company_pre_admission_seat seat;
    struct stage_director_company_actor_pair_evidence recorded;
    struct stage_director_company_birth_pidfd birth;
    struct wl_resource *role, *host, *actor;
    struct wl_event_source *timeout, *pid_exit;
    struct wl_listener role_destroy, host_destroy, actor_destroy;
    void (*retire_private_scene)(void *context);
    void *retire_context;
};

bool stage_director_company_pre_admission_begin(
    struct stage_director_company_pre_admission *state,
    struct wl_event_loop *loop, struct wl_resource *role,
    struct wl_resource *host, struct wl_resource *actor,
    const struct stage_director_company_pre_admission_seat *seat,
    const struct stage_director_company_actor_pair_evidence *fresh,
    struct stage_director_company_birth_pidfd *source_birth,
    uint32_t timeout_ms);

/* This returns only present-tense candidate custody. False always closes
 * hold (including timeout, bad owner, replaced compositor objects). It
 * cannot issue a stage_director_company_scene_guard. */
bool stage_director_company_pre_admission_current(
    struct stage_director_company_pre_admission *state,
    const struct stage_director_company_pre_admission_seat *seat,
    const struct stage_director_company_actor_pair_evidence *fresh,
    struct stage_director_company_birth_pidfd *source_birth);
// A private fixture may register one once-only synchronous teardown. It
// must not re-enter the ledger and cannot receive privilege from this API.
bool stage_director_company_pre_admission_watch_private_scene(
    struct stage_director_company_pre_admission *state,
    void (*retire)(void *context), void *context);
void stage_director_company_pre_admission_close(
    struct stage_director_company_pre_admission *state);

#endif
