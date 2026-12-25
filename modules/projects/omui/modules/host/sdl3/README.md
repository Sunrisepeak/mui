# omui.host.sdl3

omui on the desktop through SDL3: windows, input, input methods, gamepads, the clipboard, the tray, assistive technology and an agent endpoint for each window.

```cpp
import omui.host.sdl3;

int main() {
    omui::Desktop desktop({.title = "Notes", .app = "org.example.notes"});
    desktop.mount("main", notes());
    return desktop.run();
}
```

- **Windows**: `open_window`, `detach` a region into a window of its own and `attach` it back, its node addresses kept.
- **Who draws**: the CPU for the first frames and at rest, a device when a window's frames need one ([gpu](gpu), at the slot `omui.host.sdl3.gpu`). `DesktopOptions::renderer` insists on either.
- **The frame**: the system's, or the interface's own with the system still moving, resizing and closing it.
- **The loop** sleeps until an event, a timer, an agent's request or work posted from another thread.

Features that leave something out: `no-gamepad-hidapi`, `software-present`. SDL's headers are in `src/native/sdl.cpp` alone. The tests run on SDL's offscreen driver and read back what the window shows.

Limits: Linux X11 is run on a machine; Wayland, Windows and macOS are written to their documented interfaces, and what is unverified there is marked in [docs/status.md](../../../docs/status.md). In depth: [docs/hosts.md](../../../docs/hosts.md).
