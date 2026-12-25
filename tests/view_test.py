"""Exercise the GTK viewer without accessing an XP session or sending input."""

import sys
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "link"))
import view
from view import Gdk, X


class ViewerTest(unittest.TestCase):
    def setUp(self):
        with patch.object(view, "connect", return_value=(None, None)):
            self.v = view.Viewer()
        self.v.transform = lambda: (0.5, 20, 10)
        self.sent = []
        self.v.send = lambda *args, **kw: self.sent.append((args, kw))
        self.press = Gdk.Event.new(Gdk.EventType.BUTTON_PRESS)
        self.press.button.x = 340
        self.press.button.y = 210
        self.press.button.button = 1
        self.key = SimpleNamespace(type=Gdk.EventType.KEY_PRESS, hardware_keycode=67)

    def test_pause(self):
        self.v.control.set_active(True)
        self.v.pointer(None, self.press)
        self.v.pause.set_active(True)
        self.assertFalse(self.v.control.get_active())
        self.assertFalse(self.v.held)
        self.v.pause.set_active(False)
        self.assertFalse(self.v.control.get_active())

    def test_view_only(self):
        self.v.pointer(None, self.press)
        self.v.key(None, self.key)
        self.assertEqual(self.sent, [])

    def test_position_and_release(self):
        self.v.control.set_active(True)
        self.v.pointer(None, self.press)
        self.v.key(None, self.key)
        self.assertEqual(self.sent[0], ((X.MotionNotify,), dict(x=640, y=400)))
        self.assertEqual(self.sent[1], ((X.ButtonPress, 1), {}))
        self.assertEqual(self.sent[2], ((X.KeyPress, 67), {}))
        self.v.control.set_active(False)
        self.assertCountEqual(
            [event for event, _ in self.sent[3:]],
            [(X.ButtonRelease, 1), (X.KeyRelease, 67)],
        )
        self.assertFalse(self.v.held)

    def test_button_release(self):
        self.v.control.set_active(True)
        self.v.pointer(None, self.press)
        release = Gdk.Event.new(Gdk.EventType.BUTTON_RELEASE)
        release.button.button = 1
        self.v.pointer(None, release)
        self.assertEqual(self.sent[-1], ((X.ButtonRelease, 1), {}))
        self.assertFalse(self.v.held)

    def test_ignore_border(self):
        self.v.control.set_active(True)
        self.press.button.x = 19
        self.v.pointer(None, self.press)
        self.assertFalse(self.sent)


if __name__ == "__main__":
    unittest.main()
