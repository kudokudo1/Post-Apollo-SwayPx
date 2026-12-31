# Tablet pad native fixture
Build the normal source first. For a positive native event witness, copy this
checkout into a disposable `/tmp/pa-pad-source.*` source tree, run
`python3 tests/tablet/inject_private_pad_fixture.py /tmp/pa-pad-source....`,
and build that scratch-only source. The test injection creates a wlroots pad
with a two-mode group, two buttons, a ring and strip. It emits deterministic
native events only once an explicit owner profile is armed. It is never
compiled into the normal compositor.

Start the scratch binary with WLR_BACKENDS=headless, WLR_HEADLESS_OUTPUTS=1,
WLR_RENDERER=pixman, a private HOME and XDG_RUNTIME_DIR under
`/tmp/pa-pad-synthetic.*`, and a minimal headless config. Pass only that
private socket to `test_private_pad_ipc.py`. Use a fresh process for
`--disarm` to verify generation changes and no replay. No /dev/input device,
keyboard capture, host configuration, or live compositor is used.

The actual pad metadata and semantic routing are native; the fixture does
not qualify real hardware-specific physical labels or focused-client
forwarding pixels. Normal unmapped Wayland forwarding remains the existing
code path.
