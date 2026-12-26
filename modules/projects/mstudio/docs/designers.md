# The script designers

Each is a script plugin over a subject's own operations: it writes nothing itself, and each edit is one request whose `undo` the subject answered.

A script plugin of Meng Studio's workbench (view role): the statechart an area names (`of`) drawn as a graph by omui.ui.graph's `graph_editor` — its states as nodes, its transitions as edges. It opens two kinds, each through its own subject:

| | An animation state machine | A canvas's behaviour |
|---|---|---|
| Its file | `<name>.machine.xdef.json`, hanim's `machine@1` | `<name>.behavior.xdef.ts`, omui's `behavior@1` |
| `of` | `button` | `note/note` (file, behaviour), or `note` when no machine has the name: the file's first |
| Read by | `machine.check`, `machine.at` for the trial at the area's moment | `behavior.check` |
| A node says | what the state plays; entered first; active at the moment | entered first |
| An edge says | what takes it (event, condition, wait) and its fade | its event and condition |
| Over the graph, once entered | the inputs — a switch, a button, a number by its type —, what each layer plays by its weight | the variables with their types, what a state does without being left |

The plugin writes nothing itself: each edit of the graph is one request of the subject's, sent as the person's, and the `undo` it hands on is the one the subject answered.

```text
mstudio open --dir <project> --plugins modules/plugins     an area of the editor type `machine-designer` shows a statechart
mstudio plugin check modules/plugins/machine               Meng Studio's suite on it
```

## What an edit of a statechart becomes

`<subject>` is `machine` or `behavior`.

| In the graph | The request |
|---|---|
| a state moved (dragged, nudged) | `<subject>.edit`: a `set` of its `at`; the first place written fixes the shown states that have none where they are drawn |
| `layout` | `<subject>.edit`: a `set` of every shown state's `at` |
| a node added | `<subject>.insert` of a state into the shown scope |
| an edge drawn | `<subject>.insert` of a transition — a machine's taken once the state it leaves has played (its `length`, else a second), a behaviour's on `tap`; its condition is then set in its properties |
| an edge taken out | `<subject>.remove` of the transition |
| a state taken out | `<subject>.edit`: a `remove` of each transition that names it or a state inside it (the last first), then of the state; refused as a whole or done as a whole |
| an input tried (a machine) | `machine.insert` of a trial write at the moment: a boolean turned over, a trigger fired, a number set (`machine.designer.input`) |

The graph's `opened` (a double click, Enter) on a compound state shows its children (`machine.designer.scope`, the plugin's one setting); `Top` the top again. What is chosen in the graph is chosen in the subject (`machine.designer.choose`): its properties show at the right of the window. The trial plays from the strip at the window's foot, and the active states, the inputs and what plays go with it. A state's name and a transition's condition are not graph edits: they are set in their properties (the inspector, `<subject>.set`). A machine's transition from any state (`from` left out) leaves a locked node `*`.

A canvas whose process loads the directory (`omui::world::design::Behaviors::load`) goes on with the changed behaviour at its next event, a gesture under way kept.

## Limits of the state machine designer

