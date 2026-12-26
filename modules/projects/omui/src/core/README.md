# src/core

The foundation of `omui.core` (`import omui.core;`): what the runtime stands on, usable without a view.

| Partition | What it holds |
|---|---|
| `:base` | The specification's value types: `Value`, `Rect`, `Role`, `Effect` |
| `:signal` | `Signal`, `Computed`, `Watch`, `batch`: pushed stale, pulled fresh |
| `:verb` | Named operations with their effects and a journal |
| `:access` | An agent's policy, session and restrictions, over `meng.agent.control` |
| `:event`, `:keys` | Input events, keys and chords |
| `:task` | The task pool, and `UiQueue`, the queue to the UI thread with its `Poster` |
| `:json`, `:diag` | JSON to `Value`; logging and invariants |

A session is opened by a trusted host, never by a request's text. `to_control_invocation` carries a call's authority into another engine, which decides again. In depth: [docs/view.md](../../docs/view.md), [docs/agent.md](../../docs/agent.md).
