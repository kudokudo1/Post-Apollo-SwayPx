"""Classify a real screencopy as fully old, fully new, or a seam failure."""
from pathlib import Path
import re
import sys

def classify(raw):
    header = re.match(rb"P6\s+(\d+)\s+(\d+)\s+255\s", raw)
    if not header:
        raise ValueError("not grim P6 output")
    w, h = map(int, header.groups())
    body = raw[header.end():]
    if w < 224 or h < 133 or len(body) != w*h*3:
        raise ValueError("invalid or wrong capture dimensions")
    def color(x, y):
        i = (y*w+x)*3
        return body[i:i+3]
    def blue(p):
        return p[2] > 170 and p[2] > p[1]+35 and p[1] > p[0]+35
    def green(p):
        return p[1] > 195 and p[1] > p[2]+70 and p[1] > p[0]+70
    old = blue(color(87, 62))
    new = blue(color(87, 112))
    old_cord = all(green(color(x, 62)) for x in range(110, 207))
    new_cord = all(green(color(x, 112)) for x in range(110, 207))
    if not green(color(210, 122)):
        raise ValueError("stationary mate not connected")
    if (old, new, old_cord, new_cord) == (True, False, True, False):
        return "old"
    if (old, new, old_cord, new_cord) == (False, True, False, True):
        return "new"
    raise ValueError(f"mixed, missing or detached scene: {(old,new,old_cord,new_cord)}")

if __name__ == "__main__":
    print(classify(Path(sys.argv[1]).read_bytes()))
