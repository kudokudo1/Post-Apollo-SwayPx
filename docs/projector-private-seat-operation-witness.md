# Private Projector seat operation witness

Stacked on the default-off grouped arrangement witness. This adds two build-gated
fixture entry points to exercise a real `sway_seat` and temporary seat operation
without wiring any default pointer, button, or keyboard path. They do not open
a Wayland/IPC protocol, give a normal app registration authority, or add a
binding. The fixture caller must already provide the exact registered owner.

Begin requires the default seat operation, strictly increasing grab epoch, a
live exact owner and the exact mapped root in the compositor's real scene hit.
The fixture records the existing seat/output lifetime tokens, scene origin and
output usable area. Delta uses the original press/layout anchor and the normal
grouped layer-and-popup arranger. End reads the actual committed position,
ignores release coordinates, and returns to the default seat operation. A live
layout/lifetime mismatch aborts the next event and restores default handling;
it does not roll back unrelated compositor changes.

The isolated executable built on the same grouped arrangement source used
synthetic typed fixture events, not mouse or keyboard calls. It crossed two
different positions and matched rendered popup pixels and scene hit locations.
It refused wrong hits, owners, and grab epochs; a second active grab went stale
after a real work-area change. Same-client sibling, different-client, popup
close and true Qt remap negatives remained correct. The portable source check
only checks the opt-in/no-physical-hook contract; it does not rerun that Qt test.

Normal Quickshell admission, header affordance, actual compositor Super gesture
receipt, real output hotplug/session turnover and AMD scanout remain separate.
There is no usable native Projector drag route in this draft.
