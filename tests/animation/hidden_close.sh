#!/usr/bin/env bash
# Run only in a disposable, isolated headless environment with the candidate
# SwayPX, swaymsg and foot available. No live compositor/socket or real apps.
set -euo pipefail
: "${PA_SWAYPX_PRIVATE_NATIVE:?set PA_SWAYPX_PRIVATE_NATIVE=1 in an isolated test environment}"
[[ "$PA_SWAYPX_PRIVATE_NATIVE" == 1 ]]
[[ -z "${SWAYSOCK:-}${WAYLAND_DISPLAY:-}${DISPLAY:-}" ]]
sway=${1:?absolute path to candidate SwayPX executable}
[[ "$sway" == /* && -x "$sway" ]]
run=$(mktemp -d "${TMPDIR:-/tmp}/swaypx-hidden-close.XXXXXXXX")
pid=
visible=
cleanup() {
    if [[ -n "$visible" ]]; then kill "$visible" 2>/dev/null || true; wait "$visible" 2>/dev/null || true; fi
    if [[ -n "$pid" ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fi
    rm -rf -- "$run"
}
trap cleanup EXIT
export HOME="$run/home" XDG_RUNTIME_DIR="$run/runtime" XDG_DATA_HOME="$run/data"
export XDG_CONFIG_HOME="$run/config" XDG_CACHE_HOME="$run/cache"
mkdir -p "$HOME" "$XDG_RUNTIME_DIR" "$XDG_DATA_HOME" "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME"
chmod 700 "$XDG_RUNTIME_DIR"
export WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=1 WLR_LIBINPUT_NO_DEVICES=1
export WLR_RENDERER_FORCE_SOFTWARE=1 WLR_RENDERER_ALLOW_SOFTWARE=1 LIBGL_ALWAYS_SOFTWARE=1 EGL_PLATFORM=surfaceless
export DBUS_SESSION_BUS_ADDRESS=unix:path="$run/no-session-bus" DBUS_SYSTEM_BUS_ADDRESS=unix:path="$run/no-system-bus"
cat >"$run/sway.conf" <<'CONF'
xwayland disable
output * mode 1920x1080
focus_follows_mouse no
animation_duration_ms 250
animation open CRT
animation close CRT
default_border pixel 2px
default_floating_border pixel 4px
for_window [app_id="crash-hidden"] floating enable, move scratchpad
CONF
printf '[main]\nresize-by-cells=no\nresize-delay-ms=0\n' >"$run/foot.ini"
ulimit -c 0
"$sway" -c "$run/sway.conf" >"$run/sway.log" 2>&1 & pid=$!
for _ in $(seq 1 100); do
    socket=$(find "$XDG_RUNTIME_DIR" -name 'sway-ipc.*.sock' -print -quit)
    [[ -n "$socket" ]] && break
    kill -0 "$pid" || { cat "$run/sway.log"; exit 1; }
    sleep .05
done
[[ -n "$socket" && -S "$socket" ]]
export SWAYSOCK="$socket"
export WAYLAND_DISPLAY=$(basename "$(find "$XDG_RUNTIME_DIR" -name 'wayland-*' -type s -print -quit)")
swaymsg -r -t get_version >/dev/null
for n in $(seq 1 10); do
    foot --config="$run/foot.ini" --app-id=crash-hidden /usr/bin/sleep 0.15 >"$run/foot-$n.log" 2>&1
    sleep .35
    kill -0 "$pid" || { cat "$run/sway.log"; exit 1; }
    swaymsg -r -t get_tree >/dev/null
done
echo 'HIDDEN_BURST_PASS'
foot --config="$run/foot.ini" --app-id=visible-proof /usr/bin/sleep 2 >"$run/visible.log" 2>&1 & visible=$!
sleep .9
swaymsg -r -t get_tree | python3 -c '
import json, sys
stack=[json.load(sys.stdin)]
found=[]
while stack:
    node=stack.pop()
    stack.extend(node.get("nodes",[])+node.get("floating_nodes",[]))
    if node.get("app_id")=="visible-proof": found.append(node)
assert len(found)==1 and found[0]["rect"]["width"]>0 and found[0]["rect"]["height"]>0
print("VISIBLE_MAPPED",found[0]["rect"])
'
wait "$visible"; visible=
sleep .4
swaymsg -r -t get_tree >/dev/null
kill -0 "$pid"
echo 'VISIBLE_CLOSE_PASS'
