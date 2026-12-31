#!/usr/bin/env bash
# Run only an explicit freshly built compositor, with a private runtime.
set -euo pipefail
sway_bin="$(realpath "${1:?pass freshly built sway binary}")"
work="$(mktemp -d)"
mkdir "$work/runtime" "$work/home"
chmod 700 "$work/runtime"
printf '%s\n' 'xwayland disable' 'output HEADLESS-1 mode --custom 1280x800' > "$work/sway.conf"
env -u WAYLAND_DISPLAY -u DISPLAY -u SWAYSOCK HOME="$work/home" XDG_RUNTIME_DIR="$work/runtime" WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=1 WLR_RENDERER=pixman "$sway_bin" --config "$work/sway.conf" >"$work/sway.log" 2>&1 &
pid=$!
trap 'kill "$pid" 2>/dev/null || true; rm -rf "$work"' EXIT
socket=""
for i in $(seq 1 50); do
    socket="$(find "$work/runtime" -type s -name 'sway-ipc*' -print -quit)"
    [ -z "$socket" ] || break
    sleep .2
done
[ -n "$socket" ] || { cat "$work/sway.log"; exit 1; }
SWAYSOCK="$socket" swaymsg -t get_outputs -r | python3 -c 'import sys,json;d=json.load(sys.stdin);assert any(o["active"] and o["post_apollo_output_generation"]>0 for o in d)'
# No input device is created or opened by this fixture. The fabricated name
# is required to fail, even with otherwise well-formed generation/mapping.
SWAYSOCK="$socket" swaymsg -r 'input "999:999:synthetic-tablet" post_apollo_tablet_map 1 1 output HEADLESS-1 1' > "$work/refusal.json" || true
python3 -c 'import json,sys;v=json.load(open(sys.argv[1]));assert v[0]["success"] is False and "Stale tablet receipt" in v[0]["error"]' "$work/refusal.json"
echo TABLET_NATIVE_HEADLESS_REFUSAL_PASS
