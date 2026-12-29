"""Only GitHub-hosted CI: inherited exact private client sockets and control."""
import os, pathlib, select, socket, struct, subprocess, sys, tempfile, time
assert os.environ.get("CI") == os.environ.get("GITHUB_ACTIONS") == "true"
sway, client, mesa = sys.argv[1:]
assert sway.startswith("/nix/store/") and client.startswith("/nix/store/") and mesa.startswith("/nix/store/")
with tempfile.TemporaryDirectory(prefix="native-spatial-",dir=os.environ["RUNNER_TEMP"]) as root:
    runtime=pathlib.Path(root)
    config=runtime/"config"
    config.write_text("xwayland disable\nswaybg_command -\noutput * resolution 1920x1080\n")
    env=dict(os.environ, HOME=root, XDG_RUNTIME_DIR=root, XDG_CONFIG_HOME=root,
             XDG_CACHE_HOME=root, XDG_DATA_HOME=root, XDG_SESSION_TYPE="wayland",
             WLR_BACKENDS="headless",WLR_HEADLESS_OUTPUTS="1",
             WLR_LIBINPUT_NO_DEVICES="1", WLR_RENDERER_FORCE_SOFTWARE="1",
             WLR_RENDERER_ALLOW_SOFTWARE="1",LIBGL_ALWAYS_SOFTWARE="1",
             EGL_PLATFORM="surfaceless",
             __EGL_VENDOR_LIBRARY_FILENAMES=mesa+"/share/glvnd/egl_vendor.d/50_mesa.json",
             LIBGL_DRIVERS_PATH=mesa+"/lib/dri",LD_LIBRARY_PATH=mesa+"/lib")
    for key in ("DISPLAY","WAYLAND_DISPLAY","WAYLAND_SOCKET","SWAYSOCK","WLR_RENDERER","WLR_RENDER_DRM_DEVICE"):
        env.pop(key,None)
    ctl,serverctl=socket.socketpair(type=socket.SOCK_SEQPACKET)
    a,clienta=socket.socketpair()
    b,clientb=socket.socketpair()
    server_env=dict(env,SD_CI_NATIVE_SPATIAL="1",SD_CI_SPATIAL_CONTROL=str(serverctl.fileno()),
                    SD_CI_SPATIAL_OWNER=str(a.fileno()),SD_CI_SPATIAL_OTHER=str(b.fileno()))
    jobs=[]
    log=open(runtime/"sway.log","w+")
    try:
        comp=subprocess.Popen([sway,"-d","-c",str(config)],env=server_env,
                pass_fds=(serverctl.fileno(),a.fileno(),b.fileno()),stdout=log,stderr=log)
        jobs.append(comp)
        serverctl.close(); a.close(); b.close()
        deadline=time.monotonic()+25
        while not list(runtime.glob("wayland-*")):
            assert comp.poll() is None and time.monotonic()<deadline
            time.sleep(.1)
        def child(fd):
            p=subprocess.Popen([client],env=dict(env,WAYLAND_SOCKET=str(fd.fileno())),
               pass_fds=(fd.fileno(),),stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
            jobs.append(p); fd.close()
            return p
        def line(p, prefix):
            assert select.select([p.stdout],[],[],15)[0],"client output timeout"
            value=p.stdout.readline().strip()
            assert value.startswith(prefix), value
            return value.split()
        owner=child(clienta)
        _,rootid,roleid=line(owner,"MAPPED ")
        other=child(clientb)
        _,otherroot,otherrole=line(other,"MAPPED ")
        assert (rootid,roleid)==(otherroot,otherrole), "require same numeric ID collision"
        ctl.settimeout(3)
        def request(op,who,gen=0,rootid=rootid,roleid=roleid):
            ctl.sendall(struct.pack("=IIIIQ",op,who,int(rootid),int(roleid),gen))
            raw=ctl.recv(256)
            assert len(raw)==struct.calcsize("=IIQiiiiii64s"),len(raw)
            return struct.unpack("=IIQiiiiii64s",raw)
        assert request(1,1)[0]==0, "same namespace/client-local ID collision accepted"
        assert request(1,0,rootid=roleid,roleid=rootid)[0]==0, "wrong role class accepted"
        first=request(1,0)
        assert first[:3]==(1,1,1),first
        assert first[3:9]==(53,41,320,240,320,240),first
        assert first[9].rstrip(b"\0")==b"HEADLESS-1",first
        assert request(2,1,first[2])[0]==0
        print('SD_NATIVE_SPATIAL_INITIAL_SAMPLE',first,flush=True)
        second=request(2,0,first[2])
        assert second[:3]==(1,2,1) and second[3:]==first[3:],second
        def command(p,text,expected):
            p.stdin.write(text+"\n");p.stdin.flush()
            line(p,expected)
        command(owner,"u","UNMAPPED")
        assert request(2,0,first[2])[0]==0
        print("SD_NATIVE_SPATIAL_UNMAP_REVOKED",flush=True)
        command(owner,"m","REMAPPED")
        assert request(2,0,first[2])[0]==0, "old generation survived remap"
        fresh=request(1,0)
        assert fresh[:3]==(1,1,2) and fresh[3:]==first[3:],fresh
        assert request(2,0,first[2])[0]==0
        owner.stdin.write("q\n");owner.stdin.flush()
        assert owner.wait(timeout=10)==0
        assert request(2,0,fresh[2])[0]==0, "destroyed client still observed"
        other.stdin.write("q\n");other.stdin.flush()
        assert other.wait(timeout=10)==0
        print("SD_NATIVE_SPATIAL_OBSERVE_PASS geometry=53,41,320,240 configured_and_committed=1 same_namespace_collision_refused=1 remap_revoked=1 destroyed_revoked=1 authority=NONE")
    except BaseException:
        log.flush()
        print((runtime/"sway.log").read_text()[-18000:],file=sys.stderr)
        raise
    finally:
        for p in reversed(jobs):
            if p.poll() is None:p.terminate()
        for p in reversed(jobs):
            try:p.wait(timeout=5)
            except subprocess.TimeoutExpired:p.kill();p.wait()
        log.close()
