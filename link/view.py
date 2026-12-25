#!/usr/bin/python3
"""View a private XP session. No input capture or network listener."""

import cairo
import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
from gi.repository import Gtk, Gdk, GLib
from Xlib import X, error
from Xlib.ext import xtest
from workspace import connect


class Viewer(Gtk.Window):
    def __init__(self):
        super().__init__(title="RetroBridge · Windows XP")
        self.set_default_size(1024, 680)
        self.d, self.w = connect()
        self.held = set()
        self.control = Gtk.CheckButton(label="Control XP inside this window")
        self.control.set_margin_start(12)
        self.control.set_margin_end(12)
        self.control.connect("toggled", self.release)
        self.area = Gtk.DrawingArea()
        self.area.add_events(
            Gdk.EventMask.POINTER_MOTION_MASK
            | Gdk.EventMask.BUTTON_PRESS_MASK
            | Gdk.EventMask.BUTTON_RELEASE_MASK
            | Gdk.EventMask.SCROLL_MASK
        )
        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
        bar = Gtk.Box(spacing=10)
        bar.pack_start(self.control, True, True, 0)
        self.pause = Gtk.ToggleButton(label="Pause view")
        self.pause.connect("toggled", self.toggle_pause)
        bar.pack_start(self.pause, False, False, 0)
        self.full = Gtk.ToggleButton(label="Full screen")
        self.full.connect("toggled", lambda b: self.fullscreen() if b.get_active() else self.unfullscreen())
        bar.pack_start(self.full, False, False, 0)
        box.pack_start(bar, False, False, 6)
        box.pack_start(self.area, True, True, 0)
        self.add(box)
        self.area.connect("draw", self.draw)
        self.area.connect("event", self.pointer)
        self.connect("key-press-event", self.key)
        self.connect("key-release-event", self.key)
        self.connect("focus-out-event", self.release)
        self.connect("destroy", self.close_view)
        self.timer = GLib.timeout_add(67, self.tick)

    def toggle_pause(self, button):
        paused = button.get_active()
        self.control.set_active(False)
        self.control.set_sensitive(not paused)
        button.set_label("Resume view" if paused else "Pause view")
        self.area.queue_draw()

    def tick(self):
        if self.area.get_mapped() and not self.pause.get_active():
            self.area.queue_draw()
        return True

    def transform(self):
        width, height = (
            self.area.get_allocated_width(),
            self.area.get_allocated_height(),
        )
        scale = min(width / 1280, height / 800)
        return scale, (width - 1280 * scale) / 2, (height - 800 * scale) / 2

    def draw(self, area, cr):
        if self.pause.get_active():
            cr.set_source_rgb(0.05, 0.05, 0.05)
            cr.paint()
            return
        try:
            frame = self.w.get_image(0, 0, 1280, 800, X.ZPixmap, 0xFFFFFFFF)
        except (error.XError, error.ConnectionClosedError, OSError):
            self.d = None
            GLib.idle_add(self.destroy)
            return
        surface = cairo.ImageSurface.create_for_data(
            bytearray(frame.data), cairo.FORMAT_RGB24, 1280, 800
        )
        scale, x, y = self.transform()
        cr.set_source_rgb(0.05, 0.05, 0.05)
        cr.paint()
        cr.translate(x, y)
        cr.scale(scale, scale)
        cr.set_source_surface(surface)
        cr.paint()

    def send(self, kind, detail=0, **pos):
        if not self.d:
            return
        try:
            xtest.fake_input(self.d, kind, detail, **pos)
            self.d.flush()
        except (error.ConnectionClosedError, OSError):
            self.d = None
            GLib.idle_add(self.destroy)

    def button(self, release, code, down):
        if down:
            self.held.add((release, code))
        elif (release, code) in self.held:
            self.held.remove((release, code))
        else:
            return
        self.send(release - 1 if down else release, code)

    def release(self, *args):
        for kind, code in self.held:
            self.send(kind, code)
        self.held.clear()

    def close_view(self, *args):
        self.release()
        GLib.source_remove(self.timer)
        Gtk.main_quit()

    def key(self, widget, event):
        if not self.control.get_active():
            return False
        self.button(
            X.KeyRelease, event.hardware_keycode, event.type == Gdk.EventType.KEY_PRESS
        )
        return True

    def pointer(self, widget, event):
        if not self.control.get_active() or event.type not in (
            Gdk.EventType.MOTION_NOTIFY,
            Gdk.EventType.BUTTON_PRESS,
            Gdk.EventType.BUTTON_RELEASE,
            Gdk.EventType.SCROLL,
        ):
            return False
        scale, x, y = self.transform()
        px, py = (event.x - x) / scale, (event.y - y) / scale
        if 0 <= px < 1280 and 0 <= py < 800:
            self.send(X.MotionNotify, x=int(px), y=int(py))
            if event.type == Gdk.EventType.BUTTON_PRESS:
                self.button(X.ButtonRelease, event.get_button()[1], True)
            elif event.type == Gdk.EventType.SCROLL:
                code = 4 + int(event.direction)
                if code <= 7:
                    self.send(X.ButtonPress, code)
                    self.send(X.ButtonRelease, code)
        if event.type == Gdk.EventType.BUTTON_RELEASE:
            self.button(X.ButtonRelease, event.get_button()[1], False)
        return True


if __name__ == "__main__":
    try:
        viewer = Viewer()
    except (RuntimeError, OSError, error.DisplayConnectionError) as exc:
        dialog = Gtk.MessageDialog(
            message_type=Gtk.MessageType.ERROR,
            buttons=Gtk.ButtonsType.CLOSE,
            text="Could not open the private XP session",
        )
        dialog.format_secondary_text(str(exc))
        dialog.run()
        dialog.destroy()
    else:
        viewer.show_all()
        Gtk.main()
