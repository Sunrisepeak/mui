# omui's packages

One row a package, with its label (`maturity`, D-189). Each package's README is beside its sources. The repository is three parts: the framework, the component library (`components/`, `omui.ui.*`) and the component works (`gallery/`); components and works use only the framework's public interface, and the framework depends on neither.

## The framework

| Package | Label | What it is |
|---|---|---|
| [omui.core](../src/core) | stable | Signals, verbs, input events, JSON, diagnostics, tasks; who may do what (openas) |
| [omui.semantic](../src/semantic) | stable | The semantic tree: snapshots, deltas, queries, actions, waits, checks, recording and replay |
| [omui.view](../src/view) | stable | The retained view runtime: elements, components, theme tokens, frames, input, actions, windows |
| [omui.viewdoc](../modules/viewdoc) | stable | View documents: checking, loading, reloading, component documents, the schema |
| [omui.expr](../modules/expr) | stable | Expressions: a CEL-compatible parser, printer and evaluator for bindings |
| [omui.theme](../modules/theme) | stable | Themes as data (`*.theme.xdef.ts`); the default, compact and style packs inside it |
| [omui.agent](../modules/agent) | stable | The agent endpoint: the tree over local IPC, JSON lines, envelopes; catalogs and their tasks |
| [omui.accessibility](../modules/accessibility) | stable | The tree served to the platform's assistive technology (UIA, NSAccessibility, AT-SPI through AccessKit) |
| [omui.accessibility.bridge](../modules/accessibility/bridge) | stable | The platform's assistive-technology service, installed by feature |
| [omui.native](../modules/native) | stable | The native-module registry: contract-typed C++ functions scripts call |
| [omui.abi](../modules/abi) | stable | The C ABI (`openmui.h`) |
| [omui.lang](../modules/lang) | stable | The script binding profile over the C ABI: script thread, views as documents, mirrored signals, handlers |
| [omui.lang.js](../modules/lang/js) | stable | JavaScript and TypeScript (QuickJS-ng): builders, signals, expressions, verbs, models |
| [omui.lang.ts](../modules/lang/ts) | stable | TypeScript's data formats, declarations and edits of builder calls (over `mlibs.ts`) |
| [omui.player](../modules/player) | stable | The player: an application's views, components and scripts, run and reloaded in place; the designer slot |
| [omui.player.cts](../modules/player/cts) | stable | The designer slot's conformance suite and its stand-in (D-314) |
| [omui.sdk](../modules/sdk) | stable | The umbrella users name (`import omui;`): the runtime, base components, default theme, `omui::run`, runtime generation |
| [omui.host.headless](../modules/host/headless) | stable | A stepped virtual clock, injected input, CPU pixels and PNG, the agent endpoint |
| [omui.host.sdl3](../modules/host/sdl3) | stable | The desktop host over SDL3: window, input, IME, clipboard, cursors, CPU or GPU frames |
| [omui.host.sdl3.gpu](../modules/host/sdl3/gpu) | stable | The desktop host's GPU path: SDL_GPU's device and mrender's renderer at the host's slot |
| [omui.host.web](../modules/host/web) | stable | The browser: a canvas, input, the page's document layer (find, select, links), the agent's tools |
| [omui.host.terminal](../modules/host/terminal) | preview | A terminal: character cells from the display list, keys, mouse and paste, the agent endpoint |
| [omui.host.android](../modules/host/android) | preview | Android: a self-drawn host in the platform's NativeActivity |
| [omui.entry.player](../apps/omui-player) | stable | The player's program for script-first applications |
| [omui.entry.launcher](../apps/omui-launch) | preview | Starts an application with the newest installed runtime that satisfies what it declares |
| [omui.cts](../modules/cts) | stable | The specification's level S: language-neutral scenarios and their pinned traces |
| [omui.reflect](../modules/reflect) | experimental | C++26 reflection: forms from structs (GCC 16) |
| [omui.cli](../apps/omui) | stable | The command `omui`: new, dev, run, build, test, agent, check, mcp |
| [omui.gen](../apps/omui-gen) | stable | The generator `omui-gen`: contracts to the C ABI, C++ partitions, script stubs, schemas, docs |
| [omui.mcp](../apps/omui-mcp) | stable | An MCP server for any running application |
| [omui.build](../../../../mcpp/build) | stable | The build plugins: contracts to C++ and script stubs, data files carried in the program, the dist-toy pack |
| [omui.devtools](../tools/devtools) | stable | `omui-devtools`: acceptance steps, evaluations, AT-SPI, README media, benchmarks, and the repositories' common commands |

## The component library

| Package | Label | What it is |
|---|---|---|
| [omui.ui.base](../modules/components/base) | stable | The core components: button, toggle, checkbox, slider, text box …, contract-first |
| [omui.ui.canvas](../modules/components/canvas) | stable | An infinite canvas and its kit: a columnar scene, a double-precision camera, tiers of detail |
| [omui.ui.curve](../modules/components/curve) | preview | Curves edited by hand: keys, the Bézier handles of their easings, several curves, zoom, snapping, the keyboard |
| [omui.ui.graph](../modules/components/graph) | preview | Graphs edited by hand: nodes with ports, edges, a layered layout, selection, pan and zoom, the keyboard |
| [omui.ui.manipulate](../modules/components/manipulate) | preview | Boxes moved, resized, aligned and chosen by hand: handles, snapping with guides, align and distribute, a marquee |
| [omui.ui.markdown](../modules/components/markdown) | stable | CommonMark and GFM as semantic nodes; links, tasks, code, tables, streaming |
| [omui.ui.timeline](../modules/components/timeline) | stable | A timeline to edit: tracks of clips, a playhead, every edit undone exactly |

## The component works, samples and examples

| Package | Label | What it is |
|---|---|---|
| [omui.gallery.markdown_wall](../../../../showcase/markdown-wall) | preview | The Markdown wall: a folder's documents on the infinite canvas |
| [omui.gallery.style_gallery](../../../../showcase/style-gallery) | preview | One interface in eight style packs, edited live and exported |
| [omui.size.terminal](../../../../tests/size/terminal), [terminal-agent](../../../../tests/size/terminal-agent) | preview | The least terminal application, without and with its agent endpoint, held to byte budgets |
| [acme.plugins](../../../../tests/plugins) | stable | A third-party package whose bindings and data files the build plugins make |
| [the examples](../../../../examples) | stable | Eleven applications, 01 to 12, each a guide's code |
