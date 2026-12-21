# components

openmui's components (`omui.ui.*`), contract-first: each `*.contract.omui.toml` generates the C++ partition and the TypeScript binding; the behaviour is C++ over the runtime's public API.

| Package | |
|---|---|
| [base](base) | The core components: button, toggle, checkbox, slider, text box, …; beside them, modules of their own in the same package: the framework's window frame ([`omui.ui.window`](base/src/window): shadow, edge, title bar, caption buttons) and liquid glass ([`omui.ui.liquid_glass`](base/src/liquid_glass): thick transparent material over its backdrop, groups that merge like drops) |
| [canvas](canvas) | The infinite canvas: a columnar scene, a grid index, a double-precision camera, tiers of detail; its behaviours (selection, dragging, snapping, minimap, statecharts) inside it |
| [curve](curve) | Curves edited by hand: keys with the easing to the next, the Bézier handles of each easing, several curves, zoom, snapping and the keyboard; an editor's curve and an application's easing picker |
| [viewport](viewport) | A 3D scene seen from an orbiting camera, a grid, outlines and handles that move, turn and scale the chosen object, a click that names the object that drew a pixel; every gesture one action |
| [graph](graph) | Graphs edited by hand: nodes with ports, edges between them, a layered layout, selection, pan and zoom through the canvas's camera, the keyboard; a state machine's designer and a node network's editor |
| [manipulate](manipulate) | Direct manipulation of boxes: handles, snapping to edges and centres with guides, align and distribute, a marquee; every gesture one action |
| [markdown](markdown) | Markdown as semantic nodes: links with external effects, tasks, code, tables, streaming |
| [timeline](timeline) | The timeline every editor shares: tracks of clips, a ruler and a playhead; moves, trims, splits and removals by pointer, keys or agents, every edit undone exactly |
