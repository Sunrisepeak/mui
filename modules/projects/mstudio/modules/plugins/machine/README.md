# machine.designer — the state machine designer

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

## What an edit becomes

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

## Acceptance

[machine_designer_test](../../../apps/mstudio/tests/cli/machine_designer_test.cpp):

- **A machine**: the example button at 1 s drawn with hover active and the four transitions labelled; a transition taken out through the graph editor's action is one change in the kernel's book, the trial's frame at 1.3 s goes from the squash to the glow, and the person's `undo` gives the transitions back; a state moved writes its `at` and fixes the other two, its undo giving the file its bytes back; the press button at 1 s cuts to the squash.
- **A behaviour**: a card carried on a canvas drawn with its states, transitions and variables; an edge taken out and a state moved are the file's edits with its comments kept, each undone to the byte.
- **An agent, with no window of the editor's**: it changes the behaviour a canvas is running amid a drag; the drag's next move goes by the changed file.
- `mstudio plugin check` passes, a case of each kind among its cases.

## In a window

The states' graph in a real window — at rest, hovered, pressed, dragged part of the way and focused by the keyboard, as far as each has the state — written by `mstudio-devtools check states --sheets` ([the tool](../../../tools/devtools/README.md)).

![The designer's states, left to right](media/states.webp)

## Limits

- The rows are models of the window (`machine`, `inputs`, `sources`): two areas of this editor showing different statecharts share them (the last read wins).
- A compound state is shown by going into it, not as a container around its children (omui.ui.graph draws no groups); a transition from a state outside the scope is not drawn there.
- An edge is drawn between two states; its source and target ports, the transition's order (its priority) and a binding are the subject's (`<subject>.move`, `<subject>.insert`), not gestures here.
- A behaviour has no trial: its active states are read on the canvas that runs it (the node's `omui.behaviors`), not drawn here.
- A value a behaviour's file computes (a template with a constant in it) is not changed by an edit: the request is refused, naming where it is computed.