- The rows are models of the window (`machine`, `inputs`, `sources`): two areas of this editor showing different statecharts share them (the last read wins).
- A compound state is shown by going into it, not as a container around its children (omui.ui.graph draws no groups); a transition from a state outside the scope is not drawn there.
- An edge is drawn between two states; its source and target ports, the transition's order (its priority) and a binding are the subject's (`<subject>.move`, `<subject>.insert`), not gestures here.
- A behaviour has no trial: its active states are read on the canvas that runs it (the node's `omui.behaviors`), not drawn here.
- A value a behaviour's file computes (a template with a constant in it) is not changed by an edit: the request is refused, naming where it is computed.

## The skeleton designer

It works on two kinds of skeleton, with one view and the same operations:

- **a rig in the plane** (`hanim.skeleton.rig`, the `rig` subject; the area's `of` is its name): its bones as a tree, a mesh with what each vertex has of the chosen bone, its constraints, its clips and the chosen one's tracks;
- **a character in space** (a skinned glTF in a document's world, the `document` subject; `of` is `<doc>/world/<node>/joints`): its joints in a viewport beside the tree, what they look at and reach for, the file's clips and what plays when.

![A character in space: its joints as a tree and in the viewport, what it looks at and reaches for, the file's clips](../modules/plugins/skeleton/media/figure.webp)

The plugin reads as an agent does, with `tree`, `props`, `rig.weights` and `document.character`, and changes only through the subject's own requests. Each answer's `undo` is the request that takes the change back. It keeps which bone, mesh and clip the view works on (`skeleton.designer.choose`).

```text
mstudio open --dir <project> --plugins modules/plugins     an area of the editor type `skeleton-designer` shows a rig
mstudio plugin check modules/plugins/skeleton              Meng Studio's suite on it
```

### What an edit of a skeleton becomes

Of a rig:

| In the view | The rig's request | Its undo |
|---|---|---|
| Add child (`skeleton.designer.add`) | `rig.insert` of a bone under the chosen one, at its tip | `rig.remove` of it |
| a request alone (`skeleton.designer.turn`; by hand, the bone's `rotation` in its properties) | the bone's `rotation` write | the turn before |
| Remove (`skeleton.designer.remove`) | `rig.remove` of the bone; refused while a slot or a bone hangs on it | `rig.insert` where it was |
| a stroke over the mesh (`skeleton.designer.brushed`; `skeleton.designer.paint` by the world's places) | `rig.paint`: one write of the mesh's vertices | the vertices before |
| Reach (`skeleton.designer.reach`) | `rig.edit`: a target bone at the tip under the root, and an IK of the bone and the one above it | both taken out |
| a constraint's mix, Other elbow, Remove (`mix`, `bend`, `release`) | `rig.edit` of every mix it has; `rig.set` of `bend`; `rig.remove` | the values before; the constraint put back |
| Add clip (`skeleton.designer.clip`) | `rig.insert` of a clip | `rig.remove` of it |
| Key ±15° (`skeleton.designer.key`) | `rig.key` of the bone's turn at the area's moment, more than the clip has there | the key before, or the key or the track taken out |
| Unkey (`skeleton.designer.unkey`) | `rig.edit`: the bone's keys at that moment out, a track with its last | the keys put back |

Of a character:

| In the view | The document's request | Its undo |
|---|---|---|
| a joint turned by the viewport's handle (`skeleton.designer.posed`), Key (`skeleton.designer.key`) | `document.key`: the joint keyed so at the area's moment | the key before, or the key or the joint's keys taken out |
| a joint put elsewhere by the handle (`posed`), Reach (`reach`) | a `reaches` entry for that place, or the one it has moved | the place before; the entry taken out |
| Look (`skeleton.designer.look`) | a `looks` entry | it taken out |
| a constraint's mix, Remove (`mix`, `release`) | `document.edit`; `document.remove` | the values before; it put back |
| Play from here (`skeleton.designer.play`) | a `plays` entry at the area's moment | it taken out |
| Unkey (`skeleton.designer.unkey`) | the joint's keys without this moment's | the keys before |

Its joints and clips are its file's: adding, removing or setting up a bone is refused, saying so.

A stroke counts each vertex once, by how near the stroke's line comes to it (omui.ui.manipulate's `point_brush`, hanim.skeleton's `flat::painted`), so the same stroke gives the same weights however often the pointer was heard. A new target is put where the bone's tip is, so making a bone reach moves nothing until the target does.

### Limits of the skeleton designer

- The clip's keys are shown as times. A dope sheet over them needs the rig's tracks as the design protocol's `keys` properties, which hold a number a key; a rig's are pairs but for a turn.
- A path's points and a transform constraint's offsets are edited in the properties editor.
- A character is posed through its joints in the viewport; its skin is seen in the document's preview and in the 3D editor.
