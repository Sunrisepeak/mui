# Meng Studio

Live Design's product: the application is its own designer, people and several agents work on one design, and its course replays as a work.

No picture of its own yet: its course is shown by the system's page in [meng-engine/site](https://github.com/meng-engine/site), designed live by an agent.

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| The application is its own designer: an agent sends TypeScript or `design.*` operations and the edit is on screen the frame after its answer | preview | [designer_test](modules/designer/tests/designer/designer_test.cpp), [slot_test](modules/designer/tests/designer/slot_test.cpp) |
| A project is code and data in one layout, whatever it is of: a film's shots, sounds and cut are ordinary modules, checked with their types and rendered by one command | preview | [project_test](apps/mstudio/tests/cli/project_test.cpp), [One Dot](examples/one-dot) |
| The design's history is git's: commit, branch, switch, merge line by line, diff, tag, revert — nothing lost | preview | [designer_test](modules/designer/tests/designer/designer_test.cpp) |
| Previews and a variants board in stand-ins: their pictures and changes, the application untouched until one is taken | preview | [designer_test](modules/designer/tests/designer/designer_test.cpp) |
| The course replays as a work: the history as a captioned film (`mstudio design film`); a replay cut, reordered, captioned and paced, then filmed frame for frame as the page plays it | preview | [cli](apps/mstudio/README.md), [replay_design_test](tests/replay_design_test.cpp), [designer_test](modules/designer/tests/designer/designer_test.cpp) |
| One workbench for people and agents: areas, docking and editor types over any domain's design; every edit a decided operation with its author and its `undo` | preview | [editors_test](modules/editors/tests/editors_test.cpp), [workbench_test](tests/workbench_test.cpp), [acceptance_test](apps/mstudio/tests/cli/acceptance_test.cpp) |
| Designers as script plugins on the subjects' own operations: state machines and canvas behaviours, skeletons, timelines, formulas, 3D scenes, worlds, vector paths | preview | [plugins](modules/plugins/README.md), [the designers' tests](apps/mstudio/tests/cli) |
| The same workbench in a browser: the editors, the domains, the script plugins with their bounds, over a project the page keeps; what is not saved yet is said, and all that was is there after a reload | experimental | [page_test](apps/mstudio-page/tests/page_test.cpp), [project_test](modules/project/tests/project_test.cpp) |
| A workbench shared with another machine: an invitation, encrypted sessions, grants by place, time and budget, a signed book of what was done | preview | [remote_test](apps/mstudio/tests/cli/remote_test.cpp), [workbench_test](tests/workbench_test.cpp) |
| A plugin may be a program of its own, in any language: spoken to by the agent kernel's protocol, held to its memory, processor time and network, started again after an end and given up after three; any editor edits its design | preview | [service_test](tests/service_test.cpp), [tables](examples/tables) |
| Plugins packed, signed by their publisher and installed only when every byte is what was signed; a catalogue lists what a directory has, searched and installed from by name | preview | [bundle_test](apps/mstudio/tests/cli/bundle_test.cpp), [plugins_test](apps/mstudio/tests/cli/plugins_test.cpp) |
| A settings page designed live by an agent, checked against the person's expectations | stable | [live_design_test](examples/live-design/tests/live_design_test.cpp) |

## Start

```toml
[dependencies]
mstudio.player = { git = "https://github.com/meng-engine/mstudio", rev = "…" }  # the commit the train names; then `omui dev` finds it
```

The example's application as the agent starts it — saved while the window is open, it shows at once and the count stays:

<!-- code: examples/live-design/design/start.ts#counter -->
```ts
import { signal, fmt, column, text, button, mount } from "openmui";

const clicks = signal(0);

export const App = () =>
  column({ padding: 24, gap: 12 }, [
    // The page's heading too (role and level): its document's h1 on the Web, a reader's first heading.
    text({ text: "Hello from subscription", style: "title", role: "heading", level: 1 }),
    text({ id: "count", text: fmt("Clicked {} times", clicks), style: "heading" }),
    button({ id: "click", text: "Click me", variant: "primary", onActivated: () => clicks.update((n: number) => n + 1) }),
  ]);

mount("main", App());
```

## A film, made in code

```sh
mstudio new hello        # a project: src/film.ts, a module a shot in src/shots/, src/sounds.ts
mstudio check            # the layout, the modules' types, every entry read; each problem at its place
mstudio render           # out/film.webm; the same code gives the same bytes
```

<!-- code: templates/film/src/film.ts -->
```ts
// The film whole: its shots one after another, and what is heard beside them. `mstudio render film`.
import { film } from "meng/video";
import { bank } from "./sounds";
import { greet } from "./shots/greet";
import { leave } from "./shots/leave";

export default film({
  size: [1280, 720],
  fps: 30,
  cut: [greet, { animation: leave, dissolve: 0.4 }],
  audio: { sounds: bank, cues: [{ sound: "rise", at: 0.2 }, { sound: "land", at: 1.2 }] },
});
```

