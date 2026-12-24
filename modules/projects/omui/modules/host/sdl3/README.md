# omui.host.sdl3

openmui on the desktop, through SDL3 (`compat.sdl3` from mcpp-index):

- a window at the display's scale (logical pixels everywhere above the host);
- mouse (click counts, capture), touch, wheel (notches and trackpad pixels),
  keyboard (layout keycodes, so shortcuts follow the layout; Command is the
  primary modifier on macOS), text and input methods (the preedit drawn by
  openmui, the candidates at the caret);
- gamepads, plugged in and out while it runs, through SDL's mapping
  database to the spec's standard set (§6.1: south/east/west/north,
  shoulders, triggers as axes and buttons, d-pad, sticks; the dead zones by
  `GamepadReader`; the device's events released before it goes), started
  once the application takes their input (a component type that says
  `gamepads`, a `gamepad_*` handler, `Runtime::want_gamepads`): until then
  no devices are watched, and where the system gives SDL no notice of them
  (no `/dev/input`) the idle loop is not woken every three seconds to look;
- the system clipboard and cursors (an I-beam over text fields);
- frames drawn by the GPU renderer into the window's swapchain (omui.rhi on
  SDL_GPU) when the machine has a GPU, else by the CPU renderer and streamed
  into a texture — presented only when the display list changed; while the
  device is still being made the CPU draws the first frames, and the device
  takes over when it is ready (UI9);
- a loop that sleeps until an event, the next timer or an agent's request
  (`Desktop::wake` from other threads), and paces animation by vsync;
- the agent endpoint (`openmui.tree@0.1`), with capture of the shown frame.
- the platform's assistive technology served the tree (`omui.accessibility`:
  UI Automation, NSAccessibility, AT-SPI), its adapter attached before the
  window is first shown; what a screen reader asks is performed between
  frames as the person's input (`DesktopOptions::accessibility`);
- the person's appearance and motion as the system says them, read when the
  window opens and followed while it runs (`DesktopOptions::follow_system`, on
  by default): a dark appearance is `Runtime::dark_preferred` — a theme that
  follows it (omui.theme's schemes, an application's `dark_theme`) turns with
  the system —, less motion adds to `reduce_motion`; where the system says
  nothing, light and full motion;
- the window opened where it is asked to be (`DesktopOptions::position`, the
  system's screen coordinates), else where the system places it.
- a window without the system's frame (`DesktopOptions::Frame::framework`,
  D-75): the interface draws its frame and title bar, and the system still
  moves, resizes, snaps and closes it (below).

```cpp
import omui.host.sdl3;

int main() {
    omui::Desktop d({.title = "Notes", .app = "org.example.notes"});
    d.mount("main", notes());
    return d.run();
}
```

## A window without the system's frame

The interface draws the frame ([`window_frame`](../../components/base/src/window), an application's own bar
in its title bar) and says what lies under a point (`window_area_at`); the system does the rest.

| | Linux X11 | Wayland | Windows | macOS |
|---|---|---|---|---|
| window | borderless: opaque and square where a device may draw it, else see-through (a visual with alpha) | borderless: opaque and square where a device may draw it, else see-through | borderless; the system's shadow and corners kept (a one-pixel DWM frame) | the system's style, its title bar clear over the content, its three buttons hidden |
| move, edge resize | the system's (`_NET_WM_MOVERESIZE`) | `xdg_toplevel` | the system's hit test | the system's |
| double click on the bar | the host: two presses the window manager took, close and soon; the move asked by the second is called off (`_NET_WM_MOVERESIZE_CANCEL`) | the interface's own, where the press reaches it | the system's | the system's |
| right click on the bar | the window manager's menu (`_GTK_SHOW_WINDOW_MENU`) | `xdg_toplevel`'s menu | the system's | none |
| maximize button | — | — | answered as `HTMAXBUTTON`: snap layouts | — |
| shadow and snapping | opaque: the compositor's shadow. Transparent: the interface's, `_GTK_FRAME_EXTENTS` (the frame is snapped, not the shadow; none when maximized or tiled; none without a compositor) | the compositor's | the system's | the system's |

Linux X11 is run here; Windows and macOS are written to their documented interfaces and not run
(`docs/release.platforms.xdef.json`, `own-frame`).

