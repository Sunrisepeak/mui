# omui.mcp

An MCP server (the Model Context Protocol, 2025-06-18) for every openmui application running on the machine (plan §11, S3). An agent — Claude Code, or any MCP client — reads an application's semantic tree, finds nodes, acts, invokes verbs, waits and captures pixels, over the application's own agent endpoint (`openmui.tree@0.1`, [omui.agent](../../modules/agent)).

```sh
claude mcp add openmui -- omui mcp          # or: omui-mcp
omui mcp --app org.openmui.notes            # one application when a call names none
```

| Tool | What it does |
|---|---|
| `ui_apps` | the applications running: endpoint names and app ids |
| `ui_snapshot` | the semantic tree as an outline — one node a line: `id role "name" = value [states] {actions} @x,y wxh`, children under their parent |
| `ui_find` | nodes matching a query `q`: role, name glob, state (spatial: `within`) |
| `ui_act` | an action a node offers (activate, toggle, set_value …), or several in order (`steps`, checked by `expect`): each as if alone, the first that fails ends them, those before it stay done |
| `ui_invoke` | an application verb (`notes.new` …) |
| `ui_undo` | take back the last step of the window's or a scope's history |
| `ui_transaction` | several actions as one step, checked by `expect` (what must hold after, `{q, absent}` as `ui_wait`'s): all done, or all taken back |
| `ui_preview` | what steps would make, shown first: the pictures before and after, the semantic changes; nothing stays |
| `ui_wait` | until a query `q` matches (or a query `absent` does not) and/or the interface settles |
| `ui_capture` | the window's or a node's pixels, as a PNG image |
| `ask` | a request to one of the application's own subjects — its documents, its workbench —, sent as `find` gives it: `{"op": …}`; listed where an application has any |
| `find` | everything else, by a few words of what is wanted (`q`: what the application's own subjects answer it with first, each with its request for `ask`; then the tools that fit, with their arguments, as the tool kernel's `find` ranks them) or by name (`tool`, `args`: run it) |

**Lean by default** (C7). Every turn carries the tool list, and a client defers a long one behind a search step, so the list is the tools most tasks use and `find`. The rest (redo, explain and the timeline, input as a person, the clock, recordings, hot reload, the verbs described, generation, tasks, the project's commands, and the verbs a tool above omui carries — Meng Studio's `design_*` under `mstudio mcp`) are found by intent, ranked the way `meng.agent`'s `find` ranks a catalog (with each catalog's keywords), and run by name. `--tools all` lists every one; listings given with `--ops` are always listed. At connect, with one application running, the instructions carry its tree as an outline (past 60 lines, its interactive nodes) and its verbs, so an agent acts on its first turn; an action's answer is what it changed (W4), and a value a query wants as a number matches a range's value now (`{"id": "volume", "value": 80}`).

Each `ui_*` tool is one of the protocol's operations in omui.agent's catalog ([`omui.ops.xdef.ts`](../../modules/agent/omui.ops.xdef.ts)), made from its listing: its description and input schema are the operation's, with `app` added; its read-only and destructive hints are its effect (`ui_act` and `ui_invoke` run what they name, so they may be destructive). A call's arguments are the operation's request; what the server adds is the actor, the person's decision on what cannot be undone, and how the answer is shown (the tree as an outline, pictures as images, what changed a line each). Nineteen of the catalog's operations are tools (`ui_describe` lists the application's verbs for `ui_invoke`); the rest are reached with `omui agent`.

**An application's verbs as tools, from its listing.** `--ops <product>.ops.json` (repeatable) adds the operations of a listing `ops-gen` made from an application's catalog: each verb becomes a tool (`cellular.paint` → `cellular_paint`) with the listing's JSON schema, its effect's hints and its undo in the description, and a call invokes that verb — an irreversible one is put to the person as any is. The Inspector's Reaction lab, for one:

```sh
omui mcp --app org.openmui.inspector.cellular --ops modules/projects/meng/apps/meng-inspector/src/catalog/inspector.ops.json
```

`ui_act`, `ui_invoke`, `ui_undo`, `ui_redo` and `ui_transaction` take `dry_run`: the answer says what would happen — whether it would run, need the person's confirmation or be refused, its effect, whether it could be undone, the value after — and nothing is done or asked (S-13).

A call names its application with `app` (an endpoint name or an app id); without one it is the server's `--app`, or the only one running.

**The person decides what cannot be undone.** An action the application marks `irreversible` or `external` answers *needs-answer* (S-1). The server then asks the person: with a client that offers MCP elicitation, a confirmation the client shows ("agent:claude-code wants to: delete-all on 'main' (irreversible)"); with their yes it acts again, the actor recorded as `agent:claude-code;via=person:user`, and with their no nothing is done. A client without elicitation is told the action needs the user's confirmation, and to pass `answer` only if the user gave it. The tool's annotations say which tools only read.

**And what is the person's own stays theirs.** An action marked `person` (S-10: the answer to a confirmation in a cockpit, a permission) shows as `(person)` in the outline, and the application refuses it to any request over the bus, whatever actor that request names — an agent cannot approve its own request by pressing the button that approves it.

The actor is the client's own name from `initialize` (`agent:claude-code`), or `--actor`. Every call can be journalled (`ServerOptions::journal`) — what a cockpit shows.

`Server::handle` takes one JSON-RPC line and writes its answers to a `Transport`; `serve` loops over one (`StdioTransport`: this process's standard streams, as bytes). The tests (`tests/mcp_test.cpp`) run a headless application with a real endpoint and drive the server line by line: the protocol and its errors, every tool, a refused irreversible action, and an elicited one allowed and declined. CI drives `omui mcp` over real pipes against example 07 running as its own process (`omui-devtools check agent-e2e`).
