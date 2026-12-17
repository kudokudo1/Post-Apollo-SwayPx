#!/usr/bin/env python3
"""Source boundary test. Native private headless evidence is separate."""
from pathlib import Path

root = Path(__file__).resolve().parents[2]
seat = (root / "sway/input/seatop_default.c").read_text()
layer = (root / "sway/desktop/layer_shell.c").read_text()
meson = (root / "meson.build").read_text()
opts = (root / "meson_options.txt").read_text()
gate = "#ifdef SD_CI_PROJECTOR_GROUPED_ARRANGE"
before, private = seat.split(gate, 1)
assert private.endswith("#endif\n")
assert "sway_ci_projector_seat_" not in before
assert "trigger_pointer_button_binding" in before
assert "seatop_begin_down_on_surface" in before
assert "seatop_impl = {0}" in private  # No hardware callback registration.
assert "seat->seatop_impl != &seatop_impl" in private
assert "grab <= ci_projector_last_grab" in private
assert "node_at_coords(seat, x, y, &hit" in private
assert "hit->resource != surface" in private
assert "seat_is_input_allowed(seat, hit)" in private
assert "output != g->output" in private
assert "!wlr_box_equal(&output->usable_area, &g->bounds)" in private
assert "!= g->seat_epoch" in private and "!= g->output_epoch" in private
assert "grab != g->grab" in private
assert private.count("seatop_begin_default(seat);") == 2
end = private.split("if (end) {", 1)[1].split("int64_t nx", 1)[0]
assert "*ack_x = ox;" in end and "*ack_y = oy;" in end
assert "sway_ci_projector_move" not in end
assert "ci_projector_forget(surface)" in layer
assert "ci_projector_forget(layer)" in layer
assert "sway_ci_projector_snapshot" in layer.split(gate, 1)[1].split("#endif", 1)[0]
assert "option('sd-ci-projector-grouped-arrange', type: 'boolean', value: false," in opts
for symbol in ("sway_ci_projector_seat_begin", "sway_ci_projector_seat_step"):
    assert symbol in meson.split("if get_option('sd-ci-projector-grouped-arrange')", 1)[1].split("endif", 1)[0]
print("Projector seat-operation source boundary PASS (default off; no pointer callbacks)")
