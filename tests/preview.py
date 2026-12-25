"""Drive only the private Wine test display created by bin/preview-xp."""

import ctypes as c
import os, subprocess, time
from pathlib import Path

assert os.environ["WINEPREFIX"].endswith("/build/preview-home/prefix")
x = c.CDLL("libX11.so.6")
t = c.CDLL("libXtst.so.6")
x.XOpenDisplay.restype = c.c_void_p
display = c.c_void_p(x.XOpenDisplay(None))
focus = c.c_ulong()


def focused():
    root = c.c_ulong(x.XDefaultRootWindow(display))
    children = c.POINTER(c.c_ulong)()
    count = c.c_uint()
    x.XQueryTree(
        display,
        root,
        c.byref(c.c_ulong()),
        c.byref(c.c_ulong()),
        c.byref(children),
        c.byref(count),
    )
    for i in range(count.value):
        name = c.c_char_p()
        x.XFetchName(display, c.c_ulong(children[i]), c.byref(name))
        if b"RetroBridge  -" in (name.value or b""):
            x.XSetInputFocus(display, c.c_ulong(children[i]), 1, 0)
            x.XSync(display, 0)
            break
    x.XGetInputFocus(display, c.byref(focus), c.byref(c.c_int()))
    if focus.value < 2:
        return False
    name = c.c_char_p()
    x.XFetchName(display, focus, c.byref(name))
    return b"RetroBridge" in (name.value or b"")


for attempt in range(48):
    if focused():
        break
    time.sleep(0.25)
else:
    subprocess.run(["import", "-window", "root", "build/preview-error.png"])
    raise RuntimeError("No RetroBridge test window")


def key(name):
    assert focused()
    code = x.XKeysymToKeycode(display, x.XStringToKeysym(name.encode()))
    for down in (1, 0):
        t.XTestFakeKeyEvent(display, code, down, 0)
    x.XFlush(display)
    time.sleep(0.35)


shots = set()
for i, tab in enumerate(["files", "games", "backups", "connection"], 1):
    key(f"F{i}")
    dest = Path("build/previews") / (tab + ".png")
    subprocess.run(["import", "-window", "root", str(dest)], check=True)
    shots.add(dest.read_bytes())
assert len(shots) == 4
print("Four XP screens in build/previews/")
