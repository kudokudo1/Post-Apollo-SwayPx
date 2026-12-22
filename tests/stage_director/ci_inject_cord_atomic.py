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
