import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "link"))
import pairing as p

DATA = dict(
    host="10.1.2.3", source="10.1.2.4", name="GAMEPC", account="Test Player", mac=""
)


class PairingTest(unittest.TestCase):
    def setUp(self):
        d = tempfile.TemporaryDirectory()
        self.addCleanup(d.cleanup)
        home = Path(d.name)
        root = home / "state"
        patcher = patch.multiple(
            p,
            ROOT=root,
            QUEUE=home / "queue",
            PROFILE=root / "profile.json",
            KIT=root / "XP Setup",
        )
        patcher.start()
        self.addCleanup(patcher.stop)
        self.exe = home / "test.exe"
        self.exe.write_bytes(b"sample")

    def test_create(self):
        p.create(DATA, self.exe)
        self.assertEqual(p.load(), DATA)
        key = (p.ROOT / "pair.key").read_bytes()
        self.assertEqual(len(key), 32)
        self.assertEqual(
            (p.KIT / "RetroBridge.pair").read_bytes(),
            b"RB03" + bytes([10, 1, 2, 3, 10, 1, 2, 4]) + key,
        )
        self.assertEqual(p.ROOT.stat().st_mode & 0o777, 0o700)
        self.assertFalse(any((p.QUEUE / "To XP").iterdir()))
        with self.assertRaises(ValueError):
            p.create(DATA, self.exe)
        self.assertEqual(key, (p.ROOT / "pair.key").read_bytes())

    def test_failed_install_keeps_home_clean(self):
        with self.assertRaises(FileNotFoundError):
            p.create(DATA, self.exe.parent / "absent")
        self.assertFalse(p.ROOT.exists())
        self.assertFalse(p.QUEUE.exists())

    def test_existing_queue(self):
        p.QUEUE.mkdir()
        with self.assertRaises(ValueError):
            p.create(DATA, self.exe)
        self.assertFalse(p.ROOT.exists())

    def test_validation(self):
        for k, v in (
            ("host", "8.8.8.8"),
            ("host", "10.1.2.4"),
            ("host", "127.0.0.1"),
            ("host", "10.1.2.300"),
            ("name", ""),
            ("account", "a\n/b"),
            ("mac", "33"),
        ):
            with self.assertRaises(ValueError):
                p.validate({**DATA, k: v})
        with patch.object(
            p.subprocess,
            "check_output",
            return_value=b'[{"gateway":"10.1.2.1","prefsrc":"10.1.2.4"}]',
        ):
            with self.assertRaises(ValueError):
                p.check(DATA)
        with patch.object(
            p.subprocess, "check_output", return_value=b'[{"prefsrc":"10.1.2.5"}]'
        ):
            with self.assertRaises(ValueError):
                p.check(DATA)


if __name__ == "__main__":
    if "--wine" in sys.argv:
        os.umask(0o077)
        p.create(DATA, Path(sys.argv[-1]))
    else:
        unittest.main()
