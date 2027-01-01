#!/usr/bin/env python3
"""Two real private compositor boots, same native client-owned names and rekey."""
import json,os,pathlib,subprocess,sys,time
runtime=pathlib.Path(sys.argv[1]);display=sys.argv[2]
assert os.environ.get("CI")==os.environ.get("GITHUB_ACTIONS")=="true"
assert runtime.is_relative_to(pathlib.Path(os.environ["RUNNER_TEMP"]))
phase=os.environ["TIMEW_XX_PHASE"];assert phase in ("save","restore")
root=pathlib.Path(os.environ["SWAYPX_TIMEW_XX_STATE_DIR"])
assert root.is_relative_to(pathlib.Path(os.environ["RUNNER_TEMP"]))
ipc=list(runtime.glob("sway-ipc.*.sock"));assert len(ipc)==1
msg=os.environ["STAGE_DIRECTOR_TEST_SWAYMSG"]
env=dict(os.environ,WAYLAND_DISPLAY=display,SWAYSOCK=str(ipc[0]))
client=os.environ["SWAYPX_TIMEW_XX_CLIENT_EXE"]
subprocess.run([os.environ["TIMEW_XX_DENIED_CLIENT"],"denied"],env=env,check=True,timeout=5)
p=subprocess.Popen([client,phase,str(root/"client-session")],env=env)
try:
    for _ in range(120):
        assert p.poll() is None,"fixture lost native Wayland connection"
        tree=json.loads(subprocess.check_output([msg,"-s",str(ipc[0]),"-r","-t","get_tree"],timeout=4))
        def walk(n):
            if n.get("app_id")=="pa-timew-xx-ci" and n.get("post_apollo_durable_window_identity"):
                yield n["name"],n["post_apollo_durable_window_identity"]
            for k in ("nodes","floating_nodes"):
                for c in n.get(k,[]):yield from walk(c)
        rows=dict(walk(tree))
        if set(rows)=={"XX fixture A","XX fixture B"}:break
        time.sleep(.1)
    else:raise AssertionError("exact native identity readback unavailable")
    assert len(set(rows.values()))==2 and all(len(v)==32 for v in rows.values())
    if phase=="save":(root/"expected-fixture").write_text(json.dumps(rows))
    else:assert rows==json.loads((root/"expected-fixture").read_text()),"native identity changed across compositor boot/rekey"
    print("TIMEW_XX_NATIVE_"+phase.upper()+"_PASS two exact native views, no placement mutation")
finally:
    p.terminate();p.wait(timeout=5)
