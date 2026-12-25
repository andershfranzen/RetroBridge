import os, sys, ssl, tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "link"))
import agent as a

prefix = Path(sys.argv[1])
user = next(
    (prefix / "drive_c/users").glob("*/AppData/Local/RetroBridge.pair")
).parents[2]
with tempfile.TemporaryDirectory() as tmp:
    a.ROOT = Path(tmp) / "data"
    a.QUEUE = Path(tmp) / "transfer"
    a.HOST = a.SOURCE = "127.0.0.1"
    a.setup()
    try:
        a.connect(a.HOST, a.SOURCE, os.urandom(32))
    except (OSError, ssl.SSLError):
        pass
    else:
        raise AssertionError("Invalid pairing accepted")
    (a.ROOT / "pair.key").write_bytes(
        (user / "AppData/Local/RetroBridge.pair").read_bytes()[12:]
    )
    import runpy
    soak = runpy.run_path(str(Path(__file__).resolve().parents[1] / "bin/soak"))
    soak["run"](a, 3, 1)
    assert a.probe() & 256
    with a.channel(36) as sock:
        assert a.read(sock, a.num(sock)*2).decode("utf-16le") == "SampleGame.exe"
        assert [a.num(sock) for _ in range(3)] == [0,0,0]
    with a.channel(23) as s:
        assert a.num(s) == 0x52420501
    import system_report as systems

    report, stamp = systems.live(a)
    assert report["tasks"] and report["registry"] and report["system"]
    assert systems.select(report, "tasks", "bridge", 0, 10)["total"] >= 1
    print("System report:", {k: len(v) for k, v in report.items()})

    def request(i, before, after):
        with a.channel(22) as s:
            assert a.num(s) == 0
            for v in (i, before, after):
                a.send(s, v)
            return a.num(s)

    assert request(106, 2, 4) == 3
    assert request(104, 1, 3) == 3
    assert request(207, 0, 0) == 3
    assert request(200, 1, 0) == 3
    assert request(999, 0, 0) == 3
    assert request(101, 2, 4) == 3
    assert request(101, 123, 1) == 3
    with a.channel(21) as s:
        assert a.num(s) == 0
    metrics = systems.select(report, "overview", "", 0, 10)["metrics"]
    original = metrics["keyboard_delay"]
    new = (original + 1) % 4
    assert os.environ.get("RB_ISOLATED_XVFB") == os.environ["DISPLAY"]
    from Xlib import display, X, XK
    from Xlib.ext import xtest
    import time

    d = display.Display()

    def dialog(title):
        for _ in range(80):
            for window in d.screen().root.query_tree().children:
                if title in (window.get_wm_name() or "") and window.get_attributes().map_state == X.IsViewable:
                    return window
            time.sleep(.1)
        raise AssertionError(f"Missing test dialog {title}")

    def answer(window, yes):
        # Xvfb on CI runs without a window manager. Give the Wine fixture
        # keyboard focus explicitly and wait for the modal loop to finish.
        time.sleep(.25)
        window.set_input_focus(X.RevertToParent, X.CurrentTime)
        d.sync()
        time.sleep(.1)
        for key in (["Left", "Return"] if yes else ["Return"]):
            for event in (X.KeyPress, X.KeyRelease):
                xtest.fake_input(d, event, d.keysym_to_keycode(XK.string_to_keysym(key)))
            d.sync()
            time.sleep(.1)
        for _ in range(80):
            time.sleep(.1)
            if window not in d.screen().root.query_tree().children:
                return
            if window.get_attributes().map_state != X.IsViewable:
                return
        raise AssertionError("Wine fixture did not dismiss its test dialog")

    def approve(before, after, yes, code=101):
        assert request(code, before, after) == 0
        prompt = dialog("Approve within")
        assert request(code, before, after) == 3
        answer(prompt, yes)
        time.sleep(.5)
        check, _ = systems.live(a)
        if code >= 200:
            for _ in range(25):
                if any(r["image"].lower() == "notepad.exe" for r in check["tasks"]) == (
                    code == 200
                ):
                    break
                time.sleep(0.2)
                check, _ = systems.live(a)
            else:
                print(
                    check["tasks"],
                    check["system"],
                    [w.get_wm_name() for w in d.screen().root.query_tree().children],
                )
                import subprocess

                subprocess.run(["import", "-window", "root", "build/wine-managed.png"])
            assert any(r["image"].lower() == "notepad.exe" for r in check["tasks"]) == (
                code == 200
            )
        else:
            assert systems.select(check, "overview", "", 0, 10)["metrics"][
                list(systems.SETTINGS)[code - 100]
            ] == (after if yes else before)

    approve(original, new, False)
    approve(original, new, True)
    approve(new, original, True)
    for code in (104, 105, 106, 107):
        key = list(systems.SETTINGS)[code - 100]
        if key in metrics:
            saved = metrics[key]
            changed = (0 if saved == 1 else 1) if code < 106 else 5 - saved
            approve(saved, changed, True, code)
            approve(changed, saved, True, code)
            print("Verified", key, "and restored", saved)
    approve(0, 0, True, 200)
    time.sleep(1)
    approve(0, 0, True, 203)
    print("Managed Notepad open and close passed")

    import subprocess

    subprocess.run(
        ["import", "-window", "root", "build/test-integrated.png"], check=True
    )

    # Test the explicit opt-in only on this disposable Wine/Xvfb pairing.
    def click_access():
        panel = next(
            w
            for w in d.screen().root.query_tree().children
            if "RetroBridge  -  Windows XP" in (w.get_wm_name() or "")
        )
        geo = panel.get_geometry()
        xtest.fake_input(d, X.MotionNotify, x=geo.x + 290, y=geo.y + 435)
        for event in [X.ButtonPress, X.ButtonRelease]:
            xtest.fake_input(d, event, 1)
        d.sync()
        time.sleep(0.5)

    click_access()
    answer(dialog("Developer mode"), True)
    time.sleep(0.5)
    for code in (200, 203):
        assert request(code, 0, 0) == 0
        for _ in range(25):
            time.sleep(0.2)
            fresh, _ = systems.live(a)
            if any(r["image"].lower() == "notepad.exe" for r in fresh["tasks"]) == (
                code == 200
            ):
                break
        else:
            raise AssertionError("App access was not retained")
        time.sleep(0.7)
    click_access()
    approve(0, 0, False, 203)
    print("Explicit app grant and revocation passed")
    d.close()
    print("Request rejection, approval, read-back and rollback passed")
    msg = os.urandom(a.BLOCK * 3 + 17)
    file = a.QUEUE / "To XP" / ("Å-" + os.urandom(3).hex() + ".bin")
    file.write_bytes(msg)
    # Interrupt after two blocks and damage one of them on disk.
    import hashlib
    assert a.verified_peer()
    with a.channel(33) as sock:
        name = file.name.encode("utf-16le")
        a.send(sock, len(name)//2)
        sock.sendall(name)
        a.send(sock, len(msg))
        assert a.num(sock) == 0
        for offset in (0, a.BLOCK):
            piece = msg[offset:offset+a.BLOCK]
            sock.sendall(hashlib.sha256(piece).digest())
            assert a.num(sock) == 1
            sock.sendall(piece)
        sock.sendall(hashlib.sha256(msg[2*a.BLOCK:3*a.BLOCK]).digest())
        assert a.num(sock) == 1
    time.sleep(.2)
    part = next(prefix.rglob("*.part"))
    with part.open("r+b") as h:
        h.write(b"!" if msg[0] != 33 else b"?")
    a.upload(file)
    assert a.load(a.ROOT/"progress.json")["reused"] == a.BLOCK
    incoming = next(
        x
        for x in user.parent.parent.parent.rglob(file.name)
        if x.parent.name == "Inbox"
    )
    assert incoming.read_bytes() == msg
    file.write_bytes(b"bad")
    try:
        a.upload(file)
    except ValueError:
        pass
    else:
        raise AssertionError("Clobbered duplicate")
    out = incoming.parent.parent / "Outbox"
    out.mkdir(exist_ok=True)
    incoming.rename(out / file.name)
    stage = a.folder(a.QUEUE / "From XP" / ".partial")
    (stage / hashlib.sha256(os.fsencode(file.name)).hexdigest()).write_bytes(msg[:a.BLOCK]+b"broken")
    a.receive(False)
    assert a.load(a.ROOT/"progress.json")["reused"] == a.BLOCK
    print("Interrupted transfer recovery, damaged block repair and download resume passed")
    assert (a.QUEUE / "From XP" / file.name).read_bytes() == msg
    print("Received", len(msg))
    save = prefix / "drive_c/Program Files (x86)/Zoo Tycoon/Saved Games"
    save.mkdir(parents=True, exist_ok=True)
    (save / "sample.zoo").write_bytes(msg)
    assert a.receive(True) >= 1
    assert next((a.ROOT/"Backups").rglob("sample.sav")).read_bytes() == b"custom save"
    assert a.receive(True) == 0
    assert next((a.ROOT / "Backups").rglob("sample.zoo")).read_bytes() == msg
    for name in ("../oops", "1/../../oops", "/tmp/evil", "1/a\\b"):
        try:
            a.relative(name, True)
        except ValueError:
            continue
        raise AssertionError("Unsafe path accepted")
    print("Backups and paths OK")
