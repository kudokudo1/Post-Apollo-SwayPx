import hashlib,os,pathlib,shlex,tempfile,subprocess,socket,struct,time,stat
import argparse
import sys
parser=argparse.ArgumentParser(description="Private pinned shipping Projector actor witness (Linux)")
for name in ("sway", "scenefx", "wlroots", "wlr-headers", "protocol-headers",
             "qt-headers", "post-apollo", "custody-source", "pins"):
 parser.add_argument("--"+name, required=True, type=pathlib.Path)
parser.add_argument("--arm", action="store_true", help="Arm launch in the disposable compositor only")
args=parser.parse_args()
sources=pathlib.Path(__file__).resolve().parent
sway=args.sway.resolve(strict=True)
# No ambient host Wayland, Sway IPC, audio services or ordinary launcher inherited.
assert sys.platform.startswith("linux")
inputs={"sway":sway, "scenefx":args.scenefx, "wlroots":args.wlroots,
        "quickshell":pathlib.Path("/usr/bin/quickshell"),
        "fixture":sources/"Shell.qml",
        "projector":args.post_apollo/"widgets/ProjectorW.qml",
        "custody_c":args.custody_source/"sway/projector_launch_custody.c",
        "custody_h":args.custody_source/"include/sway/projector_launch_custody.h"}
import json
pins=json.loads(args.pins.read_text())
for label, exact in inputs.items():
 if not exact.is_file() or hashlib.sha256(exact.read_bytes()).hexdigest()!=pins.get(label):
  raise SystemExit("Unsupported pin for "+label+"; nothing started")
