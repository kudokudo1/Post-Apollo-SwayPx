"""Actual private headless SwayPX command negative witness; no physical devices."""
import json,os,socket,struct,subprocess,sys,tempfile,time
from pathlib import Path
HEADER=struct.Struct("=6sII")
def call(path,kind,payload=b""):
    with socket.socket(socket.AF_UNIX,socket.SOCK_STREAM) as channel:
        channel.settimeout(2);channel.connect(str(path))
        channel.sendall(HEADER.pack(b"i3-ipc",len(payload),kind)+payload)
        def exact(n):
            data=b""
            while len(data)<n:
                part=channel.recv(n-len(data))
                if not part:raise EOFError
                data+=part
            return data
        magic,length,reply=HEADER.unpack(exact(HEADER.size))
        assert magic==b"i3-ipc" and length<2_000_000 and reply==kind
        return json.loads(exact(length))
def main():
    assert os.environ.get("CI")=="true" and os.environ.get("GITHUB_ACTIONS")=="true"
    sway,mesa=sys.argv[1:]
    with tempfile.TemporaryDirectory() as d:
        r=Path(d);r.chmod(0o700);config=r/"config";config.write_text("xwayland disable\nfont pango:monospace 10\n")
        env=dict(os.environ)
        for k in ("DISPLAY","WAYLAND_DISPLAY","WAYLAND_SOCKET","SWAYSOCK","WLR_RENDERER","WLR_RENDER_DRM_DEVICE"):env.pop(k,None)
        env.update(XDG_RUNTIME_DIR=d,XDG_SESSION_TYPE="wayland",WLR_BACKENDS="headless",WLR_HEADLESS_OUTPUTS="0",
            WLR_LIBINPUT_NO_DEVICES="1",WLR_RENDERER_FORCE_SOFTWARE="1",WLR_RENDERER_ALLOW_SOFTWARE="1",
            LIBGL_ALWAYS_SOFTWARE="1",EGL_PLATFORM="surfaceless",__EGL_VENDOR_LIBRARY_FILENAMES=mesa+"/share/glvnd/egl_vendor.d/50_mesa.json",
            LIBGL_DRIVERS_PATH=mesa+"/lib/dri",LD_LIBRARY_PATH=mesa+"/lib")
        with (r/"log").open("wb") as log:
            proc=subprocess.Popen([sway,"-d","-c",str(config)],env=env,stdout=log,stderr=log)
            try:
                for _ in range(200):
                    paths=list(r.glob("sway-ipc.*.sock"))
                    if len(paths)==1:
                        try:inputs=call(paths[0],100);break
                        except OSError:pass
                    assert proc.poll() is None
                    time.sleep(.1)
                else:raise AssertionError("no private socket")
                assert isinstance(inputs,list) and all("post_apollo_mouse_learn" not in x for x in inputs)
                for body in (b"{}",b'{"op":"learn","device":"missing","incarnation":1}',b'{"op":"cancel"}',b'{"op":"learn","device":"missing","incarnation":1,"extra":true}',b"null"):
                    assert call(paths[0],103,body)=={"success":False}
                assert call(paths[0],100)==inputs
                print("PA_MOUSE_LEARN_NATIVE_NEGATIVE_PASS")
            except BaseException:
                print((r/"log").read_text(errors="replace")[-4000:]);raise
            finally:
                proc.terminate()
                try:proc.wait(timeout=3)
                except subprocess.TimeoutExpired:proc.kill();proc.wait()
if __name__=="__main__":main()
