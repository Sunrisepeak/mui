# machine.designer — the state machine designer

A script plugin of Meng Studio's workbench (view role): the animation state machine an area names (`of`, a `<name>.machine.xdef.json` of the project, hanim's `machine@1`) drawn as a graph by omui.ui.graph's `graph_editor` — its states as nodes (what each plays, the one entered first, the ones active at the area's moment), its transitions as edges (what takes each: its event, condition and wait, and its fade) — with its inputs and what each layer plays at that moment. It reads the machine through hanim's `machine` subject (`machine.check`, and `machine.at` for the trial at the moment) and writes nothing itself: each edit of the graph is the machine's own request, sent as the person's.

```text
mstudio open --dir <project> --plugins modules/plugins     an area of the editor type `machine-designer` shows a machine
mstudio plugin check modules/plugins/machine               Meng Studio's suite on it
```

## What an edit becomes

| In the graph | The machine's request | Its undo |
|---|---|---|
| a state moved (dragged, nudged) | `machine.set` of its `at`; the first place written fixes the shown states that have none where they are drawn | `machine.set` of each `at` before |
| `layout` | `machine.set` of every shown state's `at` | the same, with the places before |
| a node added | `machine.insert` of a state into the shown scope | `machine.remove` |
| an edge drawn | `machine.insert` of a transition taken once the state it leaves has played (its `length`, else a second); its condition is then set in its properties | `machine.remove` |
| an edge taken out | `machine.remove` of the transition | `machine.insert` at its index |
| a state taken out | `machine.remove` of the transitions that name it or a state inside it (the last first), then of the state; one refused puts back what went before it | the inserts, in order |
| an input's button | `machine.insert` of a trial write at the moment: a boolean turned over, a trigger fired (`machine.designer.input`; a number takes `value`) | `machine.remove` |

The graph's `opened` (a double click, Enter) on a compound state shows its children (`machine.designer.scope`, the plugin's one setting); `Top` the top again. A state's name and a transition's condition are not graph edits: they are set in their properties (the inspector, `machine.set`). A transition from any state (`from` left out) leaves a locked node `*`.

## Acceptance

[machine_designer_test](../../../apps/mstudio/tests/cli/machine_designer_test.cpp): the example button at 1 s drawn with hover active and the four transitions labelled; a transition taken out through the graph editor's action is one change in the kernel's book, the trial's frame at 1.3 s goes from the squash to the glow, and the person's `undo` gives the transitions back; a state moved writes its `at` and fixes the other two, its undo giving the file its bytes back; the press button at 1 s cuts to the squash; `mstudio plugin check` passes.

## Limits

- The rows are models of the window (`machine`, `inputs`, `sources`): two areas of this editor showing different machines share them (the last read wins).
- A compound state is shown by going into it, not as a container around its children (omui.ui.graph draws no groups); a transition from a state outside the scope is not drawn there.
- An edge is drawn between two states; its source and target ports, the transition's order (its priority) and a binding are the `machine` subject's (`machine.move`, `machine.insert`), not gestures here.
