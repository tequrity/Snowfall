// Usage (via org.kde.KWin /Scripting loadScript): moves windows by title for the smoke test.
// Placeholders replaced by the caller: __TITLE__, __X__, __Y__
for (const w of workspace.windowList()) {
    if (w.caption === "__TITLE__") {
        const g = w.frameGeometry;
        w.frameGeometry = {x: __X__, y: __Y__, width: g.width, height: g.height};
    }
}
