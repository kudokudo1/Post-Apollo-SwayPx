#!/usr/bin/env python3
"""Real XDG Social + Vesktop native pairing through production SwayPX.

Only CI's private cursor test-adapter is instrumented; the source of
production native seatop move/resize and Stage Director group is UNMODIFIED.
"""
from __future__ import annotations
import json
import os
import signal
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
import ci_social_production_fixture as b


def command(swaymsg,ipc,env,action,success=True):
    # A deliberately refused Sway command may set swaymsg's exit code to
    # nonzero. Parse its raw JSON reply instead of treating that as a
    # transport failure before checking our expected-denial assertion.
    p=subprocess.run([str(swaymsg),"-s",str(ipc),"-r",action],
                     capture_output=True,text=True,timeout=12,env=env)
    try:
        result=json.loads(p.stdout)
    except json.JSONDecodeError as exc:
        raise RuntimeError("SD_SOCIAL_PRODUCTION_COMMAND_REPLY_INVALID "
                           + p.stderr[-600:]) from exc
    passed=isinstance(result,list) and len(result)==1 and isinstance(
        result[0],dict) and result[0].get("success") is True
    if passed is not success:
        raise RuntimeError("SD_SOCIAL_PRODUCTION_COMMAND_UNEXPECTED "
                           f"expect={success} action={action} result={result}")
    return passed


def gesture(swaymsg,ipc,env,leader_id,leader_app,proc,kind,dx,dy,during=None):
    c=f'[con_id="{leader_id}"]'
    command(swaymsg,ipc,env,f"{c} focus")
    node=b.select(b.read_tree(swaymsg,ipc,env),leader_app,proc.pid)
    if node is None or node["id"]!=leader_id:
        raise RuntimeError("SD_SOCIAL_PRODUCTION_WRONG_LEADER")
    rect=node["rect"]
    command(swaymsg,ipc,env,
            f'seat - cursor set {rect["x"]+45} {rect["y"]+135}')
    command(swaymsg,ipc,env,f"{c} focus")
    command(swaymsg,ipc,env,"seat - cursor ci-social-start-"+kind+" 1")
    try:
        command(swaymsg,ipc,env,f"seat - cursor ci-social-step {dx} {dy}")
        if during is not None:
            during()  # Assert actual pixels while the pointer is still held.
    finally:
        command(swaymsg,ipc,env,"seat - cursor ci-social-end 1")


def capture_header(grim,path,env,outer,slot,samples,reserve):
    """Witness occupancy, not an assumed absolute color at the top edge.

    Keep every existing fixed-color assertion. For v2 independently
    identify the host rail and guest interior in this same screenshot,
    then compare the exposed header with the exposed rail at the same y.
    No retries, no changes to the existing pixel tolerance or capture
    timing. A matching black/guest/other reference is not sufficient.
    """
    if not reserve:
        return b.capture(grim,path,env,samples)
    x,y,w,h=outer
    gx,gy,gw,gh=slot
    b.capture(grim,path,env,samples+[
        ("host_rail_reference",(x+25,y+140),b.HOST_COLOR),
        ("guest_interior_reference",(gx+170,gy+140),b.GUEST_COLOR),
    ])
    pixels=path.read_bytes()
    def distance(a,b):
        return max(abs(i-j) for i,j in zip(a,b))
    for dy in (14,28,42):
        reference=b.ppm_pixel(pixels,x+25,y+dy)
        host_distance=distance(reference,b.HOST_COLOR)
        if any(distance(reference,color)<=host_distance+50
               for color in (b.GUEST_COLOR,b.OTHER_COLOR,(0,0,0))):
            raise RuntimeError("SD_SOCIAL_HEADER_REFERENCE_NOT_HOST "
                               f"dy={dy} reference={reference}")
        for dx in (220,440,660):
            actual=b.ppm_pixel(pixels,x+dx,y+dy)
            if distance(actual,reference)>8:
                raise RuntimeError("SD_SOCIAL_HEADER_OCCUPANCY_MISMATCH "
                                   f"at={x+dx},{y+dy} actual={actual} "
                                   f"same_row_host={reference}")
    print("SD_SOCIAL_HEADER_OCCUPANCY PASS samples=9 same_frame=1 "
          "host_and_guest_reference=PASS",flush=True)


