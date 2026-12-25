"""Offline regression checks for the protocol and release installer."""
from pathlib import Path
from unittest.mock import patch
import hashlib
import io
import os
import platform
import struct
import sys
import tempfile
import time
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "link"))
import agent
import releases


class Socket:
    def __init__(self, data):
        self.recv = io.BytesIO(data).read
        self.sent = bytearray()

    def sendall(self, part):
        self.sent.extend(part)


class Recovery(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        home = Path(tmp.name)
        env = patch.multiple(agent, ROOT=home/"data", QUEUE=home/"queue")
        env.start()
        self.addCleanup(env.stop)
        agent.setup()
        self.dest = agent.QUEUE / "From XP" / "sample"

    def test_digest_failure_does_not_publish(self):
        sock = Socket(bytes(32)+b"bad")
        with self.assertRaises(ValueError):
            agent.download(sock, self.dest, Path("sample"), 3, False, True)
        self.assertFalse(self.dest.exists())

    def test_zero_and_legacy(self):
        agent.download(Socket(b""), self.dest, Path("sample"), 0, False, True)
        self.assertEqual(self.dest.read_bytes(), b"")
        self.dest.unlink()
        agent.download(Socket(b"abc"), self.dest, Path("sample"), 3, False, False)
        self.assertEqual(self.dest.read_bytes(), b"abc")

    def test_partial_download_and_collision(self):
        data = os.urandom(agent.BLOCK)
        head = hashlib.sha256(data).digest()
        tail = hashlib.sha256(b"!").digest()
        with self.assertRaises(ConnectionError):
            agent.download(Socket(head+data+tail), self.dest, Path("sample"), len(data)+1, False, True)
        self.assertFalse(self.dest.exists())
        sock = Socket(head+tail+b"!")
        agent.download(sock, self.dest, Path("sample"), len(data)+1, False, True)
        self.assertEqual(sock.sent, struct.pack("!II", 0, 1))
        self.assertEqual(self.dest.read_bytes(), data+b"!")
        with self.assertRaises(FileExistsError):
            agent.download(Socket(b"other"), self.dest, Path("sample"), 5, False, False)
        self.assertEqual(self.dest.read_bytes(), data+b"!")

    def test_retry_after_network_loss(self):
        with patch.object(agent, "check_network", side_effect=ConnectionRefusedError()):
            state = agent.sync()
            self.assertFalse(state["online"])
            self.assertIn("Open RetroBridge", state["error"])
        agent.atomic(agent.ROOT / "backup.json", {"time": int(time.time())})
        with patch.object(agent, "check_network"), patch.object(agent, "probe", return_value=0), \
             patch.object(agent, "verified_peer", return_value=True), patch.object(agent, "receive"), \
             patch.object(agent, "channel"), patch.object(agent, "num", return_value=0), \
             patch.object(agent, "send"):
            state = agent.sync()
            self.assertTrue(state["online"])
            self.assertFalse(state["error"])

    def test_release_verification(self):
        filename = f"RetroBridge-Community-1.0.0-{platform.machine()}.tar.gz"
        digest = hashlib.sha256(b"test").hexdigest()
        info = dict(tag_name="v1.0.0", draft=False, prerelease=False,
                    assets=[dict(name=filename, digest="sha256:"+digest)])
        self.assertEqual(releases.candidate([info]), ("v1.0.0",filename,digest))
        self.assertIsNone(releases.candidate([dict(info, prerelease=True)]))
        with self.assertRaises(ValueError):
            releases.download(io.BytesIO(b"changed"), self.dest, digest)
        self.assertFalse(self.dest.exists())
        releases.download(io.BytesIO(b"test"), self.dest, digest)
        self.assertEqual(self.dest.read_bytes(), b"test")


if __name__ == "__main__":
    unittest.main()
