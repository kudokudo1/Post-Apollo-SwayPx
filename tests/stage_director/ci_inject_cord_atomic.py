"""Ephemeral GitHub runner compile instrumentation; never a live config."""
from pathlib import Path
import os
assert os.environ.get("GITHUB_ACTIONS") == "true", "CI-only source overlay"
path = Path("sway/desktop/output.c")
s = path.read_text()
marker = "static int output_repaint_timer_handler(void *data) {"
hook = "\tstruct wlr_scene_output_state_options opts = {"
assert s.count(marker) == 1 and s.count(hook) == 1
assert "cord_ci_before_build" not in s
fixture = Path("tests/stage_director/ci_cord_atomic_fixture.inc").read_text()
fixture += "\n" + Path("tests/stage_director/ci_cord_atomic_real.inc").read_text()
s = s.replace(marker, fixture + "\n" + marker)
configure = "\toutput_configure_scene(output, &root->root_scene->tree.node, false, NULL);"
assert s.count(configure) == 1
s = s.replace(configure, """	const char *native_peers = getenv("POST_APOLLO_CI_CORD_PEERS");
	if (native_peers) native_cord_before_scene(output, native_peers);
""" + configure)
s = s.replace(hook, "\tif (!native_peers) cord_ci_before_build(output);\n\n" + hook)
path.write_text(s)


# Reuse the previously qualified Social CI cursor driver without publishing
# another IPC interface. This alters only the disposable compiled runner.
from ci_social_production_cursor_overlay import CURSOR, patch_cursor
cursor = Path(CURSOR)
cursor.write_text(patch_cursor(cursor.read_text()))
seat = Path("sway/input/seatop_move_floating.c")
s = seat.read_text()
hook = '#include "sway/stage_director_social_native.h"'
assert s.count(hook) == 1
s = s.replace(hook, hook + "\nbool sd_ci_native_cord_motion(struct sway_container *actor, double x, double y);")
moving = "\tcontainer_floating_move_to(e->con, cursor->x - e->dx, cursor->y - e->dy);"
assert s.count(moving) == 1
s = s.replace(moving, """	if (sd_ci_native_cord_motion(e->con, cursor->x - e->dx, cursor->y - e->dy)) return;
""" + moving)
seat.write_text(s)