def main():
    if (os.environ.get("STAGE_DIRECTOR_CI_SOCIAL_NATIVE_MOVE")!="1" or
            os.environ.get("STAGE_DIRECTOR_CI_SOCIAL_REAL_PAIR")!="1" or
            os.environ.get("GITHUB_ACTIONS")!="true"):
        raise RuntimeError("BLOCKED_SD_SOCIAL_PRODUCTION_TEST_NOT_CI")
    mode=os.environ.get("SD_SOCIAL_HEADER_TEST_MODE", "v1")
    if mode not in ("v1", "v2"):
        raise RuntimeError("INVALID_SOCIAL_HEADER_TEST_MODE")
    reserve=56 if mode=="v2" else 0
    def guest_from_chassis(rect):
        x,y,w,h=b.guest_from_chassis(rect)
        return x,y+reserve,w,h-reserve
    def pair_command(h,g):
        return (f"stage_director_social pair_v2 {h} {g} 110 1 56"
                if reserve else f"stage_director_social pair {h} {g} 110 1")
    sway,swaymsg,foot,grim,mesa=b.guard()
    runtime=Path(tempfile.mkdtemp(prefix="social-production-native-",
                                  dir=os.environ["RUNNER_TEMP"]))
    runtime.chmod(0o700)
    env=dict(os.environ)
    env.update({
        "XDG_RUNTIME_DIR":str(runtime),"XDG_SESSION_TYPE":"wayland",
        "WLR_BACKENDS":"headless","WLR_HEADLESS_OUTPUTS":"1",
        "WLR_LIBINPUT_NO_DEVICES":"1","WLR_RENDERER_FORCE_SOFTWARE":"1",
        "WLR_RENDERER_ALLOW_SOFTWARE":"1","LIBGL_ALWAYS_SOFTWARE":"1",
        "EGL_PLATFORM":"surfaceless",
        "__EGL_VENDOR_LIBRARY_FILENAMES":str(
            mesa/"share/glvnd/egl_vendor.d/50_mesa.json"),
        "LIBGL_DRIVERS_PATH":str(mesa/"lib/dri"),
        "LD_LIBRARY_PATH":str(mesa/"lib")+(
            ":"+env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else ""),
    })
    for name in ("WAYLAND_DISPLAY","WAYLAND_SOCKET","DISPLAY","SWAYSOCK",
                 "WLR_RENDERER","WLR_RENDER_DRM_DEVICE"):
        env.pop(name,None)
    config=runtime/"sway.conf"
    config.write_text(
        "font pango:monospace 10\n"
        "output * bg #000000 solid_color\n"
        "output * resolution 1920x1080\n"
        "focus_follows_mouse no\n"
        'for_window [app_id="sd-ci-social-host"] floating enable, border none\n'
        'for_window [app_id="dev.vencord.Vesktop"] floating enable, border none\n'
        'for_window [app_id="vesktop"] floating enable, border none\n'
        'for_window [app_id="sd-ci-social-unrelated"] floating enable, border none\n',
        encoding="utf-8")
    actors=[]
    compositor=None
    log=(runtime/"sway.log").open("wb")
    try:
        compositor=subprocess.Popen([str(sway),"-d","-c",str(config)],
            stdout=log,stderr=subprocess.STDOUT,env=env)
        ipc=display=None
        # A bound socket is not proof that the event loop is serving IPC:
        # output creation and cursor theme loading can still be in progress.
        # Keep the original startup budget (160 * 70ms); retry only this
        # read-only readiness probe, before launching any test actors.
        deadline=time.monotonic()+160*0.07
        last_probe="private sockets not bound"
        while time.monotonic()<deadline:
            if compositor.poll() is not None:
                raise RuntimeError("SD_SOCIAL_PRODUCTION_SWAY_EXITED "
                                   f"code={compositor.returncode}")
            sockets=[q for q in runtime.glob("wayland-*") if q.is_socket()]
            ipcs=[q for q in runtime.glob("sway-ipc.*.sock") if q.is_socket()]
            if len(sockets)==1 and len(ipcs)==1:
                remaining=deadline-time.monotonic()
                if remaining<=0:
                    break
                try:
                    probe=subprocess.run(
                        [str(swaymsg),"-s",str(ipcs[0]),"-r","-t","get_tree"],
                        env=env,capture_output=True,text=True,
                        timeout=min(1.0,remaining),check=False)
                except subprocess.TimeoutExpired:
                    last_probe="startup get_tree timed out"
                else:
                    if probe.returncode==0:
                        tree=json.loads(probe.stdout)
                        if not isinstance(tree,dict) or tree.get("type")!="root":
                            raise RuntimeError("SD_SOCIAL_PRODUCTION_INVALID_STARTUP_TREE")
                        outputs=[n for n in b.walk(tree)
                                 if n.get("type")=="output"
                                 and n.get("name")=="HEADLESS-1"]
                        if (len(outputs)==1
                                and outputs[0].get("rect",{}).get("width")==1920
                                and outputs[0].get("rect",{}).get("height")==1080
                                and any(n.get("type")=="workspace" for n in b.walk(outputs[0]))):
                            display,ipc=sockets[0],ipcs[0]
                            break
                        last_probe="headless output/workspace not ready"
                    else:
                        last_probe=probe.stderr[-600:]
            time.sleep(min(0.07,max(0.0,deadline-time.monotonic())))
        if not display or not ipc:
            raise RuntimeError("SD_SOCIAL_PRODUCTION_IPC_NOT_READY "+last_probe)
        print("SD_SOCIAL_PRODUCTION_READY mode="+mode+
              " private_output=1920x1080 ipc_tree=PASS",flush=True)
        env["WAYLAND_DISPLAY"]=display.name
        host_id="sd-ci-social-host";guest_id="dev.vencord.Vesktop";other_id="sd-ci-social-unrelated"
        host=b.foot_process(foot,host_id,"QS_SOCIAL_MENU",
                            b.HOST_COLOR,runtime,env)
        guest=b.foot_process(foot,guest_id,"VESKTOP MAIN",
                             b.GUEST_COLOR,runtime,env)
        unrelated=b.foot_process(foot,other_id,"UNRELATED",
                                 b.OTHER_COLOR,runtime,env)
        actors=[host,guest,unrelated]
        ids={}
        for app,proc in ((host_id,host),(guest_id,guest),
                         (other_id,unrelated)):
            n=b.wait_for(swaymsg,ipc,env,app,proc.pid)
            ids[app]=n["id"]
        hc,gc,uc=ids[host_id],ids[guest_id],ids[other_id]
        outer=(120,110,1000,700)
        slot=guest_from_chassis(outer)
        other=(1520,660,310,240)
        for app,rect in ((host_id,outer),(guest_id,slot),(other_id,other)):
            b.locate(swaymsg,ipc,env,ids[app],rect)
        for app,proc,rect in ((host_id,host,outer),(guest_id,guest,slot),
                              (other_id,unrelated,other)):
            b.wait_for(swaymsg,ipc,env,app,proc.pid,rect)

        if reserve:
            # Independent unpaired baseline: explicitly focus the exact
            # guest first, since unpaired stack order is not yet owned by
            # native grouping. Do not focus/raise again after pair admission.
            command(swaymsg,ipc,env,f'[con_id="{gc}"] focus')
            b.wait_for(swaymsg,ipc,env,host_id,host.pid,outer)
            b.wait_for(swaymsg,ipc,env,guest_id,guest.pid,slot)
            capture_header(grim,runtime/"header-unpaired-baseline.ppm",env,
                           outer,slot,[],reserve)
            print("SD_SOCIAL_HEADER_FLAT_ACTOR_BASELINE PASS",flush=True)
        command(swaymsg,ipc,env,"stage_director_social status",False)
        command(swaymsg,ipc,env,"stage_director_social supports header-v2")
        command(swaymsg,ipc,env,"stage_director_social status",False)
        command(swaymsg,ipc,env,"stage_director_social supports unknown",False)
        command(swaymsg,ipc,env,pair_command(hc,uc),False)
        for invalid in (0,55,57,999):
            command(swaymsg,ipc,env,
                    f"stage_director_social pair_v2 {hc} {gc} 110 1 {invalid}",False)
        wrong_version=(f"stage_director_social pair {hc} {gc} 110 1"
                       if reserve else f"stage_director_social pair_v2 {hc} {gc} 110 1 56")
        command(swaymsg,ipc,env,wrong_version,False)
        command(swaymsg,ipc,env,"stage_director_social status",False)
        command(swaymsg,ipc,env,pair_command(hc,gc))
        command(swaymsg,ipc,env,"stage_director_social status")
        command(swaymsg,ipc,env,wrong_version,False)
        command(swaymsg,ipc,env,"stage_director_social status")
        if reserve:
            capture_header(grim,runtime/"header-admission.ppm",env,
                           outer,slot,[],reserve)
        print("SD_SOCIAL_PRODUCTION_NATIVE_PAIR accepted=1 "
              "exact_mapped_XDG=1 distinct_clients=1",flush=True)

        # The previous test only sampled the FINAL settled frame, which
        # cannot distinguish a trailing follower animation from native motion.
        # Deliberately enable slow scene animations, then inspect the new-only
        # leading-edge pixels with the button still down. Both pair members
        # must render at their shared committed geometry during the gesture.
        command(swaymsg,ipc,env,"animation_duration_ms 3000")
        old_guest_right=slot[0]+slot[2]
        moved_outer=(outer[0]+160,outer[1]+20,*outer[2:])
        moved_slot=guest_from_chassis(moved_outer)
        def during_host_move():
            b.wait_for(swaymsg,ipc,env,host_id,host.pid,moved_outer)
            b.wait_for(swaymsg,ipc,env,guest_id,guest.pid,moved_slot)
            capture_header(grim,runtime/"host-move-in-flight.ppm",env,moved_outer,moved_slot,[
                ("moving_rail",(moved_outer[0]+25,moved_outer[1]+140),b.HOST_COLOR),
                ("no_guest_move_trail",(old_guest_right+90,moved_slot[1]+140),b.GUEST_COLOR),
            ],reserve)
            command(swaymsg,ipc,env,"stage_director_social status")
        gesture(swaymsg,ipc,env,hc,host_id,host,"move",160,20,
                during=during_host_move)
        command(swaymsg,ipc,env,"animation_duration_ms 0")
        outer=moved_outer
        slot=moved_slot
        b.wait_for(swaymsg,ipc,env,host_id,host.pid,outer)
        b.wait_for(swaymsg,ipc,env,guest_id,guest.pid,slot)
        b.wait_for(swaymsg,ipc,env,other_id,unrelated.pid,other)
        b.capture(grim,runtime/"host-move.ppm",env,[
            ("rail",(outer[0]+25,outer[1]+140),b.HOST_COLOR),
            ("guest",(slot[0]+170,slot[1]+140),b.GUEST_COLOR),
            ("unrelated",(other[0]+130,other[1]+110),b.OTHER_COLOR),
            ("background",(25,25),(0,0,0)),
        ])
        print("SD_SOCIAL_PRODUCTION_NATIVE_HOST_MOVE "
              "geometry=PASS pixels=PASS in_motion_no_trail=PASS",flush=True)

        gesture(swaymsg,ipc,env,gc,guest_id,guest,"move",-15,12)
        outer=(outer[0]-15,outer[1]+12,*outer[2:])
        slot=guest_from_chassis(outer)
        b.wait_for(swaymsg,ipc,env,host_id,host.pid,outer)
        b.wait_for(swaymsg,ipc,env,guest_id,guest.pid,slot)
        print("SD_SOCIAL_PRODUCTION_NATIVE_GUEST_MOVE geometry=PASS",
              flush=True)

        command(swaymsg,ipc,env,"animation_duration_ms 3000")
        old_guest_right=slot[0]+slot[2]
        resized_outer=(outer[0],outer[1],outer[2]+160,outer[3]+80)
        resized_slot=guest_from_chassis(resized_outer)
        def during_host_resize():
            b.wait_for(swaymsg,ipc,env,host_id,host.pid,resized_outer)
            b.wait_for(swaymsg,ipc,env,guest_id,guest.pid,resized_slot)
            capture_header(grim,runtime/"host-resize-in-flight.ppm",env,resized_outer,resized_slot,[
                ("resizing_rail",(resized_outer[0]+25,resized_outer[1]+140),b.HOST_COLOR),
                ("no_guest_resize_trail",(old_guest_right+90,resized_slot[1]+140),b.GUEST_COLOR),
            ],reserve)
            command(swaymsg,ipc,env,"stage_director_social status")
        gesture(swaymsg,ipc,env,hc,host_id,host,"resize",160,80,
                during=during_host_resize)
        command(swaymsg,ipc,env,"animation_duration_ms 0")
        outer=resized_outer
        slot=resized_slot
        b.wait_for(swaymsg,ipc,env,host_id,host.pid,outer)
        b.wait_for(swaymsg,ipc,env,guest_id,guest.pid,slot)
        b.capture(grim,runtime/"host-resize.ppm",env,[
            ("rail",(outer[0]+25,outer[1]+140),b.HOST_COLOR),
            ("guest",(slot[0]+170,slot[1]+140),b.GUEST_COLOR),
            ("unrelated",(other[0]+130,other[1]+110),b.OTHER_COLOR),
            ("background",(25,25),(0,0,0)),
        ])
        print("SD_SOCIAL_PRODUCTION_NATIVE_HOST_RESIZE "
              "geometry=PASS pixels=PASS in_motion_no_trail=PASS",flush=True)

        gesture(swaymsg,ipc,env,gc,guest_id,guest,"resize",-20,-15)
        outer=(outer[0],outer[1],outer[2]-20,outer[3]-15)
        slot=guest_from_chassis(outer)
        b.wait_for(swaymsg,ipc,env,host_id,host.pid,outer)
        b.wait_for(swaymsg,ipc,env,guest_id,guest.pid,slot)
        b.wait_for(swaymsg,ipc,env,other_id,unrelated.pid,other)
        print("SD_SOCIAL_PRODUCTION_NATIVE_GUEST_RESIZE geometry=PASS",
              flush=True)

        # Reproduce an Electron-style slow renderer instead of relying on
        # Foot's resize-delay-ms=0. Freeze this test-owned guest process only
        # while the native Social host leads a resize. Its old XDG content
        # must cover the newly exposed guest area, not reveal desktop pixels.
        # A 160px expansion makes the old/new boundary unambiguous.
        delayed_outer=(outer[0],outer[1],outer[2]+160,outer[3]+80)
        delayed_slot=guest_from_chassis(delayed_outer)
        old_right=slot[0]+slot[2]
        guest.send_signal(signal.SIGSTOP)
        try:
            def during_delayed_resize():
                b.wait_for(swaymsg,ipc,env,host_id,host.pid,delayed_outer)
                b.wait_for(swaymsg,ipc,env,guest_id,guest.pid,delayed_slot)
                capture_header(grim,runtime/"slow-guest-resize-in-flight.ppm",env,delayed_outer,delayed_slot,[
                    ("slow_guest_new_edge",(old_right+80,slot[1]+180),b.GUEST_COLOR),
                    ("slow_guest_old_area",(slot[0]+220,slot[1]+180),b.GUEST_COLOR),
                    ("slow_guest_other_unchanged",(other[0]+125,other[1]+110),b.OTHER_COLOR),
                ],reserve)
                command(swaymsg,ipc,env,"stage_director_social status")
            gesture(swaymsg,ipc,env,hc,host_id,host,"resize",160,80,
                    during=during_delayed_resize)
        finally:
            # Always release the test-owned process, including assertion
            # failures, so the isolated compositor can shut down cleanly.
            if guest.poll() is None:
                guest.send_signal(signal.SIGCONT)
        outer=delayed_outer
        slot=delayed_slot
        b.wait_for(swaymsg,ipc,env,guest_id,guest.pid,slot)
        print("SD_SOCIAL_PRODUCTION_NATIVE_DELAYED_RESIZE "
              "old_guest_frame_fills_new_edge=PASS recovery=PASS",flush=True)

        command(swaymsg,ipc,env,"stage_director_social clear")
        command(swaymsg,ipc,env,"stage_director_social status",False)
        gesture(swaymsg,ipc,env,hc,host_id,host,"move",20,5)
        outer=(outer[0]+20,outer[1]+5,*outer[2:])
        b.wait_for(swaymsg,ipc,env,host_id,host.pid,outer)
        b.wait_for(swaymsg,ipc,env,guest_id,guest.pid,slot)
        print("SD_SOCIAL_PRODUCTION_NATIVE_CLEAR "
              "reverts_to_independent_geometry=PASS",flush=True)

        # A gone XDG member loses identity; new same-app-ID process does
        # not inherit the pairing and cannot pass 'status'.
        b.quiet_stop(guest)
        b.wait_for(swaymsg,ipc,env,guest_id,guest.pid,present=False)
        replacement_id="vesktop"  # Retain support for the original lowercase native ID.
        replacement=b.foot_process(foot,replacement_id,"REPLACEMENT MAIN",
                                   b.GUEST_COLOR,runtime,env)
        actors.append(replacement)
        new=b.wait_for(swaymsg,ipc,env,replacement_id,replacement.pid)
        if new["id"]==gc:
            raise RuntimeError("SD_SOCIAL_PRODUCTION_STALE_ID_REUSED")
        command(swaymsg,ipc,env,"stage_director_social status",False)
        command(swaymsg,ipc,env,
                pair_command(hc,gc),False)
        b.locate(swaymsg,ipc,env,new["id"],guest_from_chassis(outer))
        b.wait_for(swaymsg,ipc,env,replacement_id,replacement.pid,
                   guest_from_chassis(outer))
        command(swaymsg,ipc,env,
                pair_command(hc,new["id"]))
        # The pair IPC may succeed before the new mapped XDG guest's
        # current workspace catches up with its pending state. Verify the
        # same admitted pair becomes current, without retrying admission.
        for attempt in range(40):
            try:
                command(swaymsg,ipc,env,"stage_director_social status")
                break
            except RuntimeError as exc:
                if ("SD_SOCIAL_PRODUCTION_COMMAND_UNEXPECTED expect=True "
                        "action=stage_director_social status" not in str(exc)):
                    raise
                if attempt == 39 or replacement.poll() is not None:
                    raise
                time.sleep(0.07)
        print("SD_SOCIAL_PRODUCTION_NATIVE_REPLACEMENT "
              "old_id=DENIED new_exact_pair=PASS",flush=True)
        if not reserve:
            # An owned V1 receipt is the only safe legacy release authority.
            command(swaymsg,ipc,env,"stage_director_social supports legacy-owner-v1")
            ta,tb,tc="c"*32,"d"*32,"e"*32
            def owned_legacy(op,token,version=1,top=None,g=new["id"],ok=True):
                top=(0 if version==1 else 56) if top is None else top
                command(swaymsg,ipc,env,
                        f"stage_director_social {op}_owned_v{version} {hc} {g} 110 1 {top} {token}",ok)
            # Unowned legacy cannot be claimed implicitly, even with same IDs.
            owned_legacy("pair",ta,ok=False)
            owned_legacy("clear",ta,ok=False)
            command(swaymsg,ipc,env,"stage_director_social status")
            # Fixture-only setup, not the future application's handoff.
            command(swaymsg,ipc,env,"stage_director_social clear")
            owned_legacy("pair",ta,top=56,ok=False)
            owned_legacy("pair",ta)
            owned_legacy("status",ta)
            owned_legacy("pair",ta)
            owned_legacy("status",ta,version=2,ok=False)
            owned_legacy("clear",ta,version=2,ok=False)
            owned_legacy("clear",ta,g=gc,ok=False)
            owned_legacy("clear",tb,ok=False)
            owned_legacy("pair",tb,ok=False)
            owned_legacy("status",ta)
            # Actual V1 -> V2 -> V1 geometry on the same native actors.
            owned_legacy("clear",ta)
            command(swaymsg,ipc,env,"stage_director_social status",False)
            hx,hy,hw,hh=outer
            v2slot=(hx+111,hy+57,hw-112,hh-58)
            b.locate(swaymsg,ipc,env,new["id"],v2slot)
            b.wait_for(swaymsg,ipc,env,replacement_id,replacement.pid,v2slot)
            owned_legacy("pair",tb,version=2)
            owned_legacy("status",tb,version=2)
            owned_legacy("clear",ta,ok=False)
            owned_legacy("status",tb,version=2)
            owned_legacy("clear",tb,version=2)
            command(swaymsg,ipc,env,"stage_director_social status",False)
            legacy_slot=guest_from_chassis(outer)
            b.locate(swaymsg,ipc,env,new["id"],legacy_slot)
            b.wait_for(swaymsg,ipc,env,replacement_id,replacement.pid,legacy_slot)
            owned_legacy("pair",tc)
            owned_legacy("status",tc)
            owned_legacy("clear",ta,ok=False)
            owned_legacy("clear",tb,version=2,ok=False)
            owned_legacy("status",tc)
            owned_legacy("clear",tc)
            command(swaymsg,ipc,env,"stage_director_social status",False)
            print("SD_SOCIAL_OWNED_LEGACY_HANDOFF PASS v1_v2_v1=PASS "
                  "wrong_token=DENIED wrong_protocol=DENIED unowned_claim=DENIED",flush=True)
        if reserve:
            # Verify exact owner correlation against the real compositor,
            # after the existing v2 native lifecycle has already passed.
            command(swaymsg,ipc,env,"stage_director_social supports header-owner-v2")
            token_a="a"*32
            token_b="b"*32
            def owned(op,token,h=hc,g=new["id"],rail=110,inset=1,top=56,ok=True):
                command(swaymsg,ipc,env,
                        f"stage_director_social {op}_owned_v2 {h} {g} {rail} {inset} {top} {token}",ok)
            owned("status",token_a,ok=False)
            owned("clear",token_a,ok=False)
            owned("pair",token_a,ok=False)  # Unowned current pair cannot be displaced.
            command(swaymsg,ipc,env,"stage_director_social status")
            command(swaymsg,ipc,env,"stage_director_social clear")
            owned("pair","a"*31,ok=False)
            owned("pair","A"*32,ok=False)
            owned("pair",token_a)
            owned("status",token_a)
            owned("pair",token_a)  # exact idempotence
            for mutation in (dict(g=gc),dict(h=uc),dict(rail=111),
                             dict(inset=2),dict(top=55)):
                owned("status",token_a,ok=False,**mutation)
                owned("clear",token_a,ok=False,**mutation)
            owned("status",token_b,ok=False)
            owned("clear",token_b,ok=False)
            owned("pair",token_b,ok=False)
            owned("status",token_a)
            owned("clear",token_a)
            owned("status",token_a,ok=False)
            owned("pair",token_b)
            owned("status",token_a,ok=False)
            owned("clear",token_a,ok=False)
            owned("status",token_b)
            # Legacy explicit clear remains a privileged override; the old
            # receipt must fail, even after re-pairing the same window IDs.
            command(swaymsg,ipc,env,"stage_director_social clear")
            command(swaymsg,ipc,env,pair_command(hc,new["id"]))
            owned("status",token_b,ok=False)
            owned("clear",token_b,ok=False)
            command(swaymsg,ipc,env,"stage_director_social status")
            print("SD_SOCIAL_OWNER_CORRELATION PASS stale_token=DENIED "
                  "wrong_key=DENIED conditional_clear=PASS legacy_override=PASS",flush=True)
        log.flush()
        output_log=(runtime/"sway.log").read_text(
            encoding="utf-8",errors="replace")
        if output_log.count("[stage-director][social-native] paired") < 2:
            raise RuntimeError("SD_SOCIAL_PRODUCTION_MISSING_NATIVE_PAIR_LOG")
        print("SD_SOCIAL_PRODUCTION_NATIVE final=PASS "
              "actual_production_seatops=1 bi_directional_move_resize=1 "
              "real_XDG_pixels=PASS replacement_rejected=1 "
              f"header_mode={mode} reserve={reserve} "
              "physical_mouse=NOT_TESTED live_desktop=UNCHANGED",
              flush=True)
    except Exception:
        log.flush()
        # Retain actual failed witness, not just its first mismatching pixel.
        # Only CI-owned synthetic terminal screenshots and compositor log.
        evidence=Path(os.environ["RUNNER_TEMP"])/("sd-social-native-evidence-"+mode)
        evidence.mkdir(mode=0o700,exist_ok=True)
        for artifact in runtime.glob("*.ppm"):
            if artifact.is_file() and not artifact.is_symlink():
                shutil.copyfile(artifact,evidence/artifact.name)
        shutil.copyfile(runtime/"sway.log",evidence/"sway.log")
        try:
            print((runtime/"sway.log").read_text(
                encoding="utf-8",errors="replace")[-8500:],file=sys.stderr)
        except OSError:
            pass
        raise
    finally:
        for proc in reversed(actors):
            b.quiet_stop(proc)
        if compositor is not None:
            b.quiet_stop(compositor)
        log.close()
        shutil.rmtree(runtime,ignore_errors=True)


if __name__=="__main__":
    main()
