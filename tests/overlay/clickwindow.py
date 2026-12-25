#!/usr/bin/env python3
"""Test window that records clicks: python3 clickwindow.py <title> <w> <h> <log file>.
Used to prove that clicks pass through the snow overlay."""
import sys

import gi

gi.require_version("Gtk", "3.0")
from gi.repository import Gtk  # noqa: E402

title, w, h, log = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
win = Gtk.Window(title=title)
win.set_default_size(w, h)
box = Gtk.EventBox()
box.add(Gtk.Label(label=title))


def clicked(_widget, event):
    with open(log, "a") as f:
        f.write("click %d %d\n" % (event.x, event.y))
    return True


box.connect("button-press-event", clicked)
win.add(box)
win.connect("destroy", Gtk.main_quit)
win.show_all()
Gtk.main()
