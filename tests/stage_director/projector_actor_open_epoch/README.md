# Exact Projector actor open-epoch witness (not installed)

This standalone test launches the **existing Post Apollo ProjectorW.qml** in a
private fixture-only SwayPX/Quickshell actor. The starting gate is off. The
compositor, not the test parent, spawns the pinned Quickshell executable with
only the inherited QPA connection and one anonymous registration connection.
The fixture accepts one mapped, zero-exclusive Projector Overlay role. Its
Qt component is compiled with matching QPA headers. There is no public Wayland
global, input, movement, broad identity grant or normal launcher change.

Build prerequisites: Linux, C/C++ compiler, pkg-config, exact Wayland and
wlroots development headers, matching generated layer-shell protocol header,
Qt 6.11.2 Gui/Quick/QML/QPA private headers, moc, matching SwayPX/SceneFX and
headless software rendering. Use a disposable build workspace with the
matched Quickshell executable at the fixed package path. No host packages are
installed by the runner.

```sh
ulimit -c 0
python3 run.py --sway "$SWAY" --scenefx "$SCENEFX" --wlroots "$WLROOTS" \
  --wlr-headers "$WLR_HEADERS" --protocol-headers "$GENERATED_HEADERS" \
  --qt-headers "$QT_GUI_6112_PRIVATE_INCLUDE" --post-apollo "$POST_APOLLO_SOURCE" \
  --custody-source "$PROJECTOR_CUSTODY_SOURCE" --pins "$PIN_MANIFEST"
# Repeat under the same isolated environment with --arm to run the positive flow.
```

The custody source is the exact reviewed #237 build. Supply the independently
verified SHA-256 digests in the manifest for keys `sway`, `scenefx`, `wlroots`,
`quickshell`, `fixture` (Shell.qml), `projector` (widgets/ProjectorW.qml),
`custody_c`, and `custody_h`. A missing or changed digest refuses startup.
The runner uses isolated XDG paths and a known scratch socket, not your
Wayland/Sway socket or desktop.

Expected armed flow: reject writable config and duplicate launch, accept
the real actor and its exact Qt-owned OnDemand Projector root, reject the
sibling and another client, revoke epoch 1 when the real menu closes **without
unmapping**, reject replay, reopen the same root only as epoch 2, refuse epoch
1 again, and revoke epoch 2 after hard Qt remap.

No shipping integration follows automatically. A typed main-shell façade
for dock/status/knowledge references, one geometry store and router owner,
production actor packaging, and the real modifier path are still needed.
