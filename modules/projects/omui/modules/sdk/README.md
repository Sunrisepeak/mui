# omui.sdk

The SDK's umbrella: `import omui;` gives an application the runtime (signals, views, immediate mode, semantics, the agent endpoint), expressions and view documents, the base components, the hosts and `omui::run`, which shows an application on the desktop, in the page or on Android, or runs it headless for tests and agents ([src/openmui.cppm](src/openmui.cppm)).

| Part | Label | |
|---|---|---|
| the umbrella, `omui::run`, the development host's transport | stable | re-exports omui's packages (`reexports` in the manifest) |
| runtime generation (`src/generate/`, module `omui.generate`) | preview | below |
| Android's host | preview | `lower` in the manifest |
| the terminal's host (`--terminal`, [omui.host.terminal](../host/terminal): the application in a terminal's character cells) | preview | `lower` in the manifest |
| `mlibs.compose` (the slots this package installs at and reads) | preview | `lower` in the manifest |
| the templates (`templates/`: app-ts, app-cpp, app-terminal, component, native, theme) | stable | `omui new NAME [--template T]` is `mcpp new NAME --template omui.sdk:T`: this package's archive carries them |

What an application carries is its **world**, a feature of this package ([`mlibs.compose`](../../../../base/compose), D-220): `full` (the default: everything), `app`, and `lean` (the core and pixels). An application writes nothing and has `full`, or one line — `omui.sdk = { …, default-features = false, features = ["app"] }` — or its own choice of capabilities (`features = ["lean", "accessibility-bridge"]`); `omui dev` builds a C++ application with `full` whatever the line says. Each capability is one additive feature a world implies, and the build program writes the unit that installs its provider (`build.mcpp`, through `mlibs.build.compose`); one not installed is not in the program. Today's capabilities: `terminal` — the application in this program's terminal (`--terminal`, [omui.host.terminal](../host/terminal): the same view in character cells, keys, mouse and paste, the agent endpoint), in no world: an application with a terminal face names it (`features = ["terminal"]`), and without it `--terminal` says how to have it; `shaping` — text shaped with fonts ([mlibs.text.harfbuzz](../../../../content/text/harfbuzz) at mlibs.text's slot `mlibs.text.shaper`), in every world (`lean` implies it); without it text has no faces and takes no room, and `--terminal` measures in cells whatever is installed; `generate` — runtime generation (below; module `omui.generate`), in `full` alone: an application that asks for it in a program built without it runs, and says what it lacks (0.76 MB of example 01); `agent` — the application's agent surface ([`omui.agent`](../agent): the endpoint agents talk to it through, its SVG and PNG captures), in `app` and `full`; without it the program serves no agent, has no captures, no background tasks, and `--replay` is refused saying how to have it (1.19 MB of example 01); `gpu` — the GPU path of a desktop window ([`omui.host.sdl3.gpu`](../host/sdl3/gpu): SDL_GPU's device and mrender's renderer), in `app` and `full`; without it the CPU renderer draws every frame, as on a machine without a GPU, and effect files are not loaded; `accessibility-bridge` — the platform's accessibility service ([`omui.accessibility.bridge`](../accessibility/bridge): AT-SPI, NSAccessibility, UI Automation through AccessKit), in `app` and `full`; without it accessibility is not served, as on a platform without a service. Example 01 loads 18,088 KiB as `full`, 17,307 as `app`, 13,154 as `lean` and 12,676 as `minimal`. Beside the worlds and the capabilities are the **reductions**, each off by default and named by the application that wants it: `no-gamepad-hidapi` leaves out SDL's HIDAPI game-controller drivers on the desktop, the platform's own joystick input staying (241 KB); `software-present` leaves out SDL's accelerated 2D back ends, so a program drawing with the CPU presents through the window's surface, without the display's acceleration (235 KB of `full`; a program the GPU path draws loses nothing). A reduction takes away, so no world implies it — it would pass up the chain to `full` — and `omui dev`'s `full` cannot add it back: write reductions on the line a release is built with. `no-aat-text` leaves out HarfBuzz's Apple (AAT) shaping and vertical layout, for a program whose faces carry OpenType layout and whose text runs horizontally (9.9 KiB of the site's first half, 22.8 KB of its program sent; the documents reader and the site take it); a face that has only AAT tables would be shaped without them. `minimal` is `lean` with every reduction.

## The application's bar

`AppSpec::bar` is the application's top bar (a `View`, beside `view`). An application that has one is shown with a frame of its own: the bar is the title bar, the window's buttons stand over the room it keeps for them, its empty parts move the window, and what can be operated in it is operated ([window components](../components/base/src/window/README.md)). `--window native` gives the system's frame, with the bar as the first row of the content and no window buttons; so do a terminal, a headless run and a host that cannot frame a window. On the Web the bar is the first row of the content. The title stays the window's accessible name.

```cpp
app.bar = [] {
    return omui::row({.align = "center"}, {omui::box({.width = omui::derive([] { return omui::window().room_start(); }), .shrink = 0.0f}),
                                           omui::text({.id = "name", .text = "Notes"}),
                                           omui::box({.width = omui::derive([] { return omui::window().room_end(); }), .shrink = 0.0f})});
};
```

The two boxes that keep the room must not shrink (`.shrink = 0.0f`): in a narrow window the rest of the bar gives way, not the room under the buttons. A bar laid out by a view document takes the room from a map signal the application provides: a signal declared `{"type": "map", "provided": true}`, given `omui::window().bar_room` by `LoadOptions::provide`, read as `room.start` and `room.end`.

## Agent surface

The packages it re-exports are reached as each says; runtime generation through [omui.agent](../agent)'s `generate.*` catalog.

## Runtime generation (`omui.generate`, preview)

Runtime generation as an application ships (D-144, convergence plan W5): interface an Agent makes while the application runs, put into the surfaces the application declares.

A draft goes through stages, each asked for and each readable — draft → validated → prepared → previewed → committed. A commit is a version of its surface that undo takes back; versions are kept on disk and checked again when the application starts. How open it is (off, data, limited, all) is the developer's in `omui.config.ts`, narrowed by the user's settings and the session (openas). `:a2ui` reads A2UI's server messages as one input format: a stream's surfaces drafted and committed as they come.

The design is shown in place too (G8, D-253): an application that ships a replay of how it was designed (`replay@1`, which `design.history.export` writes; `omui.config.ts`'s `generation.replay` names it) plays it in itself — `generate.replay`, or the person on its card (Pause and Play, a timeline of the steps they scrub — `timeline`, each step's caption its words — Close), plays, pauses, goes to a step and stops; each step's scripts run as an edit runs, under the step's caption, who made it and how far the design has come, its maker shown at what the step built (a note at the step's node, which the agent's presence draws: D-160) (`Replayer`, the slot `generate.replay`), and at the end, or stopped, the application is as it ships. Its course can lie on the application's own shape (`generation.replay: { file, course }`, `course` a path's id): where a step's interface has that path, the steps are on it where it is drawn — the site's progress goes round its O — and the card has no line of its own. It is the application's own, shown whatever generation's openness.

An agent at work is shown over the application in a window (D-160): where the agent surface is built in, the desktop and the page's hosts mount `agent_presence` at `omui.presence` (`AppSpec::agent_presence`, on by default), taking no pointer — the agent's frame at the node it acts on, its name and what it says, coming in and carried from node to node by the style's motion. A headless run leaves it out (its pixels are the application's); a replay uses the host's when there is one.

Its operations are the `generate.*` catalog, [omui.agent's generate.ops.xdef.ts](../agent/generate.ops.xdef.ts) (the catalogs an application's endpoint describes live there, beside the protocol's and Live Design's); `Generation` implements them on an application's runtime.

Part of the SDK (`src/generate/`, module `omui.generate`), not of [omui.agent](../agent): generation takes view documents ([omui.viewdoc](../viewdoc)); the endpoint takes none. Held together they made the endpoint depend on documents and documents' tests on the endpoint (red list 44).

```sh
mcpp test -p omui.sdk generation_test
```