**The frame's look does not take the device away** (D-187). Where a device may draw, a window with the
interface's frame is opaque and square by default, with a one-point line and the compositor's shadow, and the
device draws it. Its corners and shadow are kept where no device may draw (`renderer = cpu`, a program without
the GPU path) and where the program asks for them (`DesktopOptions::transparent_frame`). On X11 such a window
is see-through by its visual alone (32 bits, with alpha), not by SDL's transparent flag: SDL chooses that
visual for OpenGL windows alone, and its GPU device refuses the windows it made transparent
(SDL_ClaimWindowForGPUDevice, SDL 3.4.18). So the device draws it too, premultiplied, and the compositor blends
it (measured on an RTX 4080 under GNOME Shell: corners and shadow right, a 640x400 frame 0.1 ms). On Wayland
SDL's device cannot claim a see-through window: the option leaves it opaque there.

## A window made larger

A window being made larger never shows an area nothing has drawn (design §8.9):

| | what holds it |
|---|---|
| X11 | the window manager's resize handshake (`_NET_WM_SYNC_REQUEST`, an XSync counter): it shows a new size once the frame of that size has been presented. SDL answers it only for OpenGL windows, so the host does. And for a size changed without asking: the server keeps the old picture at the top left (bit gravity) over the theme's ground (the window's background pixel). The window's surface SDL makes anew for the new size is blank: it is not sent before a frame is in it |
| Wayland | the protocol: a window has a new size when the client commits a picture of that size |
| Windows | not written: frames are to be drawn from inside the system's modal size loop (an SDL event watch), over a background brush of the theme's ground |
| macOS | not written: the layer presents with the transaction (`presentsWithTransaction`) while the window is resized live |

`framed_window_test` (in [`gpu`](gpu)) holds it under mutter: the interface's and the system's frame swept by
their edges, and the width changed in steps at 30, 60 and 120 a second, the composed screen read all the while.

Frames are drawn by the GPU renderer (mrender.vector's `GpuRenderer` on an
omui.rhi device that claimed the window) into a texture the swapchain shows,
or by the CPU renderer into a surface streamed to an SDL renderer's texture —
the same pixels, which mrender.vector's tests hold together.
The GPU path is a provider's, installed at this package's slot `omui.host.sdl3.gpu`
(`omui::gpu_slot`, `GpuService`; [`mlibs.compose`](../../../../../base/compose), a preview,
`lower` in the manifest): [`gpu`](gpu) (`omui.host.sdl3.gpu`) has SDL_GPU's device,
mrender's renderer and the effect library, and `omui.sdk` installs it. A program that installs none —
an application built `lean` — draws every frame with the CPU renderer, as a machine
without a GPU does, and `renderer = gpu` is refused naming the slot and how to have
it. This package's tests draw with the CPU and hold that refusal; the device's are
the provider's (a slot's owner cannot depend on its provider).

