# omui.agent

The agent endpoint of an omui application: `openmui.tree@0.1` as JSON lines over a local socket.

| Part | What it does |
|---|---|
| `Protocol` | Answers a request a line with records ending in a `result`; its table is made from the catalog |
| `Endpoint` | Listens in a directory of the user's, writes `<name>.endpoint.xdef.json`, serves between frames (`pump`) |
| `Client`, `list()` | What `omui agent` uses |
| `InterfaceSubject` | The interface as the subject `ui` of the agent kernel, designed too (`meng.agent.design@1`) |
| `endpoint_slot`, `captures()` | The slots a host reaches the endpoint and the captures through; a program that installs none carries none |

```text
→ {"op":"act","node":"notes/delete","action":"activate","actor":"agent:planner;via=person:alice"}
← {"kind":"error","code":"needs-answer","text":"…","answer":["yes"],"hint":"call again with \"answer\": \"yes\""}
← {"kind":"result","exitCode":2}
```

## Agent surface

Operations: [omui.ops.xdef.ts](omui.ops.xdef.ts); how to work with them: [omui.ops.md](src/catalog/omui.ops.md).

| | |
|---|---|
| Subject and addresses | `ui`. A node is its id path (`main/compose/draft`); a place is `[x, y]` in logical pixels |
| State | What was set in the interface: `ui.state`, `ui.restore`, and its hash |
| Observation | `ui.snapshot`, `ui.changes`, `ui.find`, `ui.capture` (PNG or SVG), `ui.inspect`, `ui.frames`, `ui.logs` |
| Control | `ui.act`, `ui.invoke`, `ui.transaction`, `ui.input` from the agent's own devices (`device: "system"`: the person's, development only) |
| Time | `ui.clock` holds, steps and seeks; `ui.record` keeps a session that replays |
| Preview | `dry_run`; `ui.preview`, steps on a branch with pictures where a host draws |
| Causes | `ui.timeline`, `ui.explain`, `ui.drew`; every answer says what the person did since the last |
| History | `ui.undo`, `ui.redo`, `ui.history`, by scope |
| Budgets and tiers | Pages by nodes (`limit`, `offset`, `depth`, `children_limit`) |
| Not here | A budget of bytes on an answer; time as replayed requests: the contract suite reports both unsupported |

openas decides each request by effect, actor and session. A process with several windows serves an endpoint for each. In depth: [docs/agent.md](../../docs/agent.md).
