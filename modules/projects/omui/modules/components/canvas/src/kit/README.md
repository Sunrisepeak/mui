# omui.ui.canvas.kit

What a canvas does beyond panning and zooming: behaviours it names, and ones declared as statecharts in `*.behavior.xdef.ts` and run by C++.

```cpp
import omui.ui.canvas.kit;

omui::register_canvas_kit();
omui::canvas({.id = "board",
              .behaviors = std::vector<std::string>{"select", "drag", "resize", "snap:grid", "connect", "grid", "minimap", "delete"},
              .scene = "wall",
              .on_moved = [](double dx, double dy, std::vector<std::string> keys) { save(keys); }});
```

| Behaviour | A person | An agent |
|---|---|---|
| `select` | click, ⇧-click, a marquee, ⌘/Ctrl-A, Esc | the node's selection actions |
| `drag` | a node with the rest of the selection; Esc puts all back | `move_to` |
| `resize` | eight handles; ⇧ keeps the proportions | `resize` |
| `snap` | edges and centres meet others', with guides | — |
| `connect` | ⌥-drag from a node to another | `connect`, `disconnect` |
| `grid`, `minimap` | lines under the nodes; the whole scene in a corner | — |
| `delete` | Delete or Backspace | `delete`, answered `yes` |

- Presses are offered from the highest priority until one takes them.
- The built-in gestures are behaviour files themselves ([behaviors](behaviors)); one loaded again replaces itself in place, its state kept.
- A file is checked when it loads: states, events, operations, arguments, expressions.
- Nothing runs a script: expressions are evaluated by C++.
- Every registered behaviour passes the behaviour suite: random gestures and a cancel, the same input twice leaving the same scene.

How a behaviour is written: [docs/behaviors.md](../../../../../docs/behaviors.md).
