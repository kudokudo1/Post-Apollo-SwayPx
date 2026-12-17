# Projector grouped arrangement witness

This draft adds a **default-off private build test seam**, not native drag. Build
with Meson option `-Dsd-ci-projector-grouped-arrange=true` only to qualify the
existing layer and popup arrange path. Default builds do not compile or export
the test functions. There is no Wayland global, IPC command, binding, startup
change or production requester. The test seam accepts a prequalified fixture
root/role/client only, and compares exact pointers and epoch on movement. The
test-only caller is responsible for supplying actual trusted transport; this
draft does not provide a product admission mechanism.

The offset is applied at normal layer arrange, after layer-shell configure,
before Sway's existing popup arrangement. The real usable area clamps the
panel. Independent popup movement is not supported. Unmap or role destruction
retires the test registration. A direct root node write alone is not sufficient:
the detached xdg-popup scene plane would keep rendering and hit-testing at its
old location until a normal arrange.

## Portable model

```sh
cc -std=c11 -Wall -Wextra -Werror -pedantic \
  tests/stage_director/test_ci_projector_gesture_model.c -o /tmp/projector-gesture-model
/tmp/projector-gesture-model
```

This has no wlroots/Qt or display dependency. It verifies a synthetic typed
begin/delta/end policy for exact role, client, root, seat and output, rejecting
wrong or retired generations. It does not install input or seat handlers, and
a policy pass is not a physical pointer test.

## Native qualification boundary

An isolated local headless SwayPX/SceneFX + Mesa llvmpipe fixture used the
compositor's existing socketpair to launch two real Quickshell layer-shell
windows and native child xdg popups. After the test-only move, capture and
root-scene hit testing agreed immediately; the owner popup moved with its root,
the sibling stayed unchanged, and closing the owner popup retired only its
own pixels and hits. A real reserved-area change re-clamped both planes.
No human, virtual or compositor input device was used. That native fixture
is not a hosted CI run for this draft.

Physical AMD scanout, output hotplug, login turnover, and the real Sway seat
gesture still need separate qualification. Stock Projector behavior remains
release-only.
