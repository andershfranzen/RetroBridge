import os, sys, ssl, tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "link"))
import agent as a

prefix = Path(sys.argv[1])
user = next((prefix / "drive_c/users").glob("*/AppData/Local/RetroBridge.pair")).parents[
    2
]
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
    print("Paired", a.probe())
    msg = os.urandom(183456)
    file = a.QUEUE / "To XP" / ("Å-" + os.urandom(3).hex() + ".bin")
    file.write_bytes(msg)
    a.upload(file)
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
    a.receive(False)
    assert (a.QUEUE / "From XP" / file.name).read_bytes() == msg
    print("Received", len(msg))
    save = prefix / "drive_c/Program Files (x86)/Zoo Tycoon/Saved Games"
    save.mkdir(parents=True, exist_ok=True)
    (save / "sample.zoo").write_bytes(msg)
    assert a.receive(True) >= 1
    assert a.receive(True) == 0
    assert next((a.ROOT / "Backups").rglob("sample.zoo")).read_bytes() == msg
    for name in ("../oops", "1/../../oops", "/tmp/evil", "1/a\\b"):
        try:
            a.relative(name, True)
        except ValueError:
            continue
        raise AssertionError("Unsafe path accepted")
    print("Backups and paths OK")