with tempfile.TemporaryDirectory(prefix='projector-qwindow-') as t:
 d=pathlib.Path(t); (d/'cust.c').write_text((sources / "custody_scene_probe.c").read_text()); q=d/'PrivateProof'; q.mkdir(); (q/'Witness.cpp').write_text((sources / "Witness.cpp").read_text()); (q/'qmldir').write_text('module PrivateProof\nplugin witness\n')

 for part in ('widgets','components','services','assets','modules'): (d/part).symlink_to(args.post_apollo.resolve()/part,target_is_directory=True)
 cfg=d/'headless.conf'; cfg.write_text('xwayland disable\nblur disable\nswaybg_command -\n'); (d/'shell.qml').write_text((sources / "Shell.qml").read_text());
 e={'PATH':'/usr/bin:/bin','LANG':'C.UTF-8','HOME':t,'XDG_RUNTIME_DIR':t,'XDG_CONFIG_HOME':t,'XDG_DATA_HOME':t,'XDG_STATE_HOME':t,'XDG_CACHE_HOME':t,'LD_LIBRARY_PATH':str(args.scenefx.resolve().parent),'WLR_BACKENDS':'headless','WLR_HEADLESS_OUTPUTS':'1','WLR_RENDERER_ALLOW_SOFTWARE':'1','WLR_RENDERER_FORCE_SOFTWARE':'1','EGL_PLATFORM':'surfaceless','LIBGL_ALWAYS_SOFTWARE':'1','WLR_NO_HARDWARE_CURSORS':'1','DBUS_SESSION_BUS_ADDRESS':'unix:path='+t+'/unavailable-session-bus'}
 flags=shlex.split(subprocess.check_output(['pkg-config','--cflags','--libs','Qt6Gui','Qt6Quick','Qt6Qml','wayland-client'],text=True))
 subprocess.run([str(pathlib.Path(subprocess.check_output(['pkg-config','--variable=libexecdir','Qt6Core'],text=True).strip())/'moc'),str(q/'Witness.cpp'),'-o',str(q/'Witness.moc')],check=True)
 subprocess.run(['g++','-shared','-fPIC','-std=c++17',str(q/'Witness.cpp'),'-o',str(q/'libwitness.so'),*flags,'-I'+str(args.qt_headers.resolve())],check=True)
 cf=shlex.split(subprocess.check_output(['pkg-config','--cflags','--libs','wayland-server','pixman-1'],text=True))
 subprocess.run(['cc','-shared','-fPIC',str(d/'cust.c'),'-o',str(d/'cust.so'),*cf,'-ldl','-I'+str(args.custody_source.resolve()/'include'),'-I'+str(args.wlr_headers.resolve()),'-I'+str(args.protocol_headers.resolve()),str(inputs['custody_c'].resolve()),str(args.wlroots.resolve())],check=True)
 us,they=socket.socketpair(socket.AF_UNIX,socket.SOCK_SEQPACKET); us.settimeout(3)
 env_comp=dict(e,LD_PRELOAD=str(d/'cust.so'),PA_PRIVATE_REGISTRATION_FD=str(they.fileno()));
 if args.arm:env_comp['PA_PRIVATE_LAUNCH_GATE']='1'
 with (d/'comp.log').open('w') as log:
  p=subprocess.Popen([sway,'-d','-c',cfg],env=env_comp,cwd=t,stdout=log,stderr=log,pass_fds=(they.fileno(),),start_new_session=True)
  they.close()
  try:
   for _ in range(100):
    wl=[a for a in d.glob('wayland-*') if a.is_socket()]; ipc=[a for a in d.glob('sway-ipc.*.sock') if a.is_socket()]
    if len(wl)==len(ipc)==1 or p.poll()!=None:break
    time.sleep(.08)
   assert p.poll() is None and len(wl)==len(ipc)==1 and oct(d.stat().st_mode & 0o777)=='0o700'
   pc=pathlib.Path('/proc')/str(p.pid)
   assert (pc/'exe').resolve()==sway and (pc/'cwd').resolve()==d and (pc/'cmdline').read_bytes().split(b'\0')[:4]==[os.fsencode(sway),b'-d',b'-c',os.fsencode(cfg)]
   for path in (wl[0],ipc[0]):
    assert path.parent==d and path.lstat().st_uid==os.getuid() and stat.S_ISSOCK(path.lstat().st_mode)
    with socket.socket(socket.AF_UNIX) as probe:
     probe.connect(str(path)); assert struct.unpack('3i',probe.getsockopt(socket.SOL_SOCKET,socket.SO_PEERCRED,12))[:2]==(p.pid,os.getuid())
   def rr(op):
    us.send(op.encode()); code,=struct.unpack('=I',us.recv(4)); print(op,code,flush=True); return code
   if 'PA_PRIVATE_LAUNCH_GATE' not in env_comp:
    assert rr('launch')==7
    assert 'PROJECTOR_FIXED_CHILD' not in (d/'comp.log').read_text()
    print('default off: no actor born',flush=True)
    raise SystemExit(0)
   assert rr('launch')==10 # unsafe config mode rejected
   (d/'shell.qml').chmod(0o400)
   assert rr('launch')==9 and rr('launch')==8
   for _ in range(180):
    log.flush(); evidence=(d/'comp.log').read_text()
    if 'PROJECTOR_REAL_QWINDOW' in evidence or 'AssertionError' in evidence or p.poll() is not None:break
    time.sleep(.08)
   assert 'A2_NATIVE_LEASE_ACCEPTED' in evidence and 'PROJECTOR_ACTOR_SIDECHANNEL_ACCEPTED' in evidence,evidence[-6500:]
   import re
   proof=re.search(r'PROJECTOR_FIXED_CHILD PID=(\d+) PPID=(\d+)',evidence); assert proof
   aid,ppid=map(int,proof.groups()); assert ppid==p.pid
   childinfo=pathlib.Path('/proc')/str(aid)
   assert (childinfo/'exe').resolve()==pathlib.Path('/usr/bin/quickshell')
   assert (childinfo/'cwd').resolve()==d
   evidence_env=(childinfo/'environ').read_bytes().split(b'\0')
   assert b'WAYLAND_SOCKET=3' in evidence_env and b'PA_PROJECTOR_NATIVE_REGISTRATION=4' in evidence_env
   assert all(not item.startswith((b'DISPLAY=',b'WAYLAND_DISPLAY=',b'SWAYSOCK=',b'LD_PRELOAD=')) for item in evidence_env)
   assert (childinfo/'stat').read_text().split(') ',1)[1].split()[1]==str(p.pid)
   print('verified fixed actor child and scrubbed inherited path',flush=True)
   for line in evidence.splitlines():
    if any(x in line for x in ('PROJECTOR_REAL_QWINDOW','get_layer_surface','ERROR','WARN','not installed','could not','loading configuration')):print(line)
   found=re.search(r'PROJECTOR_REAL_QWINDOW (\d+) (\d+)',evidence); assert found and found.group(1)!=found.group(2),evidence[-6500:]
   for id,i in zip(found.groups(),('pa-qualification-projector','pa-qualification-projector-sibling')):
    assert re.search(r'get_layer_surface\([^\n]*wl_surface[@#]'+id+r'[, ]+[^\n]*"'+i+'"',evidence),(id,i)
   assert 'A2_NATIVE_LEASE_ACCEPTED' in evidence
   def rr(op):
    us.send(op.encode()); code,=struct.unpack('=I',us.recv(4)); print(op,code,flush=True); return code
   a,b=map(int,found.groups())
   publicdir=d/'plain';publicdir.mkdir()
   (publicdir/'shell.qml').write_text('import QtQuick\nimport Quickshell\nimport Quickshell.Wayland\nShellRoot { PanelWindow { visible:true; implicitWidth:100; implicitHeight:70; anchors { left:true; bottom:true }\n WlrLayershell.layer: WlrLayer.Overlay; WlrLayershell.namespace: "pa-public-negative" } }')
   qe=dict(e,WAYLAND_DISPLAY=wl[0].name,QT_QPA_PLATFORM='wayland',QT_QUICK_BACKEND='software')
   pub=subprocess.Popen(['/usr/bin/quickshell','-p',str(publicdir)],env=qe,stdout=log,stderr=log,cwd=t)
   try:
    for _ in range(20):
     if rr('public')==3:break
     time.sleep(.08)
    else: raise AssertionError((d/'comp.log').read_text()[-5500:])
   finally:
    pub.terminate()
    try:pub.wait(timeout=3)
    except subprocess.TimeoutExpired:pub.kill();pub.wait()
   for _ in range(120):
    if 'PROJECTOR_REMAP' in (d/'comp.log').read_text():break
    time.sleep(.08)
   else:raise AssertionError('remap not reached')
   for _ in range(40):
    remap=(d/'comp.log').read_text()
    if remap.count('get_layer_surface(')>=3:break
    time.sleep(.05)
   else:raise AssertionError('new role not observed after remap')
   assert rr('stale')==5
   observed=(d/'comp.log').read_text()
   assert 'ACTUAL_PROJECTOR_CLOSED_MAPPED true false' in observed
   assert 'ACTUAL_PROJECTOR_CLOSED_EPOCH_STALE' in observed
   assert 'ACTUAL_PROJECTOR_REOPENED_NEW_EPOCH' in observed
   print('verified actual Projector close revokes old open epoch without unmap; reopened same root gets new epoch',flush=True)
   for _ in range(22):
    if 'PROJECTOR_ACTOR_OLD_LEASE_REFUSED' in (d/'comp.log').read_text():break
    time.sleep(.07)
   else:raise AssertionError('real Qt actor failed to observe stale sideband reply')
   print('PASS native production ProjectorW actor mount; typed logical close and stale-open epoch; no input/motion', flush=True)
  finally:
   if 'actor' in locals() and actor.poll() is None:
    actor.terminate()
    try:actor.wait(timeout=3)
    except subprocess.TimeoutExpired:actor.kill();actor.wait()
   if p.poll() is None:
    os.killpg(p.pid,15)
    try:p.wait(timeout=3)
    except subprocess.TimeoutExpired:p.kill();p.wait()
