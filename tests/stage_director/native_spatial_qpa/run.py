"""Disposable hosted QPA/Quickshell -> native scene -> actual Atlas."""
import os, pathlib, socket, subprocess, sys, tempfile, time, uuid
assert os.environ.get("CI")==os.environ.get("GITHUB_ACTIONS")=="true"
sway,qs,plugin,mesa,core=sys.argv[1:]
assert all(x.startswith("/nix/store/") for x in (sway,qs,plugin,mesa))
core=pathlib.Path(core).resolve()
assert (core/"services/tesseract/NativeSpatialObservationPolicy.js").is_file()
assert (core/"widgets/PrismWidgetAtlas.qml").is_file()
with tempfile.TemporaryDirectory(prefix="native-spatial-qpa-",dir=os.environ["RUNNER_TEMP"]) as root:
    runtime=pathlib.Path(root)
    config=runtime/"config"
    config.write_text("xwayland disable\nswaybg_command -\noutput * resolution 1920x1080\n")
    shell=runtime/"shell.qml"; shell.write_text(pathlib.Path(__file__).with_name("Shell.qml").read_text())
    (runtime/"core").symlink_to(core,target_is_directory=True)
    env=dict(os.environ,HOME=root,XDG_RUNTIME_DIR=root,XDG_CONFIG_HOME=root,
             XDG_CACHE_HOME=root,XDG_DATA_HOME=root,XDG_SESSION_TYPE="wayland",
             WLR_BACKENDS="headless",WLR_HEADLESS_OUTPUTS="1",WLR_LIBINPUT_NO_DEVICES="1",
             WLR_RENDERER_FORCE_SOFTWARE="1",WLR_RENDERER_ALLOW_SOFTWARE="1",
             LIBGL_ALWAYS_SOFTWARE="1",EGL_PLATFORM="surfaceless",
             __EGL_VENDOR_LIBRARY_FILENAMES=mesa+"/share/glvnd/egl_vendor.d/50_mesa.json",
             LIBGL_DRIVERS_PATH=mesa+"/lib/dri",LD_LIBRARY_PATH=mesa+"/lib")
    for key in ("DISPLAY","WAYLAND_DISPLAY","WAYLAND_SOCKET","SWAYSOCK","WLR_RENDERER","WLR_RENDER_DRM_DEVICE"):
        env.pop(key,None)
    ctl,serverctl=socket.socketpair(type=socket.SOCK_SEQPACKET)
    a,actor=socket.socketpair()
    b,spare=socket.socketpair()
    se=dict(env,SD_CI_NATIVE_SPATIAL="1",SD_CI_SPATIAL_CONTROL=str(serverctl.fileno()),
              SD_CI_SPATIAL_OWNER=str(a.fileno()),SD_CI_SPATIAL_OTHER=str(b.fileno()))
    jobs=[]
    log=open(runtime/"sway.log","w+")
    try:
        comp=subprocess.Popen([sway,"-d","-c",str(config)],env=se,
             pass_fds=(serverctl.fileno(),a.fileno(),b.fileno()),stdout=log,stderr=log)
        jobs.append(comp); serverctl.close();a.close();b.close()
        deadline=time.monotonic()+25
        while not list(runtime.glob("wayland-*")):
            assert comp.poll() is None and time.monotonic()<deadline
            time.sleep(.1)
        qe=dict(env,QT_QPA_PLATFORM="wayland",QT_QUICK_BACKEND="software",
                WAYLAND_SOCKET=str(actor.fileno()),QML_IMPORT_PATH=plugin+"/lib/qt6/qml",
                SD_QPA_SPATIAL="1",SD_QPA_SPATIAL_SESSION=uuid.uuid4().hex,
                SD_QPA_SPATIAL_CONTROL=str(ctl.fileno()),SD_QPA_SPATIAL_PEER=str(os.getpid()))
        app=subprocess.Popen([qs,"--no-color","-p",str(shell)],env=qe,
             pass_fds=(actor.fileno(),ctl.fileno()),stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
        jobs.append(app); actor.close();ctl.close()
        output,_=app.communicate(timeout=40)
        print(output[-20000:])
        assert app.returncode==0 and "SD_QPA_SPATIAL_ATLAS_PASS" in output and "SD_QPA_SPATIAL_FAIL" not in output
    except BaseException:
        log.flush();print((runtime/"sway.log").read_text()[-16000:],file=sys.stderr);raise
    finally:
        spare.close()
        for p in reversed(jobs):
            if p.poll() is None:p.terminate()
        for p in reversed(jobs):
            try:p.wait(timeout=5)
            except subprocess.TimeoutExpired:p.kill();p.wait()
        log.close()