Two reductions an application may ask for by this package's features (off by default; `omui.sdk` forwards them):
`no-gamepad-hidapi` (SDL's HIDAPI game-controller drivers) and `software-present` — SDL's accelerated 2D back ends
left out, so CPU frames are presented by SDL's software renderer through the window's surface. A program the GPU
path draws presents through SDL_GPU and loses nothing; one drawing with the CPU presents without the display's
acceleration (not yet timed on a display: only the first frame, offscreen, which is shown as before).

`DesktopOptions::renderer` says who: `automatic` (the default) uses the GPU
when the machine has one and the CPU renderer when the only device is a
software rasteriser (lavapipe, WARP), which the CPU renderer outruns; `cpu`
and `gpu` insist.

**The first frame is not the device's to wait for** (UI9, [design](../../../../../../.agents/docs/2026-11-27-gpu-window-first-frame-design.md)),
**and a window that does not need a device makes none** (UI10, [design](../../../../../../.agents/docs/2026-11-27-window-device-on-demand-design.md)).
An `automatic` window draws its first frames with the CPU into the window's
own framebuffer. The device — and the renderer's pipelines, on the same
thread — is begun only once the window's frames need it
(`DesktopOptions::device_when`, `needed` by default): the window has a
megapixel or more (every full redraw sends 4 MB to the display: 4.4–18.9 ms for
7.8 MB on this machine's X server, more than a 120 Hz frame's budget), or
three of its last ten frames in motion took the CPU more than half the
display's interval to draw and show (4.2 ms at 120 Hz). No single frame
decides it: a first frame is mostly what is done once, and one sample of it is
the machine's load as much as the window's. Why a window began its device is
an `info` record among its recent ones (`ui.logs`). The window's own
framebuffer is sent only the bands of rows that changed, so a small change
costs the CPU little however large the window. A window the CPU draws well
enough — a dialog, a form, hello — loads no driver and has none of a device's
memory or its threads' wakeups; a large one begins its device right after its
first frame, as UI9 did for every window (`first_frame` asks for that). Either
way it is made off the first frame's path, and its thread wakes the loop when
it is done. At rest (the loop asleep, no input come;
a second after it is ready where something keeps moving) the device claims the
window — about 75 ms on an RTX 4080 under X11, SDL syncing the window and the
driver making the swapchain —, the framebuffer is let go, and the CPU's frame on
screen is sent to the device's frame texture as it is (in bands of about
256 KB, so the device's staging buffer is not left written through). The two renderers are
one contract (D-184), so nothing is drawn again at the takeover; from the next
change of the display list on the GPU draws. Where a window keeps no framebuffer of its own
(macOS, Wayland: a CPU frame there needs an SDL renderer the device could not
share the window with), with effects (only the GPU draws them), or with the GPU
insisted on, the window waits for the device as before. `Desktop::gpu_pending()`
says a takeover is to come; `Desktop::gpu()` says who draws now. A device the
window cannot use (a software one, a transparent window SDL_GPU refuses) is let
go and the CPU draws on. `DesktopOptions::effects` names a directory of
`*.effect.xdef.ts` or `.json` (mrender.effect): loaded with the window, loaded again
between frames when a file in it — or a file its shader imports — changes, so
a shader saved while the program runs shows on the next frame; a file that
no longer loads is reported where it is wrong and the effect stays as it was.

**A window at rest hands its device back** (`DesktopOptions::device_rest`,
4 s; 0 keeps it): a GPU's driver keeps threads for a device and its swapchain
that wake the process about 115 times a second whether it draws or not. At rest
means no input, no motion wanted and no change shown sooner than a quarter
second after the one before, so a blinking caret or a clock is rest. The CPU
draws the list once to learn what its frames would cost and to know what is on
screen, the device's picture is read back into the window's own framebuffer —
the same pixels — and the device is let go (each component told first,
`device_leaves`). The next change is drawn by the CPU at once, and only motion
asks for the device again, as `device_when` says; wanted soon after it went,
the next rest doubles, up to ten times. Kept: a window that moves, one that
insists on a renderer, has effects or no framebuffer of its own, a transparent
one, one showing a picture drawn on the device (a world in a viewport), and one
whose frame takes the CPU more than two refreshes.

A person who acts while the device is handed back is not kept waiting for it.
The trial drawing, the reading back and the sending to the framebuffer are in
slices of 128 rows with a look for input between them: what arrives before the
device goes leaves it where it is, what arrives after stops the sending, which
the next turn finishes. The device is destroyed on a thread of its own
(`GpuService::end`, `mrender::rhi::sdl::end_async`), and the next one made
waits for it there. One step stays on the loop's thread because claiming a
window is that thread's in SDL: the driver's letting go of the window
(swapchain and surface).

Measured on the RTX 4080 (X11, screen at 120 Hz, a 1896 × 1030 list of 10,000
rows, load 55–70): 115 wakeups a second with the device, 0 in 5 s at rest (the
driver's libraries are unmapped too), the screen's pixels unchanged. Slices
0.6–1.2 ms (draw), 2–5 ms (read), 0.7–8 ms (send); the window's letting go
28–80 ms, which an event arriving just then waits for; the destruction, 58–110
ms, no longer holds the loop (with it on the loop's thread the hold was 150–430
ms). An event sent at moments of a release was answered in 6–30 ms, once 67,
against 9–13 ms for the first one after it.

**The system's appearance.** On Windows and macOS SDL reads it (`SDL_GetSystemTheme`, and its
`SDL_EVENT_SYSTEM_THEME_CHANGED`). On Linux the build of SDL here has no D-Bus (`compat.sdl3` leaves SDL's D-Bus
stack out), so it says nothing; the host reads the desktop portal's settings through
[`mcpplibs.mpal`](../../../../../base/mpal) (`mpal:preferences`, a preview): `org.freedesktop.appearance`'s
`color-scheme` for the appearance, its `reduced-motion` for motion where the portal has it, else GNOME's
`enable-animations` (its "Reduce animation"), which the portal passes on. The reading is a conversation of its
own on a thread of its own, begun when the host is made, so it runs beside the fonts, the runtime and the window
(26–30 ms from the host's making to the window open on this machine's desktop, the read never waited for); the
window's opening waits for it at most 100 ms (a portal being started by the bus) and takes it later if it comes
later. The thread then waits for the portal's `SettingChanged`, asked for by namespace only — no wakeups while
nothing changes — and a change wakes the loop, which hands it to the runtime between frames. Tests that look at
pixels turn it off (`follow_system = false`); `preferences_test` runs a copy of the test program against a portal
of its own (no display, nothing of the machine's session read), and on a person's desktop, when asked
(`OMUI_REAL_WINDOW_AT=x,y`), opens a real window there and holds what it has to what the session's portal says.

**The pointer elsewhere does not wake the window** (red 158). SDL's X11 driver asks the X server at its start for
XInput2's raw motion, raw buttons and raw touches on the root window (`X11_InitXinput2`, 3.4.18 and SDL's main):
the server then sends the program every movement of the pointer anywhere on the screen, and its loop wakes for
each, with nothing to do. SDL needs them only for its relative mode and for the cache of `SDL_GetGlobalMouseState`
(which this host does not call); a window's own input comes through its own selection. Once SDL's video is up the
host clears the root's selection for the master devices (XInput2's `XISelectEvents`, through the libXi SDL loaded
itself) and asks for raw motion again only while the pointer is locked (`Runtime`'s pointer lock, SDL's relative
mode). The fix that belongs in SDL — those events selected only while relative mode or a global mouse query needs
them — is prepared for upstream; until it is released, `compat.sdl3` could carry it as a patch of its own build, and
the host's clearing would then be left out. `root_motion_test` holds it on an X server of the test's own
(`OMUI_TEST_X_DISPLAY`, an Xvfb whose pointer it moves).

