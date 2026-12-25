# Behaviours of a canvas

What a canvas does beyond panning and zooming, and how a behaviour is written as data (`omui.ui.canvas.kit`).

What a canvas does beyond panning and zooming (module `omui.ui.canvas.kit`): behaviours a canvas names in its `behaviors`, and declarative ones, statecharts in `*.behavior.xdef.ts` run by C++.

```cpp
import omui.ui.canvas.kit;

omui::register_canvas_kit();
omui::canvas({.id = "board",
              .behaviors = std::vector<std::string>{"select", "drag", "resize", "snap:grid", "connect", "grid", "minimap", "delete"},
              .scene = "wall",
              .on_moved = [](double dx, double dy, std::vector<std::string> keys) { save(keys); }});
```

| Behaviour | A person | An agent (the node's actions) | Tells |
|---|---|---|---|
| `select` | a click chooses a node, ⇧ adds or takes out, a click on the background clears; a ⇧-drag on the background draws a marquee (`select:marquee`: any drag); Esc clears, ⌘/Ctrl-A chooses what is in view | `select` (adds), `deselect` | `selection_changed` |
| `drag` | drags a node — by its title bar when its kind has one — and the rest of the selection with it; a click on a chosen one chooses it alone; Esc puts everything back | `move_to` {x, y} | `moved` |
| `resize` | eight handles on the one chosen node; ⇧ on a corner keeps its proportions; no side passes the other (8 px on screen at least); Esc puts it back | `resize` {width, height} | `resized` |
| `snap` | a dragged or resized node's edges and centre meet those of the nodes in view within 6 px, with guides; `snap:grid` also meets the grid's lines, `snap:20` every 20 units | — | — |
| `connect` | ⌥-drag from a node to another connects them | `connect` {to}, `disconnect` {to} | `connected`, `disconnected` |
| `grid` | lines under the nodes, a cell 16–32 px at any zoom, every second one stronger, the finer ones fading in (`grid:40`: the base spacing) | — | — |
| `minimap` | the whole scene in a corner (`minimap:top-left` …), the view outlined; press or drag in it to go there | — | — |
| `delete` | Delete or Backspace removes the selection | `delete` (irreversible: its answer is `yes`) | `deleted` |

Presses are offered from the highest priority: minimap 100, resize 60, connect 50, drag 40, select 30; a declarative behaviour states its own.

**The built-ins are behaviour files**: select, drag, resize, connect and minimap are [`behaviors/*.behavior.xdef.ts`](../modules/components/canvas/src/kit/behaviors) — their gestures as statecharts (drag's press, travel, click, Esc and commit; select's taps, keys and marquee) — carried in the program as their JSON (`world::drag_behavior` …) and compiled with a **native part**: what is not a gesture stays C++ and is reached from the file as operations (`grab`, `drag_held`, `put_back`, `commit_held`; `marquee_from`, `marquee_to`; `hold_handle`, `resize_to`; `connect_from`, `connect_over`; `hold_map`, `view_at`) and fields (`handle`, `panel`), with the drawing reading the behaviour's state (the marquee while in `marquee`, the preview while in `connecting`, the held map while in `held`) and the nodes' actions. So an agent reads a built-in's gesture as it reads any behaviour's — its states on the canvas's node, its steps on the record. The native part belongs to the name: a file that defines `drag` again keeps its operations and fields, so a built-in's gesture is changed the way any behaviour's is. snap, grid and delete have no gesture of their own and stay C++. Their drawing is pinned (kit_test): every frame of a click, a drag with snapping, an Esc, a resize, a connection, a marquee and the minimap is the C++ one's, but for the minimap after its release, now drawn again at once.

## Declarative behaviours

A statechart as a TypeScript data module. The kit reads the JSON it evaluates to, loaded with `world::load_behaviors(json, file)` (the build embeds it: `omui::build::behaviors`) or `world::load_behavior_file(path)` (a `.behavior.xdef.json`), and then named like any other:

```ts
// group-drag.behavior.xdef.ts
import { defineBehavior } from "omui/define";

export default defineBehavior({
  "group-drag": {
    on: "canvas",
    initial: "idle",
    priority: 45,
    states: {
      idle: { on: { pointer_down: { when: "hit != null && hit.kind == 'label'", to: "dragging", do: ["capture()", "select(hit.node)"] } } },
      dragging: {
        on: {
          pointer_move: { do: ["move(hit.node, delta.world)"] },
          pointer_up: { to: "idle", do: ["commit('group.moved', {'key': hit.node, 'dx': travel.world.x})"] },
        },
      },
    },
    actions: {   // what it adds to a node's actions
      nudge: { when: "node.kind == 'label'", args: { dx: "f64", dy: "f64" }, do: ["move(node.key, {'x': args.dx, 'y': args.dy})"] },
    },
  },
});
```

- **Events**: `pointer_down`, `pointer_move`, `pointer_up`, `pointer_cancel`, `tap`, `key`. Each maps to a transition or a list of them; the first whose `when` holds is taken. A transition may go `to` a state and `do` operations (without `to` it is internal: nothing is exited or entered); states may have `entry` and `exit` operations, and `at: [x, y]`, their place in a designer's graph, which nothing at run time reads. A press is the behaviour's only if a `pointer_down` transition does `capture()`.
- **A statechart**: a behaviour compiles to an `mlibs.statechart` chart and an action table, and runs on the kernel's `Run`. A state may have `states` (with its `initial`), or be `parallel: true` (every child a region, each answering the same event); a state's `on` holds in its children too, the innermost first. An event writes its record (the fields the conditions read) and takes one step; the operations run in the order the run's effects give: exits (deepest first), the transitions' own, entries (SCXML's).
- **Conditions are the chart's inputs**: `when` reads the event's fields — `hit` and `over` (whether there is one; `hit.kind`, `hit.node`, `hit.title`), `pointer`, `press`, `delta` and `travel` (`.x`, `.y`, `.world.x`, `.world.y`, `.button`, `.clicks`), `mods.*`, `key`, `size(selection)`, `zoom` — and the variables `vars` declares (`vars: { tool: "choice(pan, draw)", step: "number", on: "boolean" }`, written by `set`). A text field is a choice among the names it is compared with (a key's name checked against omui's keys). Comparisons combined with `&&`, `||` and `!` lower to the chart's terms; arithmetic, `min`, `max`, `clamp` compile once to a predicate. Anything else — `state`, an undeclared variable, a list, a function of strings — is refused when the file loads, at its line, with what to write instead.
- **Its Agent face**: the canvas's node states each declarative behaviour's active states (the innermost of each region) in the vendor property `omui.behaviors` (`{"group-drag": ["dragging"]}`), so an agent reads a gesture under way without the pixels. What a behaviour does with an input goes to the interaction recorder under the input's cause, as `behavior` — its transitions with their conditions and the operations they ran (`group-drag on pointer_down: idle → dragging (when hit != null && hit.kind == 'label'); capture(); …`) — so `ui.timeline` lists it and `ui.explain` puts it beside the press; a change of state is kept with the actions, a step inside a state with the pointer's moves. A behaviour is a function of its input: a recorded drag (`ui.record`) replayed in a fresh instance gives the same scene to the byte and the same steps.
- **Names** an operation's arguments read: `pointer` and `press` ({x, y, world: {x, y}, button, clicks}), `delta` (since the last event) and `travel` (since the press), `hit` (what the press hit: {node, kind, title, inside} — `inside`, the keys of the nodes lying wholly on it, so a frame drags what is on it) and `over` (what the pointer is over now), `mods` ({shift, ctrl, alt, meta, mod}), `key` (`"Escape"`, `"A"`), and always `selection`, `zoom`, `vars` (what `set` remembered; `vars.args` is what follows the name in `behaviors`) and `state`. An action's expressions read `node` ({key, kind, x, y, width, height}) and `args`.
- **Operations** (`world::behavior_operations()`): `capture`, `move`, `move_to`, `resize`, `raise`, `select`, `add_to_selection`, `toggle_selection`, `clear_selection`, `connect`, `disconnect`, `remove`, `commit`, `set`, `fit`, `preset`, `zoom_to`. A target is a node's key or a list of them.
- **Loaded again, it goes on**: the same file loaded a second time replaces the behaviour under its name everywhere at once. A canvas running it takes the new chart at its next event, never amid an event's operations, and carries the run over: the active states and the variables the new chart still has are kept, so a drag under way stays under way; a state that is gone gives way to its parent's initial one, without running its operations. A file that does not compile changes nothing.
- **Checked when it loads**: every key, state, event, operation, its number of arguments, every function and name in the expressions, the types of an action's arguments, and that an irreversible action states its answer. A file with a problem registers nothing; each problem has its line and column in the JSON and, where one is near, the name meant (`did you mean `pointer_down`?`). `world::check_behaviors(json, file)` does the same and registers nothing; a problem also has its JSON pointer.
- **Designed as a tree**: `omui.ui.canvas.design`'s subject `behavior` reads and changes a file by its nodes (`note/note/states/held`, `note/note/transitions/2`), and Meng Studio's state machine designer draws it as a graph through that subject.
- Nothing runs a script: the expressions are evaluated by C++ (`omui.expr`), so the per-frame path stays native; `commit` is where scripts hear of it.

## Conformance and cost

`tests/kit_test.cpp` runs every registered behaviour — canvas-kit's, with and without arguments, and a declarative one — through the behaviour CTS: 120 seeded random gestures, clicks, keys and wheel turns, a cancel mid-drag; the same input twice must leave the same scene; every node's item passes the specification's checks; every action offered is called with arguments of its declared types (and its answer); when the canvas lets the behaviour go, its images go too.

`tests/bench` `canvas-kit/drag-100k`: ten chosen windows of 100,000 dragged every frame with select, drag, snap, grid and minimap on — about 0.26 ms a frame at p95 (budget 1 ms). The minimap is drawn as one image made through difference arrays (the nodes plus the pixels, whatever their sizes), in passes of 12,000 nodes a frame, at most ten times a second while the scene changes; the scene keeps its bounds across moves inside them.
