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
s = s.replace(marker, fixture + "\n" + marker)
s = s.replace(hook, "\tcord_ci_before_build(output);\n\n" + hook)
path.write_text(s)