SDL's headers appear only in `src/native/sdl.cpp`. Tests run on SDL's
offscreen video driver with software rendering: what the window shows is read
back and compared with the CPU frame; input is synthesized into SDL's queue
and goes through the same translation as a person's. On the machine's GPU
(lavapipe in CI, Metal on macOS; required with `OMUI_REQUIRE_GPU=1`) the
swapchain shows the GPU frame, and an effect's shader edited while the window
runs shows on the next frame — 167 ms from the saved file to the frame on the
Linux CI machine, under the 500 ms M4 asks for (the test measures it).

## Windows (OM1)

A program has one window, or several. The `Desktop` is the process's host and owns its windows; each is a `DesktopWindow` with a runtime, a semantic tree, a device and an agent endpoint **of its own**: nothing a person or an agent does in one is seen by another's interface. What a program with one window writes (`d.mount(...)`, `d.run()`) is the first window's, as it always was.

```cpp
omui::Desktop host({.title = "Workbench", .app = "org.example.studio"});
host.mount("main", workbench());
auto palette = host.open_window({.name = "palette", .title = "Palette", .size = {320, 480}});
(*palette)->mount("tools", tools());                    // its own interface: the slot `tools` here, `main` there
auto timeline = host.detach(host.main(), "clips", {.name = "clips"});   // a region out into a window of its own …
host.attach(**timeline, "clips", host.main());          // … and back: the same slot, so the same node addresses
return host.run();                                      // until the last window closes
```

