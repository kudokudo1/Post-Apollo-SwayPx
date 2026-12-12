#!/usr/bin/env python3
"""Exercise real cursor-manager IPC in a disposable headless CI compositor."""
import json
import os
from pathlib import Path
import socket
import signal
import struct
import subprocess
import sys
import tempfile
import time


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def words(*values):
    return struct.pack("=" + "I" * len(values), *values)


def string_arg(value):
    data = value.encode("ascii") + b"\0"
    return words(len(data)) + data + bytes((-len(data)) % 4)


class PointerWitness:
    """Minimal real Wayland client: one virtual pointer, no motion/buttons."""
    def __init__(self, path):
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.settimeout(5)
        try:
            self.sock.connect(str(path))
            self.globals = {}
            self.send(1, 1, words(2))  # wl_display.get_registry
            self.sync(3)
            name, version = self.globals["zwlr_virtual_pointer_manager_v1"]
            require(version >= 1, "VIRTUAL_POINTER_PROTOCOL_MISSING")
            self.send(2, 0, words(name) + string_arg("zwlr_virtual_pointer_manager_v1")
                      + words(1, 4))  # wl_registry.bind
            self.send(4, 0, words(0, 5))  # create_virtual_pointer(NULL, new_id)
            self.sync(6)
        except BaseException:
            self.sock.close()
            raise

    def send(self, object_id, opcode, payload):
        self.sock.sendall(words(object_id, ((8 + len(payload)) << 16) | opcode)
                          + payload)

    def receive(self, size):
        data = bytearray()
        while len(data) < size:
            chunk = self.sock.recv(size - len(data))
            require(bool(chunk), "WAYLAND_SOCKET_CLOSED")
            data.extend(chunk)
        return bytes(data)

    def sync(self, callback):
        self.send(1, 0, words(callback))
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline:
            object_id, header = struct.unpack("=II", self.receive(8))
            size, opcode = header >> 16, header & 0xffff
            require(size >= 8 and size % 4 == 0, "INVALID_WAYLAND_EVENT")
            payload = self.receive(size - 8)
            if object_id == 1 and opcode == 0:
                raise RuntimeError(f"WAYLAND_PROTOCOL_ERROR {payload!r}")
            if object_id == 2 and opcode == 0:
                name, length = struct.unpack_from("=II", payload)
                interface = payload[8:8 + length - 1].decode("ascii")
                version = struct.unpack_from("=I", payload, 8 + ((length + 3) & ~3))[0]
                self.globals[interface] = (name, version)
            if object_id == callback and opcode == 0:
                return
        raise RuntimeError("WAYLAND_SYNC_TIMEOUT")

    def close(self):
        self.sock.close()


