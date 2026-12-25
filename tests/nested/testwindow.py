#!/usr/bin/env python3
"""Plain test window for nested-KWin smoke tests: python3 testwindow.py <title> [w h]"""
import os
import sys

os.environ.setdefault("GDK_BACKEND", "wayland")  # the overlay tests run it on X11 too
import gi  # noqa: E402

gi.require_version("Gtk", "3.0")
from gi.repository import Gtk  # noqa: E402

title = sys.argv[1] if len(sys.argv) > 1 else "test"
w = int(sys.argv[2]) if len(sys.argv) > 2 else 500
h = int(sys.argv[3]) if len(sys.argv) > 3 else 300
win = Gtk.Window(title=title)
win.set_default_size(w, h)
win.add(Gtk.Label(label=title))
win.connect("destroy", Gtk.main_quit)
win.show_all()
Gtk.main()
