#!/usr/bin/env python3
"""Only read-only existing mapped-window metadata, not a new grant/command."""
from pathlib import Path
root=Path(__file__).resolve().parents[2]
ipc=(root/"sway/ipc-json.c").read_text()
assert ipc.count('"post_apollo_window_lifetime"')==1
start=ipc.index("static void ipc_json_describe_container")
end=ipc.index("struct focus_inactive_data",start)
body=ipc[start:end]
assert "if (c->view) {" in body
assert "container_autoscroll_target_lifetime_epoch(c)" in body
assert "lifetime != 0 && c->node.id > 0" in body
assert "c->node.id < (size_t)i3_scratch_id" in body
assert "json_object_new_uint64(lifetime)" in body
owner=(root/"sway/tree/container.c").read_text()
assert "con->node.destroying || con->view == NULL" in owner
assert "con->view->surface == NULL" in owner
assert "pa_autoscroll_lifetime_revoke(&con->autoscroll_target_lifetime)" in owner
assert '"post_apollo_window_lifetime"' not in (root/"sway/ipc-server.c").read_text()
print("TIMEW_SOURCE_LIFETIME_PASS read-only exact mapped epoch, no command/authority")