Every source file is code or data. `src/` holds what runs, `assets/` material with its source and licence, `data/` definitions and texts, `plugins/` the project's own plugins, `out/` what is made and not kept; a manifest names the entries (`film = "src/film.ts"`) and says what any other directory holds. `animation` comes from `"hanim"`, `music` and `sounds` from `"meng/audio"`, `film` from `"meng/video"`: each owner's module, with its types. An app and a plugin begin through the same command (`--kind app`, `--kind plugin`).

## Agent surface

The designer's operations are `design.*` (MCP `design_*` under `mstudio mcp`), served in the application it is linked into at omui's agent endpoint; their names are part of the protocol ([design.ops.xdef.ts](modules/designer/design.ops.xdef.ts)). The command `mstudio` is the subject `mstudio` ([mstudio.ops.xdef.ts](apps/mstudio/mstudio.ops.xdef.ts)) behind the tool kernel: `describe`, `find`, every command an operation; `mstudio agent design.sources <app>` reaches a running application's design verbs.

The workbench's plugins are made, checked and served from the same command (the design 2026-12-20 §16): `mstudio plugin new NAME --role view|domain|service` writes a script plugin that passes the suite as written — its manifest, its catalog, its code (a write that answers its `undo`, its state kept), an editor's view with explicit node ids, a domain's design, its cases; `mstudio plugin check DIR` runs the suite (`mstudio.plugin.cts`), a JSON record a case, exit 1 when one failed; `mstudio plugin dev DIR` serves it at an endpoint (`mstudio.plugin.<name>`), each change of its files reloading it with its state kept. A plugin an agent wrote names it (`author`): its operations beyond that agent's level are refused, saying so. Under `plugin dev` the plugin is a designed subject, `plugin` ([plugin.ops.xdef.ts](plugin.ops.xdef.ts)): its files are its sources — `props` of a file gives its text and the request that writes it (`plugin.edit`), the plugin reloaded with its state kept, or the edit refused with nothing changed — kept in a history (`plugin.history.*`, under `.mstudio/history`); whoever edits it there is its author from then on, and enabling a plugin an agent wrote is a person's decision, shown its effects. A workbench area of a plugin's editor type draws the plugin's view document, its buttons the plugin's operations as the person's requests. A project's worlds of meng's (`*.world.xdef.{json,ts}`) are the built-in domain `meng.world`, the one subject `world`: the outline, the properties, the timeline (its markers the world's consequences) and the 3D designer edit them at their addresses, and the plugin `world.panel` plays a world from its document, lists its seats and seats the person (`studio.sit`). Roles (role@1, meng.agent): a person defines them (`workbench.role.define`; a project's `roles/<name>.role.xdef.json` are defined when it opens) and gives them (`workbench.role.set`); a participant's sessions take theirs (the kernel books' `role_of`) — its subjects alone, its level at most, its review duties — and the participants panel shows each one's role and changes it. A workbench is shared with other machines (`mstudio open --share HOST:PORT`, the plan 2026-12-21's CO1): the window is the workspace's authority (meng.agent.remote over Noise, `editors::authority_for`), each participant's request decided by the workbench's access and kept in its books, so a participant is one more in `workbench.participants`, its selection and claims marked, its changes taken back by itself; the participants panel shows where it is shared, each participant connected with its link's round trip, and invites (the grant composed there, signed with a one-time code). `mstudio join INVITATION --code C` is a participant without a window — requests a line each, the authority's history checked against the head kept from before (`--head`) — and `mstudio relay --to HOST:PORT` carries the channel, ciphertext alone, for one that cannot reach the authority. What was asked at the workbench is kept with the project, a book of facts in `.mstudio/facts.jsonl` hash-chained (meng.agent): the activity panel shows its head, verifies the chain (`workbench.facts.verify`) and exports the book with the head a reader keeps (`workbench.facts.export`); a copy is checked anywhere against that head (`workbench.facts.verify` with `file` and `head`), a line altered, moved, removed or added found at its place. A project's material lab (`matter/`, [meng.matter.lab](../meng/kernel/matter/lab)) is the built-in domain `meng.matter.lab` beside them: its materials, laws and channels in the outline, a material's columns in the properties. A replay (replay@1, as `design.history.export` writes it) is the designed subject `replay` ([replay.ops.xdef.ts](replay.ops.xdef.ts)): its steps are nodes with their captions and times as properties and spans, so the generic editors edit it; `replay.cut`, `replay.put`, `replay.move`, `replay.set` and `replay.pace` each answer their `undo`, and `replay.film` asks the owner of what it replays to film it — for an application, `design.film` with `replay`, which plays it by the Replayer the page uses.

## Packages

| Package | Label | What it is |
|---|---|---|
| `mstudio` (this directory's `src/`) | preview | The core, without omui: plugins' manifests (`plugin@1`), the workbench's layout (`workbench@1`) and a plugin's cases (`cases@1`), declared with `mstudio/define`; a new plugin's template; the plugin host, the workbench and its catalog as the design's slices arrive ([design](docs/design.md)) |
| [mstudio.plugin.cts](modules/plugin/cts) | preview | The plugin suite: manifest, decided operations, commands headless, undo byte for byte, views' explicit ids, budget, state across a reload, the author's level, the plugin's cases, a domain's design; `mstudio plugin check` runs it |
| [mstudio.assets](modules/assets) | preview | A project's assets: `asset@1` descriptions, a content-addressed store beside the history, image and font importers that replay to the same bytes, the asset browser |
| [mstudio.vector](modules/vector) | preview | The vector operations: the subject `vector` makes shapes and pen paths, reads and edits anchors and handles, and combines, offsets and transforms paths, as SVG path data over mlibs.geom; the vector tools (the plugin `vector.tools`) write what it answers through a domain's property of type `path` |
| [mstudio.part](modules/part) | experimental | Parts designed in Meng Studio: the `part@1` document (a constrained sketch, combined regions, a thickness) and the subject `part` over it — drawn, dimensioned, measured in closed form, written as STL, SVG and DXF — with the part designer (the plugin `part.designer`); not in the Web page yet |
| [mstudio.editors](modules/editors) | preview | The generic editors over the design service — the outline, the preview — and the workbench's window; `mstudio open` shows it on a project ([design](docs/design.md#the-editors-and-the-window-mstudioeditors)) |
| [mstudio.project](modules/project) | preview | A project opened as a workbench: its domains, each by feature, the designers carried with the program, its plugins, its layout as the person left it; what the command and the page both open |
| [mstudio.designer](modules/designer) | preview | The designer: `design.*` and its catalog, the history, previews and variants, the timeline, the show; it fills omui's designer slot and passes its suite |
| [mstudio.workspace](modules/workspace) | experimental | Live Design across domains: an interface's and an animation's documents in one workspace under one history |
| [mstudio.cli](apps/mstudio) | preview | The command `mstudio`: `new`, `check`, `render`, `open`, `plugin new`, `plugin check`, `plugin dev`, `plugin index`, `plugin list`, `pack`, `install`, `design sync`, `design film`, `agent`, `mcp` |
| [mstudio.page](apps/mstudio-page) | experimental | The workbench in a browser, over a project the page's own store keeps |
| [mstudio.player](apps/mstudio-player) | preview | The development player: omui's player with the designer linked (`mstudio-player --manifest DIR --dev`) |
| [mstudio.devhost](apps/mstudio-devhost) | stable | The development host for C++ applications (`mstudio-devhost --project DIR`) |
| [examples/plugins](examples/plugins) | preview | Four script plugins to begin from, one of each role: `contrast`, `palette`, `align`, `audit`; not packages, directories a workbench opens |
| [mstudio.example.tables](examples/tables) | preview | A project's CSV tables as a designed subject in a program of its own: the service plugin to begin from |
| [mstudio.example.live_design](examples/live-design) | stable | A subscription settings page designed live by an agent ([examples](examples/README.md)) |

Layout (D-327): the core in [src](src), the packages in [modules](modules), the programs people type in [apps](apps), this repository's tools in [tools](tools) (`mstudio-devtools`: the evaluations with the common commands).

Nothing below depends on it: its packages offer themselves in their manifests (`dev-player`, `dev-host`, `designer`, the `studio` toolkit) and `omui dev`, `omui build` and `meng` find them at run time (D-313). How: [docs/contributions.md](docs/contributions.md).

## Status

Preview. The designer passes omui's designer slot suite on TypeScript (an edit on screen the frame after its answer, commit, discard, a refusal with its way out). The `mstudio.devhost` row is stable over a preview part (the designer's history verbs).

### Known limitations

- **Not yet here** (specialised): a participant's own window over a shared workbench, from a page over `wss` too, and edits made offline merged as a branch.

## In the system

Layer 5, above meng: a product and the designer of every application on omui. It depends on [mlibs](https://github.com/meng-engine/mlibs) (the history, sources and replay formats of `meng.agent`), [hanim](https://github.com/Sunrisepeak/hanim) (the show's direction) and [omui](https://github.com/meng-engine/omui) (the designer slot, the player, the agent endpoint); and [meng](https://github.com/meng-engine/meng) (its worlds, designed and played: the built-in domain `meng.world`). Used by the [site](https://github.com/meng-engine/site), whose page carries the designer.

## Licence

Apache-2.0 (`LICENSE`).
