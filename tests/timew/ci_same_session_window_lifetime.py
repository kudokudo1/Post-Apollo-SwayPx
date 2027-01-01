#!/usr/bin/env python3
"""Real private compositor: same app-id surfaces, stable mapped lifetimes."""
import json,os,pathlib,subprocess,sys,time
runtime=pathlib.Path(sys.argv[1]);wayland=sys.argv[2]
assert os.environ.get("CI")=="true" and os.environ.get("GITHUB_ACTIONS")=="true"
assert runtime.is_relative_to(pathlib.Path(os.environ["RUNNER_TEMP"])) and wayland.startswith("wayland-")
foot=os.environ["STAGE_DIRECTOR_TEST_FOOT"];msg=os.environ["STAGE_DIRECTOR_TEST_SWAYMSG"]
assert pathlib.Path(foot).is_file() and pathlib.Path(msg).is_file()
paths=list(runtime.glob("sway-ipc.*.sock"));assert len(paths)==1
home=runtime/"home";home.mkdir(mode=0o700,exist_ok=True)
config=runtime/"config-home";config.mkdir(mode=0o700,exist_ok=True)
env=dict(os.environ,HOME=str(home),XDG_CONFIG_HOME=str(config),XDG_RUNTIME_DIR=str(runtime),
         WAYLAND_DISPLAY=wayland,SWAYSOCK=str(paths[0]))
env.pop("DISPLAY",None)
app="pa-timew-duplicate-ci";field="post_apollo_window_lifetime";actors=[]
def query(kind,payload=None):
    args=[msg,"-r","-t",kind]
    if payload is not None:args.append(payload)
    return json.loads(subprocess.check_output(args,env=env,timeout=4))
def windows():
    def walk(node):
        if node.get("app_id")==app:
            # During native unmap/destroy, the producer deliberately omits
            # the retired lifetime; never mistake it for a live candidate.
            if field in node:
                assert type(node[field]) is int and node[field]>0
                yield (node["id"],node[field])
        elif not node.get("app_id") and not node.get("window_properties"):
            assert field not in node, "non-view node got lifetime"
        for key in ("nodes","floating_nodes"):
            for child in node.get(key,[]):yield from walk(child)
    return dict(walk(query("get_tree")))
def wait_for(predicate):
    for _ in range(100):
        rows=windows()
        if predicate(rows):return rows
        time.sleep(.10)
    raise AssertionError("native window condition unavailable")
def create(name):
    actor=subprocess.Popen([foot,"--app-id="+app,"--title="+name,
                            "--window-size-pixels=480x340","/usr/bin/sleep","50"],
                            env=env,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    actors.append(actor)
def command(cid,text):
    rows=query("command",f"[con_id={cid}] {text}")
    assert rows and all(x.get("success") is True for x in rows),rows
try:
    create("Fixture A");first=wait_for(lambda r:len(r)==1);a=next(iter(first))
    create("Fixture B");both=wait_for(lambda r:len(r)==2);b=next(x for x in both if x!=a)
    assert both[a]==first[a] and both[a]!=both[b]
    command(a,"floating enable");command(a,"move container to workspace 2")
    stable=wait_for(lambda r:r==both)
    assert stable==both
    command(a,"kill");wait_for(lambda r:r=={b:both[b]})
    create("Fixture C");new=wait_for(lambda r:len(r)==2)
    c=next(x for x in new if x!=b)
    assert new[b]==both[b] and new[c]>max(both.values()) and c!=a
    print("TIMEW_NATIVE_MAPPED_LIFETIME_PASS two identical app IDs, move stable, close/reopen new generation")
finally:
    for p in actors:
        if p.poll() is None:p.terminate()
    for p in actors:
        try:p.wait(timeout=3)
        except subprocess.TimeoutExpired:p.kill();p.wait()
