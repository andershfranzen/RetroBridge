#!/usr/bin/python3
import gi

gi.require_version("Gtk", "3.0")
gi.require_version("AyatanaAppIndicator3", "0.1")
from gi.repository import Gtk, GLib, AyatanaAppIndicator3 as Indicator
import subprocess, threading, agent

if not agent.CONFIG: raise SystemExit(0)
agent.setup()
indicator = Indicator.Indicator.new(
    "retrobridge-community", "retrobridge-community", Indicator.IndicatorCategory.APPLICATION_STATUS
)
indicator.set_status(Indicator.IndicatorStatus.ACTIVE)
menu = Gtk.Menu()


def item(name, cmd=None):
    entry = Gtk.MenuItem(label=name)
    if cmd:
        entry.connect("activate", lambda *_: subprocess.Popen(cmd))
    else:
        entry.set_sensitive(False)
    menu.append(entry)
    return entry


status = item(agent.CONFIG["name"]+" · Checking")
item(
    "Open RetroBridge",
    [
        str(agent.HOME / ".local/bin/retrobridge-community"),
    ],
)
item("Send files", ["xdg-open", str(agent.QUEUE / "To XP")])
item("Received files", ["xdg-open", str(agent.QUEUE / "From XP")])
item("Save backups", ["xdg-open", str(agent.ROOT / "Backups")])
menu.show_all()
indicator.set_menu(menu)


def present(state):
    online = state.get("online", False)
    issue = state.get("error")
    label = agent.CONFIG["name"]+" · " + (
        "Offline" if not online else "Check transfers" if issue else "Online"
    )
    status.set_label(label)
    indicator.set_icon_full(
        "network-offline-symbolic"
        if not online
        else "dialog-warning-symbolic"
        if issue
        else "retrobridge-community",
        label,
    )
    GLib.timeout_add_seconds(10 if online else 2, poll)
    return False


def poll():
    def work():
        try:
            state = agent.sync(background=True)
        except Exception as exc:
            print("Sync unavailable:", exc, flush=True)
            state = {}
        GLib.idle_add(present, state)

    threading.Thread(target=work, daemon=True).start()
    return False


poll()
Gtk.main()
