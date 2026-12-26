# omui.ui.manipulate

Boxes moved, resized, aligned and chosen by hand over what another draws; points painted by a brush; a window's areas docked.

```cpp
import omui.ui.manipulate;

// Over a preview: the boxes of what it shows, a page to snap to, an 8-unit grid.
Element over = manipulator({.id = "stage", .items = boxes, .frame = page, .grid_x = 8, .grid_y = 8});
over.on("edited", [](const Value& v) { use(v.get("changes")); });  // [{ id, x, y, width, height }]
```

| Component | What it does |
|---|---|
| `manipulator` | Handles, snapping to edges, centres, guides and a grid, align and distribute, a marquee |
| `point_brush` | Points with a value from 0 to 1, painted by a round brush: a mesh's weights, a mask |
| `dock_area` | A window's area carried by its head to another place |
| `manipulate::` | The arithmetic alone, for boxes drawn some other way |

It holds no document and no history: a gesture is one action whose edit its owner makes, one entry of the window's history. It is a package of its own so that an application that edits no boxes does not carry it.

## Agent surface

The application's interface is its subject.

- **Subject and addresses.** The node `<id>` and one for each box, `<id>/<box id>`.
- **Observation.** The value is the boxes as data and the chosen ids; a box's value is its bounds, its state whether it is chosen or locked.
- **Operations and effects.** `transform`, `move_by`, `set_bounds`, `resize`, `align`, `distribute`, and the selection's; all `reversible`, each edit with its inverse. A locked box refuses, naming itself.
- **Causes.** The journal tells the person's gesture from an agent's request; `grab` and `released` bracket a gesture.
- **Preview.** `changing` carries what a gesture would make; a dry run states what an action would.
- **Budgets and tiers.** A step of a drag costs the box count; no frame budget is measured.
- **What it cannot do.** Rotate or skew; resize several at once; equal-spacing guides.

In depth: [docs/editing.md](../../../docs/editing.md).
