# G4E6 // Unified seat-owned native runtime

PATIENT // Post-Apollo-SwayPx
ROOM // Universal Autoscroll
ROLE // successor implementation DOC; live registration unverified
BASE // G4E5 #219 f15655a3dcd052a8ceaf01acfacca0a49add3f70; 3/3 exact-head CI PASS
PRODUCTION // HARD OFF

## IMPLEMENTATION

Add an unlinked compositor-private seat runtime joining real native button/keyboard observation, ingress, controls, source re-probe, one shared pointer event/read sequence, motion, timer and synchronous axis/frame delivery. Default OFF, lazy timer only for active session, remove timer on cancel/disable/retirement. Resolve actual seat/device/target/output/focus and direct XDG hit, refuse session lock, pointer grab and multiple buttons, require live root layout and reviewed synchronous owner clearance on each read. No raw input object retained across callbacks. No production source override, configuration or IPC. Missing clearance provider denies selection/admission. Matching release debt survives cancel, even exhausted reader if original attached device resolves. Seat finish and device/key retirement APIs provided.

## VERIFY

Disposable overlay binds actual runtime per seat and key and existing input callbacks; tests compile and run combined native flow only in copy. Explicit copy-only source substitutions after observing native synthetic denial (and separate CI-only scene clearance) are NOT a production source grant. Exercise default normal middle pair, native Scroll Lock fixture arm, held native middle press, real movement, stationary timer frames with client receipts, real Escape preserves arm and removes timer with press held, matching release, restart, Scroll Lock disables while held and removes timer, matching release, ordinary pair again. Check shared sequences, exactly four ordinary client buttons and no extra axes. CI pending. Exact original runtime is not itself exercised positively without test substitutions; prior #219 and #218 unchanged.

## WATCH OUT FOR

Actual production owner clearance, full scene ABA, shared Company/Weather first refusal and pending-release arbitration, all seat/device lifetime hooks (including retirement before epoch revocation and detach/reattach), shortcut ownership, non-middle/absolute/foreign input cancellation, Settings and indicator remain unfinished. API is intentionally unlinked. Callback lifetime/authority must be owned by compositor; no approved provider exists. Copy-only test cannot establish native positive hardware acceptance. No merges, workstation changes or activation.

## NEXT

Verify native runtime, reconcile shared owners and add complete scene invalidation and production default-off config/indicator, then approved installed desktop acceptance. 

### Optional lifecycle: synchronous scene veto

In the optional lifecycle build a scene read is now vetoed unless the actual
seat operation is Sway's default (not merely "no Wayland grab"), both compositor
transaction queues are clear, and neither keyboard nor pointer has an active
grab. The actual owner epochs must still identify the same seat, attached
device, target and output. The hit must be the mapped XDG view's own root
surface, both input foci must equal that surface, and the leaf's committed
workspace must be the active committed workspace of the same output.

Pointer and keyboard focus-change signals and both grab-begin signals cancel
the engine synchronously, including a leave-and-return between timer reads.
They do not destroy an outstanding release debt. The native workspace owner
and every Sway seatop replacement also disarm and advance the affected seat's
existing policy generation. Dirty transaction enqueue, promotion and apply
advance all participating seat generations conservatively; no transition
creates a new source or authorizer. This holds even if the original workspace
or seatop returns before the next read.
Positive physical source evidence, user control and actual client delivery
also remain unqualified. The cursor-owned lifecycle still installs a null
authorizer, does not select managed mode or consume or emit input, and does
not compile into ordinary builds.

### Separately gated physical test candidate

A normal build still excludes the native test route. A dedicated candidate
requires `sd-autoscroll-pairing-read=true`,
`sd-autoscroll-os-lifecycle=true`, and `sd-autoscroll-test-session=true`.
Even that binary does not select managed mode unless its own startup
environment explicitly contains `POST_APOLLO_AUTOSCROLL_TEST_SESSION=1`.
The user then must arm the disarmed seat using a fresh device-owned Scroll
Lock press. Escape, focus/scene changes, competing owners and physical traffic
outside the claimed gesture cancel. The ordinary standalone middle-click
path stays untouched unless all native gates admit that exact gesture.
When the native timer cannot be installed, the original press passes
through and does not create new release debt.

Only direct focused native XDG content is eligible, not layer-shell,
XWayland, popups/subsurfaces or pointer/keyboard grabs. Motion and delayed
axes revalidate the original libinput pointer and its kernel ancestry, not
a device name or an application declaration. Kernel ancestry supports
eligibility; it is not a cryptographic claim about hardware. No virtual
or source-free positive was substituted for an operator's physical test.

After a separately approved launch, use a focused native Wayland terminal
with scrollback: confirm middle click works before arming, enable from a
fresh hardware Scroll Lock, middle click over content and move the mouse.
Escape or a second middle click should stop; focus loss should never send
axes to another client. Check Escape with the starting middle still held,
then release and confirm subsequent ordinary clicks pair normally. Test
native touchpad/unsupported source only as negatives, without changing
its settings. Exiting the isolated test session drops the runtime opt-in.
Do not add the env flag to an existing regular session or startup before
an operator-approved bundled candidate is ready.