- **Windows.** `open_window` opens one at once (`WindowOptions`: name, title, size, position, resizable, parent, modal, and what it says over the first window's frame, theme, renderer, background). `windows()`, `window(id)`, `window(name)`, `focused()` find them; `window_of(slot)` finds the window that shows a slot. A closed window's pointer is good until `on_window_closed` has been told of it (the application re-docks what it showed).
- **Input and focus per window.** The system's events go to the window they are for (SDL names it: the pointer's, the keyboard focus's); what names none — the appearance, a gamepad — to the window with the focus, else the first; the program's quit to every window. Each runtime has its own focus, hover, pointer capture and text input; `synthesize` on a window queues events *for that window*.
- **A window's own `window()`.** `omui::window()` — what a frame component reads of its window (`window.state`, `is_active`, the framework-drawn frame) and what `window.close`, `window.minimize` act on — is the window of the interface being run: the host runs each interface under a `WindowScope`, so two windows do not share one state.
- **Children and modal windows.** A window with a `parent` closes with it and, where the system has the notion (SDL's window parents: Wayland's xdg_toplevel parent, macOS's child windows, Windows' owned windows), stays above it; `modal` makes the parent take no input until it closes. A window without a parent is a window of its own: closing the first leaves it, and the program ends with the last.
- **Detach and dock.** `detach(from, slot, options)` moves the view mounted at a slot into a window opened for it — mounted there at the *same slot name*, so a node's address in its window (`clips/clip.3`) is unchanged — and unmounts it from `from`; `attach(from, slot, to)` moves it back (or to any window) and closes the window it leaves empty. What the view shows is the application's (its signals), so it carries over; focus and scroll inside it begin again.
- **Frames.** Each window draws on its own device (the GPU's, or the CPU's frames into its own framebuffer: UI9, UI10 per window) and is presented in its turn. The loop sleeps only when every window can, and wakes at the earliest of what they wait for; a window with nothing to do is not run while another moves (a posted task, an agent's request, an event, a due timer or a screen reader wakes it). Every window draws its first frames with the CPU while its device is made on a thread of its own (UI9, UI10), the devices of several windows made one at a time: `mrender.rhi.sdl` takes a lock around SDL's making and ending of a device, because SDL loads its Vulkan loader by a handle and a count with no lock of its own, and two devices made at once raced there — the later was told `No supported SDL_GPU backend found!`, every run on this machine's NVIDIA driver under X11. Several windows animating on one display: each presents at the display's rate (see the pacing figures in the platform table).

Android and the Web have no windows of a program's own: they show regions (one surface), and say so.

### Agent surface

- **Subject and addresses**: the interface, `ui` (`openmui.tree@0.1`), **one endpoint per window**: `<app>` for the first window, `<app>.<name>` for the others (the name is the window's: 1–32 of a-z, 0-9, `_`, `-`; `w<id>` when it gave none). A node is its id path inside its window (`clips/clip.3`); the window is the endpoint it is asked of. Endpoints of one process share `app`.
- **Observation**: each endpoint's `ui.snapshot`, `ui.find`, `ui.capture` … are that window's, exactly as for a program with one window; `Desktop::windows()` and the endpoints' descriptors (`omui::agent::list()`, the same `app`) are the list of windows. Where a region lives is `window_of(slot)`; the slot's name does not change when it moves.
- **Operations and effects**: the window's own operations — `window.close`, `window.minimize`, `window.toggle_maximize`, `window.fullscreen`, `window.frame` — act on the window whose endpoint asks (reversible); opening and detaching windows is the application's code (`open_window`, `detach`), reached by an agent as the application's verbs, with the application's effects.
- **Control**: input an agent gives through a window's endpoint is that window's own input (`DesktopOptions::agent_input`, decided as its requests); it goes to that runtime's focus and nowhere else.
- **Causes**: each runtime's own recorder: `ui.timeline` and `ui.explain` of a window tell what happened *in it*; a region docked from one window to another begins its record again in the new one (its signals' causes are the application's).
- **Preview and time**: each window's clock is its runtime's; the host steps them together (one loop), so two windows of a program are never a frame apart on the interactive clock.
- **Budgets and tiers**: a window costs a runtime, a tree, a glyph cache, and a device when its frames need one (UI10); the second window of a form is a CPU window with no GPU driver loaded.
- **What it cannot do**: a window's endpoint cannot see or act on another window's tree (ask that window's endpoint); where the system gives an application no say over a window's place (Wayland), `position` is a request and the window is where the compositor puts it; an agent cannot make a window the system's focus where the compositor refuses it.

**Label**: preview — windows are new (OM1). Verified headless on Linux x64 (SDL's offscreen driver, CPU frames): two windows' trees, input per window, children, detach and dock. Real windows, X11 and Wayland, macOS and Windows, and frame pacing with several windows: see the platform table (`docs/release.platforms.xdef.json`).
