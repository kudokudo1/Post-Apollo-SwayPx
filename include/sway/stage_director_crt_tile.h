#ifndef SWAY_STAGE_DIRECTOR_CRT_TILE_H
#define SWAY_STAGE_DIRECTOR_CRT_TILE_H
#include <stdbool.h>
#include <wlr/util/box.h>
struct sway_container;
struct sway_view;
/* Exact CRT-owned native group, never adopted by title alone. */
struct sway_container *stage_director_crt_unit(struct sway_container *con);
bool stage_director_crt_is_unit(struct sway_container *con);
void stage_director_crt_container_lost(struct sway_container *con);
bool stage_director_crt_pending(struct sway_container *group);
bool stage_director_crt_scene(struct sway_container *group,
    struct sway_container **host, struct sway_container **guest);
void stage_director_crt_aperture(int w,int h,struct wlr_box *box);
void stage_director_crt_view_lost(struct sway_view *view);
#endif
