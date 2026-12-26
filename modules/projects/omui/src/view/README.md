# src/view

The view of `omui.core` (`import omui.view;`): elements, retained nodes, input, history, motion and the frame's pipeline.

| Files | What they hold |
|---|---|
| `element`, `primitives`, `immediate`, `model` | What an interface is written with |
| `runtime`, `tree`, `props`, `component` | Nodes, their identity and state, bindings, components |
| `stages`, `frame` | The frame as a pipeline of stages |
| `input`, `act`, `history`, `claims` | Participants, gestures, actions, undo, claims |
| `motion`, `showing`, `unshown`, `still` | How a change moves, and when a followed one is shown |
| `presentation`, `film` | A hanim program over the interface; a cut drawn without a screen |
| `theme`, `text_layout`, `looks` | Tokens, text, how a node was drawn |

Paint is deterministic: the same scene gives the same bytes with GCC and LLVM on every platform. In depth: [docs/view.md](../../docs/view.md).
