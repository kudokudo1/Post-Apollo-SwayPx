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
unset DISPLAY WAYLAND_DISPLAY WAYLAND_SOCKET SWAYSOCK WLR_RENDERER WLR_RENDER_DRM_DEVICE
cat > "$runtime/config" <<'CONF'
output * resolution 1920x1080
default_border none
default_floating_border none
CONF
printf '0\n' > "$runtime/step"
"$sway" -d -c "$runtime/config" > "$runtime/sway.log" 2>&1 &
pid=$!
cleanup() {
  status=$?
  kill "$pid" 2>/dev/null || true
  wait "$pid" 2>/dev/null || true
  if ((status)); then tail -n 150 "$runtime/sway.log"; fi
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
for step in 0 1 2 3 4; do
  printf '%s\n' "$step" > "$runtime/step.new"; mv "$runtime/step.new" "$runtime/step"
  expected=old; [[ "$step" == 3 ]] && expected=new
  got=none
  for ((i=0;i<75;i++)); do
    timeout 3 "$grim" -t ppm "$runtime/frame.ppm"
    got="$(python3 -B tests/stage_director/assert_cord_atomic_pixels.py "$runtime/frame.ppm")"
    if grep -q "SD_CORD_ATOMIC_CI step=$step" "$runtime/sway.log" && [[ "$got" == "$expected" ]]; then
      break
    fi
  done
  [[ "$got" == "$expected" ]] && grep -q "SD_CORD_ATOMIC_CI step=$step" "$runtime/sway.log"
  echo "PASS sampled actual wlroots output pixels step=$step frame=$got"
done
