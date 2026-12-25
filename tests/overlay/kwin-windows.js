// Lists KWin's windows (layer-shell surfaces included) into KWin's log: one "SFWIN" line each.
for (const w of workspace.stackingOrder) {
    const g = w.frameGeometry;
    print("SFWIN class=" + w.resourceClass + " x=" + g.x + " y=" + g.y + " w=" + g.width + " h=" + g.height
          + " normal=" + w.normalWindow + " input=" + w.wantsInput + " managed=" + w.managed + " special=" + w.specialWindow
          + " skipTaskbar=" + w.skipTaskbar + " skipSwitcher=" + w.skipSwitcher + " popup=" + w.popupWindow
          + " name=" + w.resourceName + " pid=" + w.pid + " layer=" + w.layer);
}