def run():
    require(os.environ.get("CI") == "true" and os.environ.get("GITHUB_ACTIONS") == "true",
            "CI_ONLY")
    mode = sys.argv[1]
    require(mode in ("baseline", "rendered", "manager-only"), "INVALID_MODE")
    sway, swaymsg, mesa, icons = map(Path, sys.argv[2:])
    with tempfile.TemporaryDirectory(prefix="soul-ipc-", dir=os.environ["RUNNER_TEMP"]) as tmp:
        root = Path(tmp)
        config = root / "config"
        # Same explicit font and output configuration as the established
        # headless smoke. Configure the cursor only after input attachment.
        config.write_text("font pango:monospace 10\n" +
                          ("output * bg #000000 solid_color\noutput * resolution 1920x1080\n"
                           if mode != "manager-only" else ""))
        env = dict(os.environ)
        for key in ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET", "SWAYSOCK",
                    "WLR_RENDERER", "WLR_RENDER_DRM_DEVICE"):
            env.pop(key, None)
        env.update(XDG_RUNTIME_DIR=str(root), XDG_SESSION_TYPE="wayland",
                   WLR_BACKENDS="headless", WLR_HEADLESS_OUTPUTS="0" if mode == "manager-only" else "1",
                   WLR_LIBINPUT_NO_DEVICES="1", WLR_RENDERER_FORCE_SOFTWARE="1",
                   WLR_RENDERER_ALLOW_SOFTWARE="1", LIBGL_ALWAYS_SOFTWARE="1",
                   EGL_PLATFORM="surfaceless",
                   XCURSOR_PATH=str(icons),
                   __EGL_VENDOR_LIBRARY_FILENAMES=str(mesa / "share/glvnd/egl_vendor.d/50_mesa.json"),
                   LIBGL_DRIVERS_PATH=str(mesa / "lib/dri"),
                   LD_LIBRARY_PATH=str(mesa / "lib"))
        log = root / "sway.log"
        command = [str(sway), "-d", "-c", str(config)]
        debugger = os.environ.get("SOUL_CURSOR_CI_GDB")
        if debugger:
            require(mode in ("baseline", "rendered") and Path(debugger).is_file(),
                    "INVALID_DEBUGGER_MODE")
            command = [debugger, "--batch", "-nx", "-nh", "-return-child-result",
                       "-ex", "set pagination off",
                       "-ex", "set confirm off",
                       "-ex", "set startup-with-shell off",
                       "-ex", "set disable-randomization off",
                       "-ex", "set debuginfod enabled off",
                       "-ex", "run", "-ex", "echo CURSOR_CI_BACKTRACE\\n",
                       "-ex", "bt 30", "-ex", "info sharedlibrary",
                       "--args", *command]
        with log.open("wb") as output:
            proc = subprocess.Popen(command, env=env, stdout=output, stderr=output,
                                    start_new_session=bool(debugger))
            witness = None
            try:
                deadline = time.monotonic() + (40 if debugger else 20)
                ipc_socket = None
                wayland_socket = None
                last = ""
                while time.monotonic() < deadline:
                    require(proc.poll() is None, f"COMPOSITOR_EXITED_{proc.returncode}")
                    sockets = [p for p in root.glob("sway-ipc.*.sock") if p.is_socket()]
                    displays = [p for p in root.glob("wayland-*") if p.is_socket()]
                    if len(sockets) == 1 and len(displays) == 1:
                        try:
                            probe = subprocess.run([str(swaymsg), "-s", str(sockets[0]),
                                                    "-r", "-t", "get_outputs"],
                                                   env=env, capture_output=True,
                                                   text=True, timeout=2)
                            if probe.returncode == 0:
                                outputs = json.loads(probe.stdout)
                                if isinstance(outputs, list) and (bool(outputs) == (mode != "manager-only")):
                                    ipc_socket, wayland_socket = sockets[0], displays[0]
                                    break
                            last = probe.stderr[-500:]
                        except (subprocess.TimeoutExpired, ValueError) as error:
                            last = str(error)
                    time.sleep(0.1)
                require(ipc_socket is not None, "COMPOSITOR_NOT_READY " + last)
                print(f"CURSOR_CI_READY mode={mode} // output state observed", flush=True)

                def ipc(*args):
                    result = subprocess.run([str(swaymsg), "-s", str(ipc_socket),
                                             "-r", *args], env=env,
                                            capture_output=True, text=True, timeout=5)
                    require(result.returncode == 0, "IPC_FAILED " + result.stderr[-1000:])
                    return json.loads(result.stdout)

                witness = PointerWitness(wayland_socket)
                seats = ipc("-t", "get_seats")
                require(len(seats) == 1 and seats[0]["name"] == "seat0", f"UNEXPECTED_SEAT {seats}")
                require(seats[0]["capabilities"] & 1, "POINTER_CAPABILITY_MISSING")
                require(any(d.get("type") == "pointer" for d in seats[0]["devices"]),
                        "ATTACHED_POINTER_MISSING")
                print("CURSOR_CI_POINTER_ATTACHED // no events injected", flush=True)
                if mode == "baseline":
                    require(proc.poll() is None, "BASELINE_EXITED_AFTER_ATTACH")
                    print("CURSOR_BASELINE_ATTACH_PASS", flush=True)
                    return

                def observe():
                    seats = ipc("-t", "get_seats")
                    require(len(seats) == 1 and seats[0]["name"] == "seat0", f"UNEXPECTED_SEAT {seats}")
                    return seats[0]["cursor_theme"]

                def change(theme, size):
                    reply = ipc("seat", "seat0", "xcursor_theme", theme, str(size))
                    require(reply == [{"success": True}], f"COMMAND_REJECTED {reply}")
                    actual = observe()
                    require(actual == {"name": theme, "size": size}, f"READBACK_MISMATCH {actual}")
                    print(f"CURSOR_CI_READBACK {theme} {size}", flush=True)

                # Default manager must be distinguishable from a named theme.
                require(seats[0].get("cursor_default_reset_supported") is True,
                        "DEFAULT_RESET_CAPABILITY_MISSING")
                require(observe() == {"name": None, "size": 24}, "UNEXPECTED_INITIAL_DEFAULT")
                change("Adwaita", 48)
                for size in (32, 24):
                    reply = ipc("seat", "seat0", "xcursor_theme_reset", str(size))
                    require(reply == [{"success": True}], f"RESET_REJECTED {reply}")
                    require(observe() == {"name": None, "size": size}, "DEFAULT_RESET_READBACK_MISMATCH")
                # Unrelated seat settings must not overwrite the explicit default.
                reply = ipc("seat", "seat0", "hide_cursor", "0")
                require(reply == [{"success": True}], f"UNRELATED_SEAT_COMMAND_REJECTED {reply}")
                require(observe() == {"name": None, "size": 24}, "UNRELATED_SEAT_CHANGED_CURSOR")
                print("CURSOR_DEFAULT_RESET_PASS", flush=True)
                # Named baseline established via actual IPC, then change and restore.
                change("Adwaita", 24)
                original = observe()
                change("Adwaita", 48)
                change(original["name"], original["size"])
                require(proc.poll() is None, "COMPOSITOR_EXITED_AFTER_RESTORE")
                print(f"CURSOR_IPC_ROUNDTRIP_PASS mode={mode}", flush=True)
            except BaseException:
                print(f"COMPOSITOR_EXIT_STATUS={proc.poll()}", file=sys.stderr)
                raise
            finally:
                if witness is not None:
                    witness.close()
                if debugger:
                    # On a crash the debugger can still be writing its stack.
                    # Allow it to exit before bounded cleanup of the test group.
                    if proc.poll() is None:
                        try:
                            proc.wait(timeout=8)
                        except subprocess.TimeoutExpired:
                            proc.send_signal(signal.SIGINT)
                            try:
                                proc.wait(timeout=5)
                            except subprocess.TimeoutExpired:
                                pass
                    try:
                        os.killpg(proc.pid, signal.SIGKILL)
                    except ProcessLookupError:
                        pass
                    proc.wait()
                elif proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                        proc.wait()
                data = log.read_text(errors="replace")
                if debugger:
                    # Emit the actual stack even if the library list is long.
                    marker = data.rfind("CURSOR_CI_BACKTRACE")
                    if marker >= 0:
                        print(data[marker:marker + 24000], file=sys.stderr)
                    else:
                        print("CURSOR_CI_BACKTRACE_MISSING", file=sys.stderr)
                print(data[-20000:], file=sys.stderr)


if __name__ == "__main__":
    run()
