"""Classify real screencopy with the pre-rendered Qt cable probe manifest."""
import json
from pathlib import Path
import re
import sys

def classify(image, refs):
    header = re.match(rb"P6\s+(\d+)\s+(\d+)\s+255\s", image)
    if not header:
        raise ValueError("not grim P6 output")
    width,height=map(int,header.groups())
    pixels=image[header.end():]
    if width<224 or height<133 or len(pixels)!=width*height*3:
        raise ValueError("wrong capture dimensions")
    def color(x,y):
        i=(y*width+x)*3
        return pixels[i:i+3]
    def blue(p):
        return p[2]>170 and p[2]>p[1]+35 and p[1]>p[0]+35
    def exact(probe):
        x,y,*rgb=probe
        if not (0<=x<224 and 0<=y<133 and len(rgb)==3):
            raise ValueError("invalid probe")
        return all(abs(a-b)<=5 for a,b in zip(color(x,y),rgb))
    if (set(refs)!={"old","new","mate"}
            or len(refs["old"])<3 or len(refs["new"])<3 or len(refs["mate"])!=3
            or not all(map(exact,refs["mate"]))):
        raise ValueError("fixed termination missing")
    hits={mode:[exact(p) for p in refs[mode]] for mode in ("old","new")}
    if blue(color(87,62)) and not blue(color(87,112)) and all(hits["old"]) and not any(hits["new"]):
        return "old"
    if blue(color(87,112)) and not blue(color(87,62)) and all(hits["new"]) and not any(hits["old"]):
        return "new"
    raise ValueError(f"mixed/incomplete Qt cord scene: {hits}")

if __name__ == "__main__":
    print(classify(Path(sys.argv[1]).read_bytes(),json.loads(Path(sys.argv[2]).read_text())))
