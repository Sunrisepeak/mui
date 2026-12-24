# omui.agent

The agent endpoint of an openmui application (spec §9, plan §11):
`openmui.tree@0.1` as JSON lines.

Its operations are its catalog's, [`omui.ops.xdef.ts`](omui.ops.xdef.ts)
(convergence plan §10.3): `ops-gen` makes the protocol's table
(`omui::agent::catalog`, effects and admission from it), the CLI/MCP listing
and the reference in `src/catalog/`; how an Agent works with it is
[`omui.ops.md`](src/catalog/omui.ops.md).

- `Protocol` — one request per line (`describe`, `snapshot`, `changes`,
  `find`, `act`, `invoke`, `undo`, `redo`, `history`, `transaction`, `wait`,
  `capture`), answered by envelope records ending in a
  `result`; `"re"` correlates records with requests; `wait` answers when the
  condition holds (checked after every frame) or times out with exit code 3;
  `act` applies the effect rules (`needs-answer`, exit code 2) and records the
  actor (`agent:planner;via=person:alice`) in the runtime's journal. An error
  carries what helps: a request of the correct form, to send as it is, in
  `next` (with why), or a step that is no request, in words (openas's `hint`).
- Undo, transactions, dry runs (S-12, S-13): `undo` / `redo` take back or
  put forward a step of a scope's history (`"scope"`, default the window),
  `history` lists it, `transaction` performs `steps` as one step (the first
  that fails takes the others back); `"dry_run": true` on `act`, `invoke`,
  `undo`, `redo` and `transaction` answers what would happen — `outcome`,
  `effect`, `undoable`, the value before and after — and changes nothing.
- Development operations (D-59): `inspect` (a node's type, source line,
  props, layout and state), `frames` (what the frames cost, how evenly the
  display showed them where its rate was asked for, and the slowest, each with
  the input it came of), `profile` (`start`, then `stop` returns the per-span
  summary and, with `"chrome":true`, the Chrome trace), `logs` (recent
  records by level and category) and `debug` (the runtime's overlays, the
  slow-frame threshold and the log filter, while it runs), and `pipeline`
  (the frame's stages, plugins and times; `replace`, `insert` and `remove`
  a stage between frames — D-66), and `clock` (pause, resume, rate, step,
  seek, release: the application's time; seeking back replays animations).
- `Endpoint` — listens through `mcpplibs.os.ipc` (a local socket) in a
  per-user directory, writes `<name>.endpoint.xdef.json` beside it, reads
  connections on background threads and serves requests on the UI thread in
  `pump()`, between frames. Each connection has its own `changes` baseline.
- `Client` and `list()` — what `omui agent` uses.

```text
→ {"op":"find","q":{"role":"button","name":"Delete*"}}
← {"kind":"data","data":{"nodes":[{"id":"notes/delete","role":"button","actions":[{"name":"activate","effect":"irreversible","answer":"yes"}]}]}}
→ {"op":"act","node":"notes/delete","action":"activate","actor":"agent:planner;via=person:alice"}
← {"kind":"error","code":"needs-answer","text":"…","answer":["yes"],"hint":"call again with \"answer\": \"yes\""}
← {"kind":"result","exitCode":2}
→ {"op":"act","node":"prefs/volume","action":"set_value","args":{"value":42},"dry_run":true}
← {"kind":"data","data":{"dry_run":true,"outcome":"run","effect":"reversible","undoable":true,"value":{"before":30,"after":40}}}
← {"kind":"result","exitCode":0}
→ {"op":"transaction","label":"quiet","steps":[{"node":"prefs/pinned","action":"toggle"},{"node":"prefs/volume","action":"set_value","args":{"value":"loud"}}]}
← {"kind":"error","code":"invalid-argument","text":"step 2 (set_value on 'prefs/volume'): …; the 1 step before it was taken back","step":1,"rolled_back":1}
← {"kind":"result","exitCode":1}
```

Depends on `omui.core`, `omui.view`, `omui.semantic`, `openmui.trace` and `mcpplibs.os`.

## Agent surface

The interface is the model the other engines' subjects are written after, and is itself a `Subject` of the agent kernel ([meng.agent](../../../magent); D-173): `InterfaceSubject`, `ui`. It adds no operation and changes none — `ui.snapshot` is the protocol's `snapshot`, decided by the runtime's own access as ever, answered in the same records. What is new is where it is found: `ProcessSession` — a connection's conversation with an application — speaks `openmui.tree@0.1` as it always did and, on the same lines, the kernel's requests for everything the process holds: `subjects`, `describe` a subject or an operation, any operation by its whole name (`ui.find`, `world.observe`, `frame.at`). The two cannot be taken for each other: the protocol's requests have no dot in their names. What else the process holds is the runtime's (`Runtime::add_subject`; a component through `Services::add_subject`): a game shown in a viewport, the host's frame. A design's facets (`tree`, `props`, `time`, `preview`, `at`) and the books of changes and claims (`changes`, `undo`, `claim`, `release`) are the kernel's when the request names one of those subjects (`"subject":"document"`); without it, the protocol's own `preview`, `changes`, `undo`, `claim` and `release` answer for the interface. Every connection shares the runtime's books (`Runtime::kernel_books`: facts, changes, claims on the runtime's clock), and so does an application's own session for its person (Meng Studio's `editors::attach`).

The interface is a designed subject as well (`meng.agent.design@1`; the plan's U1): the semantic tree is already a tree of addressed nodes, so its facets are the structure (each node by the path `ui.act` takes, its component's name as its kind), the properties (each as its component's contract declares it, typed: a colour is text, since an interface's colours are theme tokens as often as `#rrggbb`; an outline is `path`, SVG path data a vector editor edits) and the operations (its catalog). What `set_value` sets — a node's `value`, or its `text` where it has none — is written by `ui.act`, so an edit from a generic editor's property panel is the request an agent sends. In Live Design (the designer linked, its verb `design.set` registered), every other property of a node a script built is written through `ui.invoke` of `design.set`: the builder call in the TypeScript source is edited and run again, so a generic editor and the vector tools change the source, not a copy. The other properties of a node built in C++ are read only here. It passes `meng.agent.cts`'s design suite on the settings page of `contract_test`; it has no sources, time or preview facet, and those cases are unsupported. A delegated operation (`ui.act`, `ui.invoke`) runs under the runtime's access and first under the session's that holds the subject (`Request::may_run`): a session that only reads refuses a write, and one that asks first about an effect waits for its person, whatever the runtime's own policy allows.

A process that shows several windows serves one endpoint for each (`omui.host.sdl3`'s `DesktopWindow`): its `describe` says which window it is of (`window`, empty for the first) and where each window's endpoint is (`windows`: name, endpoint, title, parent endpoint, focused — `ProtocolOptions::window`, `windows`); a window's tree is asked of its own endpoint, and what an agent gives through it is that window's input.

An `input` comes from the asker's own virtual devices (D-419): its own pointer and focus beside the person's; `"device": "system"` moves the person's, for interface tests, and needs the development level. Several participants' requests take turns, a frame each, each one's in order. A refusal (another is using that control) or a take-over ends the request and answers `conflict` with who, which node and, where refused, `retry_after`; the answer says the device, the pointer and the focus.

Input is delivered a frame at a time and answered once its last frame has run. While any is queued or unanswered (`Endpoint::queued`), the desktop, terminal and Web hosts keep frames going though nothing in the window moves — the desktop one at the display's pace, 60 Hz where the display says none —, so a window at rest, minimized or hidden answers as a moving one does, and rests again after. A watched `wait` keeps a desktop or terminal window awake for nothing: it is looked at after each frame (a change brings one) and when its time is up (`Endpoint::next_deadline`), and the window may rest meanwhile, its device handed back. The Web host keeps frames while a wait is watched.

**What the person does reaches the agent** (D-472). The answer to any request of an agent's has `person` in its result record, beside `exitCode`: what the person did since this participant's last request — a press (the node by its id'd ancestor, what it activated or that nothing took it, how often), a choice or a value set, the window resized, text selected, a take over and the hand back, a pointer that rested over a second (never its path), typing as a count of characters. At most five, the same ones merged with a count, the newest kept; nothing done, no member. It is per participant, not per connection. A press on what looks like a control and took nothing stands apart as `unanswered`, with where its line built the node. `ui.wait` with `person: true` answers when the person does something of that kind, or when its time is up; with `q`, whichever comes first. Who may is `ui.timeline`'s rule: at once in development, outside it once the person has said yes, and where it is not given nothing is said but in `describe`. `agents.watch {"on": false}` is the person's way to turn it off for the window; it is kept in the window's policy and withholds `ui.timeline`, `ui.explain` and `ui.record` too. `ui.wait` with `review: true` answers once a review a person handed over has marks for the one waiting, with each mark whole (D-483); while one is being made, a result's `review` says only that it is under way, and no request is refused for it. `ui.intend` takes `subject` and `at` in place of `node`, so that an agent at work on a film or a world is seen where it is in every editor that shows that address.

Its operations are [omui.ops.xdef.ts](omui.ops.xdef.ts); how to use them, [omui.ops.md](src/catalog/omui.ops.md).

| | |
|---|---|
| Subject and addresses | `ui`, interface `openmui.tree@0.1`. A node is its id path (`main/compose/draft`); a place is `[x, y]` in logical pixels |
| State | What was set in the interface — text, switches, values, scroll, focus (`ui.state`; `ui.restore` puts it into another instance); the hash is that, hashed |
| Observation | `ui.snapshot` (by root, depth, interactive only, paged), `ui.changes` since the last, `ui.find` by role, name and state, `ui.capture` (a node or a region, PNG or SVG), `ui.inspect`, `ui.frames`, `ui.logs` |
| Control | `ui.act` (a node's action, with its effect's rules: a dry run, `needs-answer`), `ui.invoke` (an application's verb), `ui.transaction` (steps as one), `ui.input` (from the agent's own virtual devices; `device: "system"` as the person's, development only) |
| Time | The interface's clock is held, stepped and sought by `ui.clock`; a session recorded (`ui.record`) replays in a fresh instance to the same bytes. Not as the suite's replayed requests: see "Not here" |
| Preview | `ui.preview`: steps performed on a branch — what would change, with pictures where a host draws — and nothing done |
| Causes | `ui.timeline`: what each input event did at the recorder's level, and `actions` — every action with who did it, whatever led to it, kept at every level; `ui.explain`: a press from press to release, and a sentence saying what happened |
| Source | `ui.drew`: the node a pixel's colour came from, the nodes it sits in, where each was built — where a host draws (`ProtocolOptions::pixel_owner`); the frame's own chain is the `frame` subject's |
| History | `ui.undo`, `ui.redo`, `ui.history` by scope; Live Design's commits and branches are `design.*` |
| Budgets and tiers | A snapshot is paged by nodes (`limit`, `offset`, `depth`, `children_limit`); an agent player's tiers are the game's (`world`) |
| Not here | **A budget of bytes** on an answer (`capabilities.budget` is false: pages are counted in nodes), and **time as replayed requests** (`capabilities.time` is false: an answer carries the runtime's clock, so the same requests on two instances are the same state, not the same bytes) — the contract suite reports both unsupported. `ui.drew` without a host that draws: unsupported there, and said |

The agent contract's suite ([meng.agent.cts](../../../magent/modules/cts)) runs on it in `tests/contract_test.cpp` (no host: 9 passed, 3 unsupported) and, where a host draws, in [omui.host.headless](../host/headless)'s tests (a pixel's source too). The suite found what the interface lacked: an agent's own action was in the journal with its actor, and no operation read it — `ui.timeline` answers `actions` since.

## The slot a host reaches it through

A host does not make the endpoint or call the captures by name: it reads the slot `omui.agent.endpoint` (`omui::agent::endpoint_slot`, `EndpointService`, `Served`; [`mlibs.compose`](../../../../base/compose), a preview, `lower` in the manifest) and calls through its table. `omui::agent::install()` installs this package's own endpoint and captures there — the provider lives with its owner, there being no dependency to keep apart — and only a program's root calls it (`omui.sdk`, by its feature `agent`, in the worlds `app` and `full`). A program that installs none serves no agent and has no captures, as a platform without local endpoints does not. Reached through the slot: the desktop host and the headless host (their endpoints and what those capture), and omui.sdk (an application's background jobs, a replay's two hashes); `omui::run` installs what the program was built with before it makes a host. Still by name: the Web's host, and omui.sdk's runtime generation. Example 01 built without the surface is 1.19 MB smaller.

The captures are a slot of their own, `omui.agent.captures` (`CaptureService`, `captures()`): the display list as SVG over a region (its islands drawn by the CPU renderer), pixels as PNG and back, a picture's hash — what the hosts that draw pixels capture with, and what the protocol reads a reload's pictures and a recording's expected pixels by. `install()` installs the endpoint and the captures; `install_endpoint()` the endpoint alone, for a program that draws no pixels (a terminal's: terminal design §9 step ③), which then carries no PNG coder, SVG writer or renderer — a capture there says it has no pixels, a recording expects its tree alone.
