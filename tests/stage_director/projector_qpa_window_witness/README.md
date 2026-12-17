# Private Qt window identity witness

A test-only QML extension, not an installed Quickshell bridge or launch/config
change. The target is not built by default and is not linked to normal SwayPX.
The local run used an isolated compositor and an explicitly prequalified
inherited socketpair actor with two actual Quickshell overlay PanelWindows.
Their Qt QPA resources matched real Wayland layer-shell requests. The scoped
endpoint refused the sibling, and compositor-side custody rejected ordinary
connections and a stale registration after a true Qt remap.

Build only in a disposable workspace with **matching** Qt 6.11.2 Gui, Qml,
Quick and QPA development headers, Wayland development headers, CMake and moc.
Use the appropriate Qt package's private include directory ending in
`6.11.2/QtGui`, and do not mix private headers from another Qt build.

```sh
cmake -S . -B build \
  -DPA_BUILD_PROJECTOR_QPA_WITNESS=ON \
  -DPA_QT_GUI_PRIVATE_INCLUDE=/path/to/QtGui/6.11.2/QtGui
cmake --build build
```

The compiled native call replaces runtime name/symbol lookup: the witness
gets a window surface through Qt's QPA virtual interface and compares its
display with Qt's existing public Wayland display. The handle is borrowed
and never retained. The sibling is observed separately only so a private
harness can compare both compositor resource IDs; the scoped endpoint itself
rejects it.

The witness uses a scratch-only peer check for its disposable launcher, not a
production authorization rule. It has no registration transport, window
metadata picker, geometry/focus API, inherited-fd transfer or startup hook.
No normal `ProjectorW` integration or runtime Super gesture exists. The product
still needs a reviewed one-purpose launch/registration contract (including
the exact role/map generation), and the same actor must own the reviewed Qt
bridge through its native layer window. The separate compositor admission
must verify that role independently; Qt identity alone is not permission.
