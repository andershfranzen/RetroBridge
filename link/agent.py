#!/usr/bin/python3
"""RetroBridge paired LAN client. Only the fixed companion operations are supported."""

import contextlib, datetime, fcntl, json, os, socket, ssl, struct
import subprocess, sys, tempfile, time
from pathlib import Path

import pairing
from pairing import HOME, ROOT, QUEUE

CONFIG = pairing.load() if pairing.PROFILE.exists() else {}
HOST = CONFIG.get("host")
SOURCE = CONFIG.get("source")
MAC = CONFIG.get("mac")
GAMES = [
    "Battlefield 1942",
    "Secret Weapons of WWII",
    "The Road to Rome",
    "Stronghold Crusader",
    "Stronghold Crusader Extreme",
    "Warcraft III · Reign of Chaos",
    "Warcraft III · The Frozen Throne",
    "Zoo Tycoon",
]
SAVES = [
    "Battlefield 1942 profiles",
    "Stronghold Crusader",
    "Warcraft III",
    "Zoo Tycoon",
]


def folder(path):
    if path.is_symlink():
        raise ValueError("Unsafe folder")
    path.mkdir(mode=0o700, exist_ok=True)
    return path


def setup():
    os.umask(0o077)
    for path in (
        ROOT,
        QUEUE,
        QUEUE / "To XP",
        QUEUE / "From XP",
        ROOT / "Sent",
        ROOT / "Backups",
    ):
        folder(path)


def atomic(path, obj):
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False, mode="w") as f:
        json.dump(obj, f)
    os.replace(f.name, path)


def load(path):
    try:
        return json.loads(path.read_text())
    except (OSError, ValueError):
        return {}


def check_network():
    pairing.check(CONFIG)


def connect(host, source, key):
    if len(key) != 32:
        raise ValueError("Invalid pairing key")
    # PSK authenticates both peers. Certificates are not used in this cipher suite.
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    ctx.check_hostname = False
    ctx.verify_mode = ssl.CERT_NONE
    ctx.minimum_version = ctx.maximum_version = ssl.TLSVersion.TLSv1_2
    ctx.set_ciphers("PSK-AES128-GCM-SHA256")
    ctx.set_psk_client_callback(lambda hint: ("RetroBridge", key))
    raw = socket.create_connection((host, 42672), 5, source_address=(source, 0))
    raw.settimeout(20)
    raw.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    return ctx.wrap_socket(raw)


def read(s, n):
    buf = bytearray()
    while len(buf) < n:
        part = s.recv(min(65536, n - len(buf)))
        if not part:
            raise ConnectionError("Transfer interrupted")
        buf.extend(part)
    return bytes(buf)


def num(s):
    return struct.unpack("!I", read(s, 4))[0]


def send(s, n):
    s.sendall(struct.pack("!I", n))


@contextlib.contextmanager
def channel(op):
    with connect(HOST, SOURCE, (ROOT / "pair.key").read_bytes()) as s:
        send(s, op)
        yield s


def probe():
    with channel(1) as s:
        return num(s)


def unique(path):
    candidate = path
    i = 1
    while candidate.is_symlink() or candidate.exists():
        candidate = path.with_name(f"{path.stem} ({i}){path.suffix}")
        i += 1
    return candidate


