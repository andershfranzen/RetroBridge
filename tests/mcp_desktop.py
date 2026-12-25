"""Run under xvfb-run only, with an isolated fake pair. No XP or host input."""

import json, os, subprocess, sys, tempfile, time
from pathlib import Path

assert os.environ.get("RB_ISOLATED_XVFB") == os.environ.get(
    "DISPLAY"
) and os.environ.get("DISPLAY", "").startswith(":")
with tempfile.TemporaryDirectory() as home:
    home = Path(home)
    root = home / ".local/share/retrobridge-community"
    root.mkdir(parents=True)
    (root / "pair.key").write_bytes(os.urandom(32))
    (root / "profile.json").write_text("{}")
    lib = home / ".local/lib/retrobridge-community"
    lib.mkdir(parents=True)
    (lib / "workspace.py").write_text("""from Xlib import display
def connect():
    d=display.Display()
    return d,d.screen().root
""")
    access = home / ".local/share/retrobridge-access/retrobridge-community.json"
    access.parent.mkdir()
    access.write_text(
        json.dumps({"screen": True, "input": True, "until": int(time.time()) + 180})
    )
    proc = subprocess.Popen(
        ["/usr/bin/python3", "-I", sys.argv[1], "--console"],
        env={**os.environ, "HOME": str(home)},
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        text=True,
    )
    try:
        names = [i["name"] for i in json.loads(proc.stdout.readline())["items"]]

        def call(name, **args):
            print(
                json.dumps({"index": names.index(name), "arguments": json.dumps(args)}),
                file=proc.stdin,
                flush=True,
            )
            data = json.loads(proc.stdout.readline())
            assert not data["error"], data["text"]
            return data

        assert call("screenshot")["image"].startswith("iVBOR")
        call("pointer", x=123, y=234, action="move")
        call("pointer", x=100, y=100, action="double")
        call("press_key", key="Tab")
        call("type_text", text="RetroBridge 1")
        print("Isolated screenshot, motion, click, key and text passed")
    finally:
        proc.stdin.close()
        proc.wait(timeout=6)
