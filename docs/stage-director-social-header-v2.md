# DW7c.1 — Social native pair header v2

Pinned master 7fc593c0279833b817e5b120dd935ada87ae5103. Post Apollo geometry contract #3608 merged. Legacy stage_director_social pair HOST GUEST RAIL INSET retains symmetric geometry. New explicit stage_director_social pair_v2 HOST GUEST RAIL INSET 56; read-only supports header-v2 probe independent of pair. Old builds refuse probe. No automatic fallback to mismatched geometry.

Guest = (x+rail+inset, y+inset+56, w-rail-2*inset, h-2*inset-56). Inverse subtracts offsets and adds reserved extents. Existing exact native identity, workspace, generation, distinct client, mapped floating XDG, revocation, guest stacking and gesture/backstop owners unchanged. v2 requires 56, actual aligned boxes and both member resize minima. Failed admission leaves existing pair intact. Reserve participates in idempotence.

Actual compositor CI runs existing isolated actor journey twice, v1 and v2, including bidirectional move/resize, delayed guest, clear, replacement and unrelated actor. Additional probe, wrong-version and invalid-reserve refusal; v2 checks exposed header pixels at admission and during move/resize/stalled guest. No timeout change. Physical input, actual Messaging/Discord, multiple outputs and host input mask remain later gates.

Post Apollo still uses v1. No live compositor deployment or production header activation. Next: bridge capability negotiation and consistent forward/inverse transforms, then input mask and owner acceptance.

## C1 — explicit compositor startup readiness

Run 48932359262: production build passed; native headless job 150497472612 failed before first actor discovery, before any pair or capability command. The log shows sockets already bound while output/cursor initialization continued; the first get_tree failed to receive an IPC reply. Socket existence is insufficient evidence of readiness; underlying cause beyond that startup failure is not proven. Add a bounded read-only startup tree witness (root, actual 1920x1080 HEADLESS-1, workspace) before actors, retaining the existing 11.2s startup budget. No post-readiness command retries, no geometry/pixel assertion changes. Separate v1/v2 matrix jobs with fail-fast false so either result is observable independently. No production C changes. Both native results remain required; no bridge activation or deployment.

## C2 — same-frame header occupancy witness

C1 head f98804a3: production build and V1 full native journey passed. V2 startup, exact pair admission, invalid reserve and cross-version refusal passed; first header screenshot failed at (340,138), observed (48,24,132) versus configured host (48,20,102), delta 30 versus existing tolerance 25. This is host-like but not proof of exposed header; no root-cause claim about renderer color. Preserve all prior fixed-color samples and tolerance. For V2, additionally verify known host rail and guest interior via unchanged capture helper, then compare nine header pixels to the rail at matching y in that exact screenshot (max channel difference 8); reference must be distinctly host-like versus guest, unrelated and background by a 50-channel margin. Admission, in-flight host move/resize and slow guest all use this witness. No screenshot retries, no production code edits. Actual V2 native acceptance remains pending; V1 reruns unchanged.
