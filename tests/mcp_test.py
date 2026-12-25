"""Use the installed SDK client against a separate server process with no live credentials."""

from pathlib import Path
import tempfile, subprocess, sys, json, os, time

with tempfile.TemporaryDirectory() as home:
    home = Path(home)
    tool = Path(sys.argv[1]).resolve()
    env = {**os.environ, "HOME": str(home)}
    proc = subprocess.Popen(
        ["/usr/bin/python3", "-I", str(tool), "--console"],
        env=env,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        text=True,
    )
    hello = json.loads(proc.stdout.readline())
    names = [obj["name"] for obj in hello["items"]]
    print("MCP", hello["version"], len(names), "endpoints")

    def call(name, **args):
        print(
            json.dumps({"index": names.index(name), "arguments": json.dumps(args)}),
            file=proc.stdin,
            flush=True,
        )
        return json.loads(proc.stdout.readline())

    try:
        assert not json.loads(call("status")["text"])["paired"]
        assert "paired" in call("retrobridge://local/status")["text"]
        assert "check_connection" in call("health_check")["text"]
        assert "Enable screen" in call("xp_inspect")["text"]
        assert "Enable operations" in call("xp_open_panel")["text"]
        assert call("xp_change_setting", setting="keyboard_delay", expected=1, value=2)[
            "error"
        ]
        assert call("xp_open_panel", panel="arbitrary")["error"]
        for n in ("sync_files", "backup_saves", "screenshot", "wake"):
            assert call(n)["error"]
        assert call("press_key", key="Tab")["error"]
        assert call("pointer", x=1280, y=0)["error"]
        assert call("power_request", action="restart")["error"]
        assert call("launch_game", game_id=42)["error"]
        path = home / ".local/share/retrobridge-access/retrobridge-community.json"
        path.parent.mkdir(parents=True)
        path.write_text(
            json.dumps({"operations": True, "until": int(time.time()) + 600})
        )
        assert "operations" in json.loads(call("status")["text"])["permissions_until"]
        assert "Pair an XP computer" in call("sync_files")["text"]
        assert call("screenshot")["error"]
        path.write_text(json.dumps({"operations": True, "until": int(time.time()) - 1}))
        assert not json.loads(call("status")["text"])["permissions_until"]
        assert "Enable operations" in call("sync_files")["text"]
        extended = dict(developer=True, until=int(time.time()) + 3200)
        path.write_text(json.dumps(extended))
        assert not json.loads(call("status")["text"])["permissions_until"]
        path.write_text(json.dumps(dict(extended, session_minutes=60)))
        assert "developer" in json.loads(call("status")["text"])["permissions_until"]
        import hashlib

        pair = home / ".local/share/retrobridge-community"
        pair.mkdir()
        (pair / "profile.json").write_text("{}")
        key = os.urandom(32)
        (pair / "pair.key").write_bytes(key)
        permanent = dict(
            developer=True, persistent=True, pair=hashlib.sha256(key).hexdigest()
        )
        path.write_text(json.dumps(permanent))
        status = json.loads(call("status")["text"])
        assert status["persistent_permissions"] == ["developer"]
        assert status["permissions_until"] == {"developer": None}
        assert call("screenshot")["error"]
        (pair / "pair.key").write_bytes(os.urandom(32))
        assert not json.loads(call("status")["text"])["permissions_until"]
        (pair / "pair.key").write_bytes(key)
        path.write_text(json.dumps(dict(permanent, until=0)))
        assert not json.loads(call("status")["text"])["permissions_until"]
        path.write_text(json.dumps(permanent))
        assert json.loads(call("status")["text"])["persistent_permissions"]
        assert call("screenshot")["error"]
        path.unlink()
        assert "Enable developer" in call("xp_documents")["text"]
    finally:
        proc.stdin.close()
        assert proc.wait(timeout=8) == 0
print(
    "Discovery, resources, prompts, bounds, permission separation and expiration passed"
)
