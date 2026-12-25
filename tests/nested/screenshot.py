#!/usr/bin/env python3
"""Capture the nested KWin workspace via org.kde.KWin.ScreenShot2 (needs KWIN_SCREENSHOT_NO_PERMISSION_CHECKS=1
in the nested KWin's environment). Usage: screenshot.py out.png"""
import os
import sys

import dbus
from PIL import Image

out = sys.argv[1]
bus = dbus.SessionBus()
obj = bus.get_object("org.kde.KWin", "/org/kde/KWin/ScreenShot2")
iface = dbus.Interface(obj, "org.kde.KWin.ScreenShot2")
r, w = os.pipe()
meta = iface.CaptureWorkspace({"native-resolution": True}, dbus.types.UnixFd(w))
os.close(w)
data = b""
while True:
    chunk = os.read(r, 1 << 20)
    if not chunk:
        break
    data += chunk
os.close(r)
width, height, stride = int(meta["width"]), int(meta["height"]), int(meta["stride"])
img = Image.frombuffer("RGBA", (width, height), data, "raw", "BGRA", stride, 1)
img.save(out)
print(out, width, height)
