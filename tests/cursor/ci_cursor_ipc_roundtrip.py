#!/usr/bin/env python3
"""Exercise real cursor-manager IPC in a disposable headless CI compositor."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time


def run():
    if os.environ.get("CI") != "true" or os.environ.get("GITHUB_ACTIONS") != "true":
        raise RuntimeError("CI_ONLY")
    sway, swaymsg, mesa, icons = map(Path, sys.argv[1:])
    with tempfile.TemporaryDirectory(prefix="soul-ipc-", dir=os.environ["RUNNER_TEMP"]) as tmp:
        root = Path(tmp)
        config = root / "config"
        config.write_text("output * bg #000000 solid_color\noutput * resolution 1920x1080\nseat seat0 xcursor_theme Adwaita 24\n")
        env = dict(os.environ)
        for key in ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET", "SWAYSOCK",
                    "WLR_RENDERER", "WLR_RENDER_DRM_DEVICE"):
            env.pop(key, None)
        env.update(XDG_RUNTIME_DIR=str(root), XDG_SESSION_TYPE="wayland",
                   WLR_BACKENDS="headless", WLR_HEADLESS_OUTPUTS="1",
                   WLR_LIBINPUT_NO_DEVICES="1", WLR_RENDERER_FORCE_SOFTWARE="1",
                   WLR_RENDERER_ALLOW_SOFTWARE="1", LIBGL_ALWAYS_SOFTWARE="1",
                   EGL_PLATFORM="surfaceless",
                   XCURSOR_PATH=str(icons),
                   __EGL_VENDOR_LIBRARY_FILENAMES=str(mesa / "share/glvnd/egl_vendor.d/50_mesa.json"),
                   LIBGL_DRIVERS_PATH=str(mesa / "lib/dri"),
                   LD_LIBRARY_PATH=str(mesa / "lib"))
        log = root / "sway.log"
        with log.open("wb") as output:
            proc = subprocess.Popen([str(sway), "-d", "-c", str(config)],
                                    env=env, stdout=output, stderr=output)
            try:
                deadline = time.monotonic() + 15
                socket = None
                while time.monotonic() < deadline:
                    if proc.poll() is not None:
                        raise RuntimeError("COMPOSITOR_EXITED")
                    sockets = [p for p in root.glob("sway-ipc.*.sock") if p.is_socket()]
                    if len(sockets) == 1:
                        socket = sockets[0]
                        break
                    time.sleep(0.1)
                if socket is None:
                    raise RuntimeError("NO_IPC_SOCKET")

                def ipc(*args):
                    raw = subprocess.check_output([str(swaymsg), "-s", str(socket), *args],
                                                  env=env, timeout=5)
                    return json.loads(raw)

                def observe():
                    seats = ipc("-t", "get_seats")
                    assert len(seats) == 1 and seats[0]["name"] == "seat0", seats
                    return seats[0]["cursor_theme"]

                def change(theme, size):
                    assert ipc("seat", "seat0", "xcursor_theme", theme, str(size)) == [{"success": True}]
                    assert observe() == {"name": theme, "size": size}, observe()

                # Query the real mounted manager, change size, restore the
                # exact original named manager, and verify each readback.
                assert observe() == {"name": "Adwaita", "size": 24}, observe()
                change("Adwaita", 48)
                change("Adwaita", 24)
                print("CURSOR_IPC_ROUNDTRIP_PASS")
            except BaseException:
                print(log.read_text(errors="replace")[-16000:], file=sys.stderr)
                raise
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                        proc.wait()


if __name__ == "__main__":
    run()
