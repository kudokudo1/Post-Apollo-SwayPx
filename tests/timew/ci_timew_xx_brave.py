#!/usr/bin/env python3
"""Official exact Brave package, disposable profile, native XX without marker.
Compositor-first restart, only opaque receipt sets; no browsing data read.
"""
import json,os,pathlib,signal,subprocess,sys,time
runtime=pathlib.Path(sys.argv[1]);display=sys.argv[2]
assert os.environ.get("CI")==os.environ.get("GITHUB_ACTIONS")=="true"
assert runtime.is_relative_to(pathlib.Path(os.environ["RUNNER_TEMP"]))
phase=os.environ["TIMEW_XX_BRAVE_PHASE"];assert phase in ("save","restore")
root=pathlib.Path(os.environ["SWAYPX_TIMEW_XX_STATE_DIR"])
assert root.is_relative_to(pathlib.Path(os.environ["RUNNER_TEMP"]))
profile=root/"disposable-profile";profile.mkdir(mode=0o700,exist_ok=True)
ipc=list(runtime.glob("sway-ipc.*.sock"));assert len(ipc)==1
msg=os.environ["STAGE_DIRECTOR_TEST_SWAYMSG"];exe=os.environ["SWAYPX_TIMEW_XX_CLIENT_EXE"]
env=dict(os.environ,WAYLAND_DISPLAY=display,SWAYSOCK=str(ipc[0]))
args=[exe,"--user-data-dir="+str(profile),"--ozone-platform=wayland","--enable-features=WaylandSessionManagement",
      "--no-first-run","--no-default-browser-check","--disable-background-networking","--disable-sync","--disable-component-update",
      "--disable-default-apps","--disable-extensions","--disable-gpu"]
def get():
    tree=json.loads(subprocess.check_output([msg,"-s",str(ipc[0]),"-r","-t","get_tree"],timeout=4))
    def walk(n):
        if n.get("app_id")=="brave-browser" and n.get("shell")=="xdg_shell":
            yield n.get("post_apollo_durable_window_identity")
        for k in ("nodes","floating_nodes"):
            for c in n.get(k,[]):yield from walk(c)
    return list(walk(tree))
def wait_count(count):
    for _ in range(180):
        rows=get()
        if len(rows)==count and all(isinstance(v,str) and len(v)==32 for v in rows):return sorted(rows)
        time.sleep(.2)
    raise AssertionError("exact Brave XX native receipt unavailable")
p=subprocess.Popen(args+(["--new-window","about:blank"] if phase=="save" else ["--restore-last-session"]),
                   env=env,start_new_session=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
try:
    if phase=="save":
        wait_count(1)
        q=subprocess.Popen(args+["--new-window","about:blank"],env=env,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        q.wait(timeout=30)
    rows=wait_count(2);assert len(set(rows))==2
    # Let Brave's own session writer persist the opaque platform session and
    # ordinary synthetic pages. Do not open, parse or inspect its profile files.
    time.sleep(12)
    assert wait_count(2)==rows
    if phase=="save":
        (root/"expected-brave").write_text(json.dumps(rows))
        # Explicitly end ONLY the disposable compositor. Its normal teardown
        # retires clients and keeps receipts; browser is not closed first.
        subprocess.run([msg,"-s",str(ipc[0]),"-r","-t","command","exit"],timeout=5,capture_output=True)
    else:assert rows==json.loads((root/"expected-brave").read_text()),"Brave receipt set changed across private restart"
    print("TIMEW_XX_BRAVE_1_94_121_"+phase.upper()+"_PASS two invisible native receipts")
finally:
    # Exactly own private process group; no user process or global kill.
    try:p.wait(timeout=4)
    except subprocess.TimeoutExpired:
        os.killpg(p.pid,signal.SIGKILL);p.wait(timeout=5)
