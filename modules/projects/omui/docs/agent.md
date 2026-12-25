# The agent's side

An application is a subject, `ui`, at its agent endpoint. The interface of the subject is the specification's `openmui.tree@0.1`; its operations are [omui.ops.xdef.ts](../modules/agent/omui.ops.xdef.ts) and how to work with it [omui.ops.md](../modules/agent/src/catalog/omui.ops.md).

## What it answers

| | |
|---|---|
| Addresses | A node by its path of ids (`main/compose/draft`); a place as `[x, y]` in logical pixels |
| Observation | `ui.snapshot` (by root, depth, interactive only, paged), `ui.changes`, `ui.find`, `ui.capture` (a node or a region, PNG or SVG), `ui.inspect`, `ui.frames`, `ui.logs` |
| Control | `ui.act` (a node's action), `ui.invoke` (an application's verb), `ui.transaction` (steps as one), `ui.input` (from the agent's own devices) |
| Time | `ui.clock` holds, steps and seeks the application's time; `ui.record` keeps a session that replays |
| Preview | `dry_run` on a request; `ui.preview`: steps performed on a branch, with pictures where a host draws |
| Causes | `ui.timeline`, `ui.explain` (a press from its press to its release), `ui.drew` (which node drew a pixel, and where it was built) |
| History | `ui.undo`, `ui.redo`, `ui.history`, by scope |

A request is a JSON line; its answer is records that end in a `result` with an exit code: 0 done, 1 failed, 2 needs an answer, 3 not ready. An error carries its way out: a request to send as it is (`next`), or a step in words (`hint`).

```text
→ {"op":"act","node":"notes/delete","action":"activate"}
← {"kind":"error","code":"needs-answer","answer":["yes"],"hint":"call again with \"answer\": \"yes\""}
← {"kind":"result","exitCode":2}
```

An agent does not poll the person: every answer to it says what the person did since its last request, and `ui.wait` waits for it.

## Authority

- openas decides each request by its effect, its actor and its session. In development a trusted session may do everything declared; in a release what the developer allows and the user's settings allow, whichever is less.
- An irreversible or external effect asks for an answer; what only a person may do is refused to anyone else.
- `AgentRestrictions` narrow state, input, effect and operations by developer, user and session. An empty list of operations denies all.
- `to_control_invocation` carries a call's authority into another engine, which decides again. Authority never comes from a request's text.
- A page meets the person's agent through `omui connect`, a bridge on this machine with a pairing code. The page cannot verify the bridge.

## Where it is served

A process serves an endpoint for each window, a local socket in a directory of the user's. Requests are answered between frames. The Web's page has the same operations at `window.omui`. The commands `omui agent`, `omui page` and `omui mcp` and the server `omui-mcp` offer them. The endpoint and the captures are slots: a program that installs none carries none.

## Testing

- The agent contract's suite (`meng.agent.cts`) runs on the interface with and without a host.
- `omui agent sweep` performs every action of every node: what can be undone is undone and must leave the node as it was.
- A scenario kept from a session replays under the headless host and fails where the tree differs.

## Assistive technology

`omui.accessibility` maps the same tree to the platform's service: UI Automation, NSAccessibility or AT-SPI, through AccessKit.

- **The mapping** gives each node its role by the specification's column, its name, value, range and states. A text field says its text as laid out, so a screen reader follows the caret and the selection.
- **The mirror** is the tree as the platform was last told it. A frame tells what changed; a scroll is one node.
- **Requests** wait and are performed between frames as the person's own input.
- The services are a package of their own, `omui.accessibility.bridge`, at a slot. On the Web the tree is a hidden DOM.
