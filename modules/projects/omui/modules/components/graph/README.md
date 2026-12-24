# omui.ui.graph

Graphs edited by hand: nodes with ports, edges between them, a layered layout, selection, pan and zoom through omui.ui.canvas's camera, and the keyboard, every gesture one action of the person's (`graph_editor`).

```cpp
import omui.ui.graph;

// A state machine's states: nodes without `at` are laid out by layers along the flow.
Value states = Value{}.set("nodes", Value::List{Value{}.set("id", "idle"), Value{}.set("id", "hover"), Value{}.set("id", "pressed")})
                      .set("edges", Value::List{Value{}.set("from", "idle").set("to", "hover"), Value{}.set("from", "hover").set("to", "pressed")});
Element editor = graph_editor({.id = "states", .flow = "right", .graph = states});
editor.on("edited", [](const Value& v) { save(v.get("graph")); });
editor.on("opened", [](const Value& v) { open(v.get("item")); });   // a double click: go into the node
```

**Why a package of its own (D-99).** The dependency it isolates: the infinite canvas's camera (omui.ui.canvas: pan, zoom about a point, fit) and the layered layout, which a state machine's designer, a node network's editor and an application's flow chart share; the applications that draw no graphs do not carry them.

- **The model.** `graph::Graph` is nodes (`id`, `label`, `kind`, `at`, `size`, `inputs`, `outputs`, `locked`) and edges (`from` and `to` as `node` or `node.port`, `label`). `graph::read` and `graph::write` turn a `Value` into a graph and back, a problem coming with its place (`edges[2].to: there is no node "b"`). `graph::layered` places the nodes by layers (Sugiyama's frame: cycles broken by a depth-first order, layers by the longest path, an edge across layers through a point on each, barycentres swept down and up keeping the fewest crossings, each node pulled towards its neighbours with the order and the gaps kept) — the same places on every platform. `edge_curve` is the cubic an edge is drawn along, from its output's port to its input's.
- **What it shows.** Dots at the snap's spacing, each edge a curve with an arrowhead and its label, each node a raised box with its label, a stripe for its `kind` and its ports (outputs filled). While the application gives no view (`x`, `y`, `zoom` as they default) every node is shown, no larger than life; the first press, key or move of the view leaves it where it is, in `x`, `y` and `zoom`, whatever the graph becomes. Edges between the same two nodes run side by side, each to the right of the way it goes, with its own arrowhead and its label on its own side; one that would pass through a node, or goes back between ports, goes round — under the nodes across the page, right of them down it —, and a view of the whole graph holds it and its label. Across the page (`flow: right`) a layout leaves a gap as wide as the longest edge label. The chosen node or edge is in the accent; what is under the pointer is marked more lightly (a node's border, a port's halo, an edge heavier) — while an edge is drawn, where it would end —; the keyboard's has the focus ring.
- **A person edits it.**
  - A press on a node chooses it and a drag moves it (snapped to `snap`; Ctrl, Cmd on Apple platforms, held: free); a press on an output and a drag to a node or one of its inputs draws an edge; a press on an edge chooses it; a double click on a node tells `opened`. A drag on the background pans, the wheel zooms about the pointer.
  - **The keyboard.** Tab and Shift+Tab go from node to node in reading order (past the ends the page's order goes on); the arrows nudge the chosen node by the snap (Shift fourfold); Enter tells `opened`; Delete removes the chosen node (its edges with it) or edge; `0` fits the view, `+` and `-` zoom about its middle; Escape chooses nothing.
  - One drag, one nudge, one key is one `perform`: one entry of the window's history, and undone it puts back the very value it replaced.
- **An agent edits it** through the same actions (`move_node`, `add_node`, `remove_node`, `connect`, `disconnect`, `relabel`, `layout`, `set_graph`, `nudge`, `delete_selected`, `select`, `next_item`, `previous_item`, `zoom_by`, `pan`, `fit`) on the node, or on an item: every node (`<id>/node.<node>`) and edge (`<id>/edge.<edge>`) is a node of its own with its name, its place and `move_to`, `nudge`, `connect`, `rename`, `remove`, `activate`.
- **Events.** `changing` while a gesture is under way (one a frame at most), `edited` once for each edit made, by whoever made it, with the graph as it now is, and `opened` when a node is opened (not `activated`: a view document gives that name to a node's own activation, its one verb).
- **No document, no history, no animation.** It holds the graph its `graph` property gives it and writes the edited one back; the history is the window's (S-12). It draws state only.

## Agent surface

The part of the graph editor an agent reaches (the package is `agent = { part = "omui.agent" }`: the application's interface is its subject).

- **Subject and addresses.** The node `<id>` (role `canvas`) and its items: `<id>/node.<node>` (role `group`) and `<id>/edge.<edge>` (role `link`). The `selected` property holds the same addresses.
- **Observation.** The node's value is the graph as data (`graph::write`); its description counts the nodes and edges and says the flow, or names a `graph` that did not read with the place. A node's item says its kind, how many edges come in and go out and its place, and stands where it is drawn; an edge's says its two ends.
- **Operations and effects.** All `reversible`, each with its inverse in the window's history: `move_node`, `relabel` and `nudge` by the values they replaced; `add_node`, `remove_node`, `connect`, `disconnect`, `layout` and `set_graph` by `set_graph` of the graph before (what takes them back to the byte). The view's `zoom_by`, `pan`, `fit` and the choosing `select`, `deselect`, `next_item`, `previous_item` change no graph. The arguments of an action are all required (the contract's); `delete_selected` works from the choice. A `locked` node refuses an edit, naming the node; a `disabled` editor refuses every edit.
- **Causes.** A gesture is one `perform` of the person's, an agent's request is the agent's action: the journal tells which; `edited` carries what was made and where.
- **Preview and time.** `describe` and a dry run of an action state what it would make; nothing here depends on time.
- **Budgets and tiers.** Drawing is a path per edge and a box per node, the labels shaped once a text; the layout is O(layers × edges²) for its crossing counts, for the graphs a designer holds (hundreds of nodes). No frame budget is measured for it yet: it belongs to the integration in Meng Studio's state machine designer (DS2).
- **What it cannot do.** Route edges round nodes (an edge is one cubic between its ports; a long edge's layout points place the nodes, not the curve); group nodes into containers (a designer shows a compound state by going into it on `opened`); edit a document it does not hold (the designer maps its document to `graph` and an edit back).
