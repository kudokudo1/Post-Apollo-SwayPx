#!/usr/bin/env python3
"""Official exact Brave package, disposable profile, native XX without marker.
Clean browser-owned Linux end-session before private compositor restart.
Only opaque receipts; no browsing data read.
"""
from collections import Counter
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json,os,pathlib,re,signal,subprocess,sys,threading,time
runtime=pathlib.Path(sys.argv[1]);display=sys.argv[2]
assert os.environ.get("CI")==os.environ.get("GITHUB_ACTIONS")=="true"
assert runtime.is_relative_to(pathlib.Path(os.environ["RUNNER_TEMP"]))
phase=os.environ["TIMEW_XX_BRAVE_PHASE"];assert phase in ("save","restore")
root=pathlib.Path(os.environ["SWAYPX_TIMEW_XX_STATE_DIR"])
assert root.is_relative_to(pathlib.Path(os.environ["RUNNER_TEMP"]))
profile=root/"disposable-profile";profile.mkdir(mode=0o700,exist_ok=True)
ipc=list(runtime.glob("sway-ipc.*.sock"));assert len(ipc)==1
msg=os.environ["STAGE_DIRECTOR_TEST_SWAYMSG"];exe=os.environ["SWAYPX_TIMEW_XX_CLIENT_EXE"]
# Only this test's synthetic committed navigation, on a private loopback
# endpoint. A new/initial about:blank entry may be omitted by SessionService.
visits=set()
class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path not in ("/fixture-a","/fixture-b"):
            self.send_error(404);return
        body=b"<!doctype html><title>TimeW native fixture</title><p>Committed synthetic session page</p>"
        self.send_response(200);self.send_header("Content-Type","text/html; charset=utf-8")
        self.send_header("Content-Length",str(len(body)));self.end_headers();self.wfile.write(body)
        visits.add(self.path)
    def log_message(self,*args):pass
port_file=root/"fixture-port"
http=ThreadingHTTPServer(("127.0.0.1",0 if phase=="save" else int(port_file.read_text())),Handler)
if phase=="save":port_file.write_text(str(http.server_address[1]))
thread=threading.Thread(target=http.serve_forever,daemon=True);thread.start()
urls=["http://127.0.0.1:"+str(http.server_address[1])+x for x in ("/fixture-a","/fixture-b")]
env=dict(os.environ,WAYLAND_DISPLAY=display,SWAYSOCK=str(ipc[0]),WAYLAND_DEBUG="client")
args=[exe,"--user-data-dir="+str(profile),"--ozone-platform=wayland","--enable-features=WaylandSessionManagement",
      "--no-first-run","--no-default-browser-check","--disable-background-networking","--disable-sync","--disable-component-update",
      "--disable-default-apps","--disable-extensions","--disable-gpu"]
def own_store():
    # Only OUR compositor state, never the browser's profile/session bytes.
    rows=(root/"identity-v1").read_text().splitlines()
    return [line.split()[3] for line in rows if line.startswith("W ")]
def get():
    tree=json.loads(subprocess.check_output([msg,"-s",str(ipc[0]),"-r","-t","get_tree"],timeout=4))
    def walk(n):
        if n.get("app_id")=="brave-browser" and n.get("shell")=="xdg_shell":
            yield n.get("post_apollo_durable_window_identity")
        for k in ("nodes","floating_nodes"):
            for c in n.get(k,[]):yield from walk(c)
    return list(walk(tree))
def wait_count(count):
    rows=[]
    for _ in range(180):
        if p.poll() is not None:
            raise AssertionError("private Brave exited before native receipt, rc="+str(p.returncode))
        rows=get()
        if len(rows)==count and all(isinstance(v,str) and len(v)==32 for v in rows):return sorted(rows)
        time.sleep(.2)
    raise AssertionError(f"exact Brave XX window receipt unavailable: mapped={len(rows)} opaque={sum(isinstance(x,str) for x in rows)}")
def trace_counts():
    counts=Counter()
    with trace_path.open(errors="replace") as f:
        for line in f:
            m=re.search(r"(xx_(?:session_manager|session|toplevel_session)_v1)[#@]\d+\.(\w+)",line)
            if m:
                counts[m[1]+"."+m[2]]+=1
                if m[2]=="get_session":
                    counts["session_request_null" if re.search(r"(?:nil|null)\)?$",line.rstrip()) else "session_request_existing"]+=1
            err=re.search(r"ERROR:([^\](]+)",line)
            if err:counts["browser_error:"+err[1][:72]]+=1
    # Logs deliberately contain only protocol event names and counts;
    # no session bearer, path, raw Wayland transcript, title or URL.
    print("TIMEW_XX_BRAVE_TRACE_COUNTS",json.dumps(dict(counts),sort_keys=True))
if phase=="restore":
    expected=json.loads((root/"expected-brave").read_text())
    prior=own_store()
    assert set(prior)==set(expected),"compositor durable receipt missing before Brave launch"
    print("TIMEW_XX_BRAVE_OWNER_BEFORE_RESTORE",len(prior))
trace_path=runtime/"brave-protocol-trace.log"
trace=trace_path.open("wb")
p=subprocess.Popen(args+(["--new-window",urls[0]] if phase=="save" else ["--restore-last-session"]),
                   env=env,start_new_session=True,stdout=subprocess.DEVNULL,stderr=trace)
try:
    if phase=="save":
        wait_count(1)
        q=subprocess.Popen(args+["--new-window",urls[1]],env=env,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        q.wait(timeout=30)
    rows=wait_count(2);assert len(set(rows))==2
    if phase=="save":
        for _ in range(100):
            if len(visits)==2:break
            time.sleep(.1)
        assert len(visits)==2,"two committed synthetic navigations not observed"
    # Let its own session writer flush. No browser profile inspection.
    time.sleep(12)
    assert wait_count(2)==rows
    assert set(own_store())==set(rows),"mapped receipts not durable in compositor owner"
    if phase=="save":
        (root/"expected-brave").write_text(json.dumps(rows))
        # Chromium 152 intentionally does not automatically restore after a
        # compositor-first crash, even with --restore-last-session. Its
        # documented POSIX SIGTERM handler invokes chrome::SessionEnding,
        # flushes the browser-owned session and exits without individually
        # closing the windows. Signal ONLY our exact private browser process.
        p.terminate()
        clean_rc=p.wait(timeout=20)
        assert clean_rc==0,f"private Brave end-session did not finish cleanly: rc={clean_rc}"
        assert set(own_store())==set(rows),"native receipts revoked during browser end-session"
        print("TIMEW_XX_BRAVE_CLEAN_END_SESSION_PASS two receipts retained")
        # The existing outer harness now retires its private compositor.
    else:assert rows==expected,"Brave receipt set changed across private restart"
    print("TIMEW_XX_BRAVE_1_94_121_"+phase.upper()+"_PASS two invisible native receipts")
finally:
    # Exactly own private process group; no user process or global kill.
    try:p.wait(timeout=4)
    except subprocess.TimeoutExpired:
        os.killpg(p.pid,signal.SIGKILL);p.wait(timeout=5)
    trace.close();trace_counts()
    http.shutdown();http.server_close()
