"""One private XP peer per Linux login. No discovery, network enrollment or shared defaults."""

import ipaddress
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import socket
import subprocess
import sys
import tempfile

HOME = Path.home()
ROOT = HOME / ".local/share/retrobridge-community"
QUEUE = HOME / "RetroBridge Files"
KIT = ROOT / "XP Setup"
PROFILE = ROOT / "profile.json"
LAN = tuple(
    map(ipaddress.IPv4Network, ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16"))
)


def private(value):
    ip = ipaddress.IPv4Address(value)
    if not any(ip in net for net in LAN):
        raise ValueError("Use a private LAN IPv4 address.")
    return ip


def validate(data):
    host, source = private(data["host"]), private(data["source"])
    if host == source:
        raise ValueError("Enter the XP address, not the Linux address.")
    if not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9_-]{0,14}", data["name"]):
        raise ValueError("Use the XP computer name (1–15 letters, digits, _ or -).")
    if (
        not re.fullmatch(r"[\w .'-]{1,20}", data["account"])
        or not data["account"].strip()
    ):
        raise ValueError("Enter the Windows account name without a domain.")
    mac = data.get("mac", "")
    if mac and not re.fullmatch(r"(?:[\da-fA-F]{2}:){5}[\da-fA-F]{2}", mac):
        raise ValueError("Use six pairs of hexadecimal digits for Wake-on-LAN.")
    return data


def load():
    return validate(json.loads(PROFILE.read_text()))


def route(host):
    private(host)
    raw = subprocess.check_output(["ip", "-j", "-4", "route", "get", host], timeout=4)
    entry = json.loads(raw)[0]
    if (
        "gateway" in entry
        or entry.get("dev") == "lo"
        or entry.get("type", "unicast") != "unicast"
    ):
        raise ValueError("Use an XP address directly on this LAN.")
    return str(private(entry["prefsrc"]))


def check(data):
    if route(data["host"]) != data["source"]:
        raise ValueError("Linux address changed. Check the LAN and DHCP reservations.")


def encode(data, key):
    validate(data)
    if len(key) != 32:
        raise ValueError("Incomplete pairing key.")
    return (
        b"RB03"
        + socket.inet_aton(data["host"])
        + socket.inet_aton(data["source"])
        + key
    )


def export(data, key, destination, exe):
    destination.mkdir(mode=0o700)
    try:
        shutil.copyfile(exe, destination / "RetroBridge.exe")
        (destination / "RetroBridge.pair").write_bytes(encode(data, key))
    except Exception:
        shutil.rmtree(destination)
        raise


def create(data, exe):
    validate(data)
    if ROOT.exists() or ROOT.is_symlink():
        raise ValueError(
            "An existing profile is protected. Open RetroBridge to use it."
        )
    if QUEUE.is_symlink() or QUEUE.exists():
        raise ValueError("Move the existing RetroBridge Files folder aside first.")
    ROOT.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT.parent) as tmp:
        stage = Path(tmp) / "new"
        stage.mkdir(mode=0o700)
        key = secrets.token_bytes(32)
        (stage / "pair.key").write_bytes(key)
        (stage / "profile.json").write_text(json.dumps(data))
        export(data, key, stage / KIT.name, exe)
        for folder in ("Sent", "Backups"):
            (stage / folder).mkdir()
        QUEUE.mkdir(mode=0o700)
        try:
            for folder in ("To XP", "From XP"):
                (QUEUE / folder).mkdir()
            stage.rename(ROOT)
        except Exception:
            for folder in ("To XP", "From XP"):
                if (QUEUE / folder).is_dir():
                    (QUEUE / folder).rmdir()
            QUEUE.rmdir()
            raise


def main(args):
    os.umask(0o077)
    exe = Path(__file__).with_name("RetroBridge.exe")
    if args[0] == "create":
        _, name, host, account, mac = args
        create(
            dict(name=name, host=host, source=route(host), account=account, mac=mac),
            exe,
        )
    elif args[0] == "export":
        data = load()
        key = (ROOT / "pair.key").read_bytes()
        if KIT.is_symlink():
            raise ValueError("Check the XP Setup folder.")
        if KIT.exists():
            expected = {
                "RetroBridge.pair": encode(data, key),
                "RetroBridge.exe": exe.read_bytes(),
            }
            for file in KIT.iterdir():
                if (
                    file.is_symlink()
                    or file.name not in expected
                    or not file.is_file()
                    or file.read_bytes() != expected[file.name]
                ):
                    raise ValueError("Move the old XP Setup folder aside first.")
            for name, content in expected.items():
                dest = KIT / name
                if not dest.exists():
                    with dest.open("xb") as f:
                        f.write(content)
        else:
            export(data, key, KIT, exe)
    elif args[0] == "check":
        check(load())
    elif args[0] == "fields":
        data = load()
        for name in ("host", "name", "account", "source"):
            print(data[name])
    else:
        raise ValueError("Unknown command")


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    except (OSError, ValueError, KeyError, IndexError, subprocess.SubprocessError) as e:
        print(
            "Check the LAN address, iproute2 and the installed XP package."
            if isinstance(e, (OSError, subprocess.SubprocessError))
            else str(e),
            file=sys.stderr,
        )
        sys.exit(1)
