"""Exact actual native synthetic pad witness. Only a private fixture socket."""
import argparse,json,socket,struct
from pathlib import Path
H=struct.Struct("=6sII");MAGIC=b"i3-ipc";INPUTS=100;PROFILE=102;ACTION=(1<<31)|22
p=argparse.ArgumentParser();p.add_argument("socket");p.add_argument("--disarm",action="store_true");args=p.parse_args()
path=Path(args.socket).resolve()
if not str(path).startswith("/tmp/pa-pad-synthetic.") or not path.name.startswith("sway-ipc.") or not path.is_socket():
    raise SystemExit("Private pad fixture socket required")
def conn():
    s=socket.socket(socket.AF_UNIX,socket.SOCK_STREAM);s.settimeout(6);s.connect(str(path));return s
def send(s,k,v=None):
    raw=b"" if v is None else json.dumps(v,separators=(",",":")).encode();s.sendall(H.pack(MAGIC,len(raw),k)+raw)
def exact(s,n):
    data=bytearray()
    while len(data)<n:
        b=s.recv(n-len(data))
        if not b:raise EOFError()
        data.extend(b)
    return data
def read(s):
    magic,n,k=H.unpack(exact(s,H.size));assert magic==MAGIC and n<2**21
    return k,json.loads(exact(s,n))
with conn() as s,conn() as peer:
    send(s,INPUTS);d=read(s)[1]
    assert len(d)==1 and d[0]["identifier"]=="0:0:PA_Synthetic_Pad"
    meta=d[0]["post_apollo_pad_controls"];assert meta["groups"]==[{"id":0,"modes":2,"buttons":[0,1],"rings":[0],"strips":[0]}]
    base={"device":d[0]["identifier"],"incarnation":meta["incarnation"],"group":0,"mode":0,"kind":"button","index":0,"direction":0,"action":"notifications"}
    bindings=[base,dict(base,kind="ring",direction=1,action="clock"),dict(base,kind="strip",direction=-1,action="todo")]
    send(s,PROFILE,{"op":"arm","bindings":[dict(base,action="exec")]});assert not read(s)[1]["success"]
    send(s,PROFILE,{"op":"arm","bindings":bindings});assert read(s)[1]["success"]
    send(peer,PROFILE,{"op":"arm","bindings":bindings});assert not read(peer)[1]["success"]
    if args.disarm:
        assert read(s)[1]["action"]=="notifications"
        send(s,PROFILE,{"op":"disarm"});assert read(s)[1]["success"]
        send(peer,PROFILE,{"op":"arm","bindings":[bindings[2]]});assert read(peer)[1]["generation"]==2
        events=[read(peer)[1],read(peer)[1]]
        assert [e["action"] for e in events]==["todo","revoked"] and all(e["generation"]==2 for e in events)
        s.settimeout(.2)
        try:read(s);raise AssertionError("disarmed owner received action")
        except TimeoutError:pass
    else:
        events=[read(s)[1] for _ in range(4)]
        assert [e["action"] for e in events]==["notifications","clock","todo","revoked"],events
        assert [e["sequence"] for e in events]==[1,2,3,4]
        send(peer,PROFILE,{"op":"arm","bindings":bindings});assert not read(peer)[1]["success"]
print("TABLET_NATIVE_PAD_DISARM_OWNER_SWITCH_PASS" if args.disarm else "TABLET_NATIVE_PAD_PROFILE_PASS")
