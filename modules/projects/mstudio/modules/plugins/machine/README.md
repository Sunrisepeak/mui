# machine.designer

A statechart drawn and edited as a graph: its states are nodes, its transitions edges.

```text
mstudio open --dir <project> --plugins modules/plugins     an area of the editor type `machine-designer` shows a statechart
mstudio plugin check modules/plugins/machine               Meng Studio's suite on it
```

| | An animation state machine | A canvas's behaviour |
|---|---|---|
| Its file | `<name>.machine.xdef.json`, hanim's `machine@1` | `<name>.behavior.xdef.ts`, omui's `behavior@1` |
| Its subject | `machine` | `behavior` |
| Tried here | at the area's moment, its inputs set by hand | on the canvas that runs it |

Moving a state, drawing or cutting an edge, adding or removing a state is one request of the subject's, sent as the person's, with the subject's own `undo`. The plugin writes nothing itself.

![The designer's states, left to right](media/states.webp)

Limits:

- Two areas of this editor share their models, so two different statecharts side by side show the last one read.
- A compound state is entered, not drawn around its children.
- A transition's order, its ports and a binding are edited through the subject, not by gesture.

Tests: [machine_designer_test](../../../apps/mstudio/tests/cli/machine_designer_test.cpp). What each edit becomes: [docs/designers.md](../../../docs/designers.md).
