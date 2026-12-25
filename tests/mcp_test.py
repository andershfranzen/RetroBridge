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
    finally:
        proc.stdin.close()
        assert proc.wait(timeout=8) == 0
print(
    "Discovery, resources, prompts, bounds, permission separation and expiration passed"
)
