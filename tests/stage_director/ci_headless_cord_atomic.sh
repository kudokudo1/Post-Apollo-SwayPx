#!/usr/bin/env bash
set -euo pipefail
[[ "${GITHUB_ACTIONS:-}" == true && -n "${RUNNER_TEMP:-}" ]]
sway="${1:?exact sway binary}"
grim="${STAGE_DIRECTOR_TEST_GRIM:?exact grim binary}"
mesa="${STAGE_DIRECTOR_MESA_DIR:?pinned Mesa}"
[[ -x "$sway" && -x "$grim" && "$mesa" == /nix/store/* ]]
runtime="$(mktemp -d "$RUNNER_TEMP/sd-cord-atomic.XXXXXXXX")"
export XDG_RUNTIME_DIR="$runtime" XDG_SESSION_TYPE=wayland WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=1
export WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER_FORCE_SOFTWARE=1 WLR_RENDERER_ALLOW_SOFTWARE=1 LIBGL_ALWAYS_SOFTWARE=1 EGL_PLATFORM=surfaceless
export __EGL_VENDOR_LIBRARY_FILENAMES="$mesa/share/glvnd/egl_vendor.d/50_mesa.json"
export LIBGL_DRIVERS_PATH="$mesa/lib/dri" LD_LIBRARY_PATH="$mesa/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export POST_APOLLO_CI_CORD_STEP="$runtime/step"
unset DISPLAY WAYLAND_DISPLAY WAYLAND_SOCKET SWAYSOCK WLR_RENDERER WLR_RENDER_DRM_DEVICE POST_APOLLO_CI_CORD_PEERS
actor_pid=; lead_pid=
stamp=SD_CORD_ATOMIC_CI
if [[ "${CORD_CI_REAL_NATIVE:-}" == 1 ]]; then
  export POST_APOLLO_CI_CORD_PEERS="$runtime/peers"
  stamp=SD_CORD_ATOMIC_NATIVE
fi
qt_probe=""
unset POST_APOLLO_CI_QT_CORD_PIXELS
if [[ -n "${CORD_CI_QT_FRAME_DIR:-}" ]]; then
  [[ "${CORD_CI_REAL_NATIVE:-}" == 1 ]]
  for file in cord-qt-0.argb cord-qt-1.argb cord-qt-2.argb; do
    [[ "$(wc -c < "$CORD_CI_QT_FRAME_DIR/$file")" == 119168 ]]
    cp -- "$CORD_CI_QT_FRAME_DIR/$file" "$runtime/$file"
  done
  qt_probe="$runtime/cord-qt-probes.json"
  cp -- "$CORD_CI_QT_FRAME_DIR/cord-qt-probes.json" "$qt_probe"
  export POST_APOLLO_CI_QT_CORD_PIXELS=1
fi
cat > "$runtime/config" <<'CONF'
output * resolution 1920x1080
default_border none
default_floating_border none
floating_minimum_size 1 x 1
for_window [app_id="^sd-ci-cord-actor$"] floating enable, border none
CONF
printf '0\n' > "$runtime/step"
"$sway" -d -c "$runtime/config" > "$runtime/sway.log" 2>&1 &
pid=$!
cleanup() {
  status=$?
  kill "$pid" 2>/dev/null || true
  wait "$pid" 2>/dev/null || true
  for client in "$actor_pid" "$lead_pid"; do
    if [[ -n "$client" ]]; then kill "$client" 2>/dev/null || true; wait "$client" 2>/dev/null || true; fi
  done
  if ((status)); then tail -n 150 "$runtime/sway.log"; cat "$runtime"/{xdg,lead}.log 2>/dev/null || true; fi
}
trap cleanup EXIT
for ((i=0;i<100;i++)); do
  for sock in "$runtime"/wayland-*; do
    [[ -S "$sock" ]] || continue
    export WAYLAND_DISPLAY="${sock##*/}"
    break
  done
  [[ -n "${WAYLAND_DISPLAY:-}" ]] && break
  kill -0 "$pid"; sleep .05
done
[[ -n "${WAYLAND_DISPLAY:-}" ]]
if [[ -n "${POST_APOLLO_CI_CORD_PEERS:-}" ]]; then
  # Both actors wait to connect until the compositor knows the two exact
  # runner pids. exec keeps those identities for the real Wayland peers.
  bash -c 'while [[ ! -f "$POST_APOLLO_CI_CORD_PEERS" ]]; do sleep .01; done; exec "$@"' _     "${CORD_CI_XDG_CLIENT:?}" cord > "$runtime/xdg.log" 2>&1 &
  actor_pid=$!
  bash -c 'while [[ ! -f "$POST_APOLLO_CI_CORD_PEERS" ]]; do sleep .01; done; exec "$@"' _     "${CORD_CI_LAYER_CLIENT:?}" cord > "$runtime/lead.log" 2>&1 &
  lead_pid=$!
  printf '%s %s\n' "$actor_pid" "$lead_pid" > "$runtime/peers.new"
  mv "$runtime/peers.new" "$runtime/peers"
  for ((i=0;i<100;i++)); do
    grep -q "$stamp step=0" "$runtime/sway.log" && break
    kill -0 "$pid"; sleep .05
  done
  grep -q "$stamp step=0" "$runtime/sway.log"
fi
steps=(0 1 2 3 4)
if [[ -n "${POST_APOLLO_CI_CORD_PEERS:-}" ]]; then steps+=(5 6); fi
for step in "${steps[@]}"; do
  printf '%s\n' "$step" > "$runtime/step.new"; mv "$runtime/step.new" "$runtime/step"
  expected=old; [[ "$step" == 3 ]] && expected=new
  if [[ -n "${POST_APOLLO_CI_CORD_PEERS:-}" && "$step" -ge 3 && "$step" -le 4 ]]; then
    printf '%s\n' "$((step-2))" > "$runtime/lead-step.new"
    mv "$runtime/lead-step.new" "$runtime/sd-cord-layer-step"
  fi
  got=none
  for ((i=0;i<75;i++)); do
    timeout 3 "$grim" -t ppm "$runtime/frame.ppm"
    if [[ -n "$qt_probe" ]]; then
      got="$(python3 -B tests/stage_director/assert_qt_cord_atomic_pixels.py "$runtime/frame.ppm" "$qt_probe")"
    else
      got="$(python3 -B tests/stage_director/assert_cord_atomic_pixels.py "$runtime/frame.ppm")"
    fi
    if grep -q "$stamp step=$step" "$runtime/sway.log" && [[ "$got" == "$expected" ]]; then
      break
    fi
  done
  [[ "$got" == "$expected" ]] && grep -q "$stamp step=$step" "$runtime/sway.log"
  echo "PASS sampled actual wlroots output pixels step=$step frame=$got"
done
