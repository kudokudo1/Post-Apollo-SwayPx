#ifndef SWAY_STAGE_DIRECTOR_PAIRING_SNAPSHOT_H
#define SWAY_STAGE_DIRECTOR_PAIRING_SNAPSHOT_H
#include <stdbool.h>
#include <stdint.h>
/* Internal read-only snapshots. A zero/invalid source never grants clearance. */
struct sd_pairing_snapshot {
    uint64_t revision;
    bool valid, armed, release_pending, exact_release;
};
#endif