def upload(path):
    if (
        path.is_symlink()
        or not path.is_file()
        or path.name.startswith(".")
        or path.name.lower() == "retrobridge.pair"
    ):
        raise ValueError("Only regular files can be sent")
    name = path.name.encode("utf-16le")
    with path.open("rb") as f, channel(2) as s:
        st = os.fstat(f.fileno())
        if len(name) > 360 or st.st_size >= 0xFFFFFFFF:
            raise ValueError("XP requires shorter names and files smaller than 4 GiB")
        send(s, len(name) // 2)
        s.sendall(name)
        send(s, st.st_size)
        response = num(s)
        if response == 3:
            raise ValueError("Already in XP Inbox. Rename the queued file.")
        if response:
            raise ValueError("XP rejected the filename or folder")
        remaining = st.st_size
        while remaining:
            block = f.read(min(65536, remaining))
            if not block:
                raise ValueError("File changed during transfer")
            s.sendall(block)
            remaining -= len(block)
        if num(s):
            raise ValueError("XP could not finish writing")
        now = path.stat()
        if (st.st_ino, st.st_mtime_ns, st.st_size) != (
            now.st_ino,
            now.st_mtime_ns,
            now.st_size,
        ):
            raise ValueError("File changed during transfer")
        path.rename(unique(folder(ROOT / "Sent") / path.name))


def relative(name, backup):
    parts = name.split("/")
    if (
        not name
        or len(parts) > 15
        or any(not p or p.startswith(".") or "\\" in p or "\0" in p for p in parts)
    ):
        raise ValueError("Invalid path")
    if backup:
        if len(parts) < 2 or parts[0] not in ("0", "1", "2", "3"):
            raise ValueError("Unknown save folder")
        parts[0] = SAVES[int(parts[0])]
    elif len(parts) != 1:
        raise ValueError("Nested transfer path")
    return Path(*parts)


def receive(backup):
    base = folder(ROOT / "Backups" if backup else QUEUE / "From XP")
    manifest = load(ROOT / "manifest.json") if backup else {}
    stamp = datetime.datetime.now().strftime("%Y-%m-%d %H-%M-%S")
    changes = 0
    with channel(4 if backup else 3) as s:
        while units := num(s):
            if units > 260:
                raise ValueError("Invalid name length")
            rel = relative(read(s, units * 2).decode("utf-16le"), backup)
            size, hi, lo = num(s), num(s), num(s)
            signature = [size, hi, lo]
            if backup:
                previous = manifest.get(str(rel))
                if (
                    previous
                    and previous[:3] == signature
                    and (base / previous[3] / rel).is_file()
                ):
                    send(s, 0)
                    continue
                parent = folder(base / stamp)
                for part in rel.parts[:-1]:
                    parent = folder(parent / part)
                dest = parent / rel.name
            else:
                dest = unique(base / rel)
            send(s, 1)
            with tempfile.NamedTemporaryFile(dir=dest.parent) as tmp:
                left = size
                while left:
                    block = read(s, min(65536, left))
                    tmp.write(block)
                    left -= len(block)
                tmp.flush()
                os.fsync(tmp.fileno())
                os.link(tmp.name, dest)
            if backup:
                manifest[str(rel)] = signature + [stamp]
            changes += 1
            send(s, 1)
        if backup:
            roots = num(s)
            atomic(ROOT / "manifest.json", manifest)
            atomic(
                ROOT / "backup.json",
                {
                    "time": int(time.time()),
                    "changes": changes,
                    "roots": roots,
                    "files": len(manifest),
                },
            )
    return changes


def sync(force=False):
    with (ROOT / "sync.lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        state = {"online": False, "error": "", "games": []}
        try:
            check_network()
            mask = probe()
            state.update(
                online=True,
                games=[
                    {"id": i, "title": g}
                    for i, g in enumerate(GAMES)
                    if mask & (1 << i)
                ],
            )
            atomic(
                ROOT / "state.json",
                dict(state, time=int(time.time()), backup=load(ROOT / "backup.json")),
            )
            errors = []
            for path in sorted(folder(QUEUE / "To XP").iterdir()):
                if path.name.startswith("."):
                    continue
                try:
                    upload(path)
                except (OSError, ValueError) as e:
                    errors.append(f"{path.name}: {e}")
            try:
                receive(False)
            except (OSError, ValueError) as e:
                errors.append(str(e))
            last = load(ROOT / "backup.json").get("time", 0)
            with channel(8) as s:
                send(s, last)
                requested = num(s) == 1
            if requested or force or time.time() - last >= 1800:
                try:
                    receive(True)
                    if requested:
                        with channel(9) as s:
                            num(s)
                    with channel(8) as s:
                        send(s, load(ROOT / "backup.json")["time"])
                        num(s)
                except (OSError, ValueError) as e:
                    errors.append("Backup: " + str(e))
            state["error"] = " · ".join(errors)[:300]
        except (OSError, ValueError, subprocess.SubprocessError) as e:
            state["online"] = False
            state["error"] = str(e)
        state["time"] = int(time.time())
        state["backup"] = load(ROOT / "backup.json")
        atomic(ROOT / "state.json", state)
        return state


def command(action):
    check_network()
    if action == "wake":
        if not MAC:
            raise ValueError("No wake address configured")
        packet = b"\xff" * 6 + bytes.fromhex(MAC.replace(":", "")) * 16
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
            sock.bind((SOURCE, 0))
            sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
            sock.sendto(packet, ("255.255.255.255", 9))
        return
    if action.startswith("game-"):
        idx = int(action[5:])
        if not 0 <= idx < len(GAMES):
            raise ValueError("Unknown game")
        with channel(5) as s:
            send(s, idx)
            if num(s):
                raise ValueError("XP could not open this game")
    elif action in ("restart", "shutdown"):
        with channel(6 if action == "restart" else 7) as s:
            if num(s):
                raise ValueError("Windows rejected the request")
    else:
        raise ValueError("Unknown action")


def preference(action):
    attributes = [
        "application",
        "RetroBridgeCommunity",
        "host",
        CONFIG["name"],
        "account",
        CONFIG["account"],
    ]
    if action == "clipboard":
        marker = ROOT / "clipboard"
        if marker.exists():
            marker.unlink()
        else:
            marker.touch(mode=0o600)
    elif action == "forget":
        subprocess.run(["secret-tool", "clear", *attributes], check=True)
        (ROOT / "remember").unlink(missing_ok=True)
    elif action == "remember":
        prompt = subprocess.run(
            [
                "zenity",
                "--password",
                "--title=Save XP password in the Linux keyring",
            ],
            capture_output=True,
        )
        if prompt.returncode:
            return
        password = prompt.stdout.removesuffix(b"\n")
        if not password or b"\n" in password or b"\r" in password:
            raise ValueError("Invalid password")
        subprocess.run(
            [
                "secret-tool",
                "store",
                "--label=RetroBridge • Windows XP",
                *attributes,
            ],
            input=password,
            check=True,
        )
        (ROOT / "remember").touch(mode=0o600)


def main():
    if not CONFIG:
        raise ValueError("Run RetroBridge setup first.")
    setup()
    action = sys.argv[1]
    if action in ("clipboard", "remember", "forget"):
        preference(action)
    elif action == "verify":
        check_network()
        probe()
    elif action == "poll":
        if time.time() - load(ROOT / "state.json").get("time", 0) >= 9:
            sync()
    elif action == "daemon":
        while True:
            state = sync()
            time.sleep(10 if state["online"] else 20)
    elif action in ("backup", "sync"):
        state = sync(action == "backup")
        print(json.dumps(state))
        return int(not state["online"] or bool(state["error"]))
    else:
        command(action)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, subprocess.SubprocessError) as e:
        print(e, file=sys.stderr)
        sys.exit(1)
