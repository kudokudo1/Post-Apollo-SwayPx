/* Test-only typed custody witness. No libinput, Wayland or movement calls.
 * Identity fields are opaque generations issued by trusted owners, never IPC.
 */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

struct scope {
    uint64_t seat, device, panel, mapping, open_epoch;
    unsigned button;
};
struct lease {
    struct scope scope;
    bool current;
};
struct grab {
    struct scope owner;
    bool held, cancelled;
};

static bool same_scope(struct scope a, struct scope b) {
    return a.seat == b.seat && a.device == b.device && a.panel == b.panel &&
           a.mapping == b.mapping && a.open_epoch == b.open_epoch && a.button == b.button;
}

static bool hold(struct grab *g, bool armed, bool configured_mod_move,
                 struct scope event, struct lease lease) {
    if (!armed || !configured_mod_move || g->held ||
        !lease.current || !event.seat || !event.device || !event.panel ||
        !event.mapping || !event.open_epoch || !event.button ||
        !same_scope(event, lease.scope)) {
        return false;
    }
    *g = (struct grab){.owner = event, .held = true};
    return true;
}

/* Owner events revoke motion immediately; only matched release drains input. */
static void observe(struct grab *g, struct lease lease) {
    if (g->held && (!lease.current || !same_scope(g->owner, lease.scope))) {
        g->cancelled = true;
    }
}
static bool motion(struct grab *g, uint64_t seat, uint64_t device, struct lease lease) {
    observe(g, lease);
    return g->held && !g->cancelled && g->owner.seat == seat &&
           g->owner.device == device;
}
static bool release(struct grab *g, uint64_t seat, uint64_t device, unsigned button) {
    if (!g->held || g->owner.seat != seat || g->owner.device != device ||
        g->owner.button != button) {
        return false;
    }
    *g = (struct grab){0};
    return true;
}

int main(void) {
    const struct scope s = {1, 2, 3, 4, 5, 272};
    struct lease lease = {s, true};
    struct grab g = {0};
    struct scope wrong = s;
    assert(!hold(&g, false, true, s, lease));
    assert(!hold(&g, true, false, s, lease));
    wrong.seat++;
    assert(!hold(&g, true, true, wrong, lease));
    wrong = s;
    wrong.panel++;
    assert(!hold(&g, true, true, wrong, lease));
    wrong = s;
    wrong.open_epoch--;
    assert(!hold(&g, true, true, wrong, lease));
    assert(hold(&g, true, true, s, lease));
    assert(!hold(&g, true, true, s, lease));
    assert(!motion(&g, 1, 7, lease));
    assert(motion(&g, 1, 2, lease));

    lease.current = false; /* same mapped panel, actual close event */
    observe(&g, lease);
    assert(!motion(&g, 1, 2, lease));
    lease.current = true;
    lease.scope.open_epoch++; /* reopen cannot resume held press */
    assert(!motion(&g, 1, 2, lease));
    assert(!hold(&g, true, true, lease.scope, lease));
    assert(!release(&g, 9, 2, 272));
    assert(!release(&g, 1, 9, 272));
    assert(!release(&g, 1, 2, 273));
    assert(release(&g, 1, 2, 272));
    assert(!release(&g, 1, 2, 272));
    assert(!hold(&g, true, true, s, lease));
    assert(hold(&g, true, true, lease.scope, lease));
    assert(motion(&g, 1, 2, lease));

    lease.scope.mapping++; /* same Projector role, different mapped surface */
    assert(!motion(&g, 1, 2, lease));
    lease.scope.mapping--; /* even apparent restoration cannot revive it */
    assert(!motion(&g, 1, 2, lease));
    assert(release(&g, 1, 2, 272));
    puts("PROJECTOR_SEAT_EPOCH_HANDOFF_PASS");
}
