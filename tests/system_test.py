"""Check the installed MCP against a disposable classic share and a native export."""

import json, os, subprocess, sys, tempfile, time, struct
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "link"))
import system_report as systems

raw = Path(sys.argv[2]).read_bytes()
for broken in (
    raw[:-2],
    raw[:-1],
    raw + b"oops",
    b"x" * (systems.LIMIT + 1),
    "RB-SYSTEM-1\ntasks\tx\t1\t1\tx\nEND\n".encode("utf-16le"),
):
    try:
        systems.parse(broken)
    except ValueError:
        continue
    raise AssertionError("Malformed input accepted")
with tempfile.TemporaryDirectory() as h:
    home = Path(h)
    share = home / "Sample Transfer"
    share.mkdir()
    data = home / ".local/share"
    pair = data / "retrobridge"
    pair.mkdir(parents=True)
    (pair / "pair.key").write_bytes(os.urandom(32))
    lib = home / ".local/lib/retrobridge"
    lib.mkdir(parents=True)
    (lib / "agent.py").write_text("""from contextlib import nullcontext
from pathlib import Path
QUEUE=Path.home()/"Sample Transfer"
def check_wifi(): pass
def channel(op):
    assert op==23
    return nullcontext(op)
def num(s): return 2
""")
    grant = data / "retrobridge-access/retrobridge.json"
    grant.parent.mkdir()

    def allow(**kwargs):
        grant.write_text(json.dumps(dict(until=int(time.time()) + 180, **kwargs)))

    proc = subprocess.Popen(
        ["/usr/bin/python3", "-I", sys.argv[1], "--classic", "--console"],
        env={**os.environ, "HOME": h},
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        text=True,
    )
    try:
        names = [i["name"] for i in json.loads(proc.stdout.readline())["items"]]

        def call(tool, error=False, **args):
            print(
                json.dumps(dict(index=names.index(tool), arguments=json.dumps(args))),
                file=proc.stdin,
                flush=True,
            )
            result = json.loads(proc.stdout.readline())
            assert result["error"] == error, result["text"]
            return result["text"] if error else json.loads(result["text"])

        assert "Enable screen" in call("xp_inspect", True)
        allow(screen=True)
        assert "Export snapshot" in call("xp_inspect", True)
        snapshot = share / "RetroBridge-System.rbs"
        snapshot.symlink_to(Path(sys.argv[2]).resolve())
        call("xp_inspect", True)
        snapshot.unlink()
        snapshot.write_bytes(raw)
        assert call("xp_inspect")["source"] == "manual_export"
        assert call("xp_inspect", section="tasks", limit=1)["next_offset"] == 1
        assert (
            call("xp_inspect", section="tasks", query="SystemTools.exe")["total"] >= 1
        )
        assert "Enable operations" in call("xp_open_panel", True, panel="task_manager")
        allow(operations=True, screen=True)
        assert "Enable input" in call("xp_open_panel", True, panel="task_manager")
        allow(operations=True, screen=True, input=True)
        call("xp_change_setting", True, setting="keyboard_delay", expected=0, value=4)
        request = share / "RetroBridge-Request.rbr"
        assert not request.exists()
        assert call("xp_open_panel", panel="task_manager")["requested"]
        assert request.read_bytes() == struct.pack("<4sIII", b"RBR1", 0, 0, 0)
        assert call("xp_change_setting", setting="keyboard_delay", expected=0, value=1)[
            "requested"
        ]
        assert request.read_bytes() == struct.pack("<4sIII", b"RBR1", 101, 0, 1)
        assert "Enable developer" in call("xp_documents", True)
        allow(developer=True)
        assert call("xp_documents")["entries"] == []
        for path in [
            "../note.txt",
            "sub/CON.txt",
            "foo.exe",
            "A/B/C/test.md",
            "C:\\bad.txt",
            "/.txt",
            "a.lnk",
        ]:
            call(
                "xp_edit_document",
                True,
                path=path,
                action="write",
                expected="new",
                text="bad",
            )
        p = "Source/Notes.txt"
        first = call(
            "xp_edit_document", path=p, action="write", text="å", expected="new"
        )
        assert call("xp_documents", action="read", path=p)["text"] == "å"
        assert call("xp_documents", path="Source")["entries"] == ["Notes.txt"]
        call(
            "xp_edit_document", True, path=p, action="write", expected="new", text="bad"
        )
        second = call(
            "xp_edit_document",
            path=p,
            action="write",
            text="next",
            expected=first["revision"],
        )
        call(
            "xp_edit_document",
            True,
            path=p,
            action="write",
            expected=first["revision"],
            text="stale",
        )
        moved = call(
            "xp_edit_document",
            path=p,
            action="move",
            target="Notes.txt",
            expected=second["revision"],
        )
        call("xp_restore", True, entry=second["id"])
        call("xp_restore", entry=moved["id"])
        call("xp_restore", entry=second["id"])
        assert call("xp_documents", action="read", path=p)["text"] == "å"
        (share / "Developer" / "Escape").symlink_to(home)
        call(
            "xp_edit_document",
            True,
            path="Escape/xyz.txt",
            action="write",
            expected="new",
            text="bad",
        )
        assert not (home / "xyz.txt").exists()
        call("xp_application", application="calculator", action="open")
        assert request.read_bytes() == struct.pack("<4sIII", b"RBR1", 201, 0, 0)
        call("xp_checkpoint", True)
        allow(developer=True, screen=True)
        call(
            "xp_explorer_preference", name="ShowInfoTip", expected="default", value="on"
        )
        assert request.read_bytes() == struct.pack("<4sIII", b"RBR1", 104, 2, 1)
        call(
            "xp_service_startup", service="Themes", expected="manual", value="automatic"
        )
        assert request.read_bytes() == struct.pack("<4sIII", b"RBR1", 107, 3, 2)
        assert "issues" in call("xp_compatibility")
        checkpoint = call("xp_checkpoint")
        assert not call("xp_restore", entry=checkpoint["id"], setting="keyboard_delay")[
            "changed"
        ]
        assert call("xp_activity")["entries"]
        assert "items" in call("xp_inspect", section="software")
        assert "items" in call("xp_inspect", section="drivers")
        print(
            "Developer permission, shared documents, conflict guards, undo, system requests and activity passed"
        )
        print(
            "Classic MCP export, pagination, filtering, permissions and proposals passed"
        )
    finally:
        proc.stdin.close()
        assert proc.wait(timeout=10) == 0
