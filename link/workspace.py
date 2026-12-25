"""A separate X server, reachable only via the private user service."""

import pairing
import os, re, subprocess
from pathlib import Path
from Xlib import display, X


def connect():
    run = Path(os.environ["XDG_RUNTIME_DIR"]) / "retrobridge-community"
    name, auth = (run / "display").read_text().splitlines()
    if not re.fullmatch(r":\d+", name) or int(name[1:]) < 120:
        raise RuntimeError("Not a private display")
    group = subprocess.check_output(
        [
            "systemctl",
            "--user",
            "show",
            "-p",
            "ControlGroup",
            "--value",
            "retrobridge-community-display.service",
        ],
        text=True,
    ).strip()
    if not group.endswith("/retrobridge-community-display.service"):
        raise RuntimeError("Private session is stopped")
    pids = (Path("/sys/fs/cgroup" + group) / "cgroup.procs").read_text().split()
    if not any(
        (Path("/proc") / p / "cmdline").read_bytes().split(b"\0")[:2]
        == [b"Xvfb", name.encode()]
        for p in pids
        if (Path("/proc") / p / "comm").read_text().strip() == "Xvfb"
    ):
        raise RuntimeError("Expected the RetroBridge virtual display")
    os.environ["XAUTHORITY"] = auth
    d = display.Display(name)
    root = d.screen().root
    peers = subprocess.check_output(
        ["ss", "-Htnp", "state", "established", "dst", pairing.load()["host"]+":3389"], text=True
    )
    clients = []
    for w in root.query_tree().children:
        if w.get_wm_name() != pairing.load()["name"] or w.get_wm_class() != (
            "xfreerdp",
            "xfreerdp",
        ):
            continue
        pid = w.get_full_property(d.intern_atom("_NET_WM_PID"), X.AnyPropertyType)
        if pid and str(pid.value[0]) in pids and f"pid={pid.value[0]}," in peers:
            clients.append(w)
    if len(clients) != 1:
        raise RuntimeError("The private XP session is not ready")
    clients[0].set_input_focus(X.RevertToParent, X.CurrentTime)
    d.sync()
    return d, clients[0]
