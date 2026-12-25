# Hosts

A host brings a clock, input and a surface to a runtime. Nothing below depends on one, and an application is the same under each.

| Host | Surface | Input and services |
|---|---|---|
| `omui.host.sdl3` | A desktop window, drawn by the device or by the CPU | Pointer, touch, keyboard, input methods, gamepads, clipboard, tray, notices, file choosers, assistive technology |
| `omui.host.web` | A canvas (WebGPU, WebGL2 or CPU), the tree as a hidden DOM | The page's pointer, touch, keys, input methods, clipboard; `window.omui` |
| `omui.host.terminal` | Character cells | Keys, mouse, paste, focus; the size of the terminal |
| `omui.host.android` | A `NativeActivity`'s window, drawn by the CPU | Touch, keys (Back is Escape), density, pause and resume |
| `omui.host.headless` | None: a stepped clock, pixels and PNG on demand | Injected by a test, an agent or a recorded session |

## The desktop

**One process, several windows.** `Desktop` owns them; each `DesktopWindow` has its own runtime, tree, device and endpoint. Input goes to the window it is for. `detach` moves a region into a window of its own with its node addresses kept, and `attach` moves it back. An idle window is left alone while others move, and drawn again when what it shows changes.

**Who draws.** The two renderers are one contract, so either may draw a frame.

- A window draws its first frames with the CPU into its own framebuffer. It does not wait for a device.
- An `automatic` window makes a device only when its frames need one: it is large, or its motion takes the CPU more than half the display's interval.
- At rest it hands the device back. Motion asks for it again.
- A lost device is made again; the CPU draws meanwhile. On the Web a kind of device that is lost twice as soon as it is made is given up, and what else can draws.

**A frame of its own.** With `Frame::framework` the interface draws the frame and the title bar and says what lies under a point; the system still moves, resizes, snaps and closes the window. Opaque windows keep the compositor's shadow. On X11 a window made larger shows no area that nothing has drawn: the host answers the window manager's resize handshake once the new frame is on screen.

**The person's settings.** Appearance and reduced motion are read from the system when the window opens and followed while it runs.

**Answers that come late.** A notification pressed or a chooser answered after its window closed reaches no one.

## The Web

A program is packed as a page with its first screen as static HTML in the tree's own words, which the program takes over when it is there. Fonts, shaders and a program's second part are fetched when needed; what is pressed before the program is whole waits for it. A press on the canvas is the canvas's until it is released, wherever that is.

## Writing a host

A host creates a `Runtime`, gives `frame()` its events and time, shows the display list, and answers `demand`: whether something moves, when the next timer is due. It sets `on_post` so that work from another thread wakes its loop. The headless host's tests are the suite a host's behaviour is compared with.
