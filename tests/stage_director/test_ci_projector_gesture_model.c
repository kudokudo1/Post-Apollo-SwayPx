#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include "ci_projector_gesture_model.h"

int main(void) {
	int client, root, role, seat, output, other_client, other_root, other_role, other_seat, other_output;
	struct ci_pg_owner owner = {
		&client, &root, &role, &seat, &output, 1, 2, 3, 4
	};
	struct ci_pg_owner sibling = owner, outsider = owner, wrong_seat = owner, wrong_output = owner;
	sibling.root = &other_root;
	sibling.role = &other_role;
	outsider.client = &other_client;
	wrong_seat.seat = &other_seat;
	wrong_output.output = &other_output;
	struct ci_pg_gesture g = {0};
	int x = 0, y = 0;
	assert(ci_pg_delta(&g, owner, owner, 0, 0, &x, &y) == CI_PG_IDLE);
	assert(ci_pg_begin(&g, owner, sibling, 12, 42, 0, 36) == CI_PG_OTHER);
	assert(ci_pg_begin(&g, owner, outsider, 12, 42, 0, 36) == CI_PG_OTHER);
	assert(ci_pg_begin(&g, owner, wrong_output, 12, 42, 0, 36) == CI_PG_OTHER);
	assert(ci_pg_begin(&g, owner, owner, 12, 42, 0, 36) == CI_PG_OK);
	assert(ci_pg_begin(&g, owner, owner, 12, 42, 0, 36) == CI_PG_BUSY);
	assert(ci_pg_delta(&g, owner, wrong_seat, 612, -42, &x, &y) == CI_PG_OTHER && g.active);
	assert(ci_pg_delta(&g, owner, owner, INT_MAX, INT_MIN, &x, &y) == CI_PG_RANGE);
	assert(ci_pg_delta(&g, owner, owner, 612, -42, &x, &y) == CI_PG_OK && x == 600 && y == -48);
	assert(ci_pg_delta(&g, owner, owner, 1012, -42, &x, &y) == CI_PG_OK && x == 1000 && y == -48);
	assert(ci_pg_end(&g, owner, wrong_seat, 1060, 36, &x, &y) == CI_PG_OTHER && g.active);
	assert(ci_pg_end(&g, owner, owner, 1060, 36, &x, &y) == CI_PG_OK && x == 1060 && y == 36);
	assert(ci_pg_end(&g, owner, owner, 1060, 36, &x, &y) == CI_PG_IDLE);

	for (int i = 0; i < 4; i++) {
		struct ci_pg_owner replaced = owner;
		switch (i) {
		case 0: replaced.map_generation++; break;
		case 1: replaced.connection_epoch++; break;
		case 2: replaced.seat_generation++; break;
		case 3: replaced.output_generation++; break;
		}
		assert(ci_pg_begin(&g, owner, owner, 12, 42, 0, 36) == CI_PG_OK);
		assert(ci_pg_delta(&g, replaced, owner, 612, -42, &x, &y) == CI_PG_STALE && !g.active);
		assert(ci_pg_end(&g, replaced, owner, 1060, 36, &x, &y) == CI_PG_IDLE);
	}
	puts("Projector typed gesture model PASS (synthetic; no seat/input)");
}
