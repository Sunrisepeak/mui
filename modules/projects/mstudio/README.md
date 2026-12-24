# Meng Studio

People and agents design one project together, an application, an animation, a film or a world, and the work itself plays back and becomes a film.

![The window on the film One Dot: its shots on the canvas, the properties of what is chosen, and three agents at work, each marked where they are](media/window.webp)

```sh
mstudio new hello                 # a project whose film renders as it is
mstudio open --dir hello          # its window: for you, and for every agent that joins
mstudio render --dir hello        # hello/out/film.webm: the same bytes from the same code
mstudio agent call hello '{"op":"subjects"}' --actor agent:ada    # an agent joins the window under its own name
```

## Three ideas

1. **Code is everything. Everything is code.** An interface, an animation, a film and its sound, a plugin, the studio's own status bar: each is source in the project, read, compared, merged and taken back as source. What a hand drags is written into the same code; no part of the work lives in the tool alone.
2. **Live design, all in one.** What runs is the canvas: a change is on screen in the next frame, and its state is kept. Interface, animation, film, sound and 3D are designed in one window, by people and agents at the same time, and the making plays back as a film.
3. **Agents do it. You review it.** Agents write the code, each under its own name. You see it happen, mark on the picture what should be otherwise, decide, and take back what you like; a small change you make by hand.

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| The application is its own designer: an agent sends TypeScript or `design.*` operations and the edit is on screen the frame after its answer | preview | [designer_test](modules/designer/tests/designer/designer_test.cpp), [slot_test](modules/designer/tests/designer/slot_test.cpp) |
| A project is code and data in one layout, whatever it is of: a film's shots, sounds and cut are ordinary modules, checked with their types and rendered by one command | preview | [project_test](apps/mstudio/tests/cli/project_test.cpp), [One Dot](examples/one-dot) |
| The design's history is git's: commit, branch, switch, merge line by line, diff, tag, revert, nothing lost; previews and a variants board in stand-ins, the application untouched until one is taken | preview | [designer_test](modules/designer/tests/designer/designer_test.cpp) |
| The work becomes a film: every request is on record with who made it and when; a first cut is made of it and edited like any other, and the film plays the work again, in any size, theme and language, with sound; back after a while, the window offers what the others did meanwhile as a few seconds of it; an application's own history is one too (`mstudio design film`), and a replay is cut, captioned and paced as the page plays it | preview | [docs/work-films.md](docs/work-films.md), [film_test](apps/mstudio/tests/cli/film_test.cpp), [works_test](modules/project/tests/works_test.cpp), [catching_up_test](apps/mstudio/tests/cli/catching_up_test.cpp), [replay_design_test](tests/replay_design_test.cpp) |
| One workbench for people and agents: areas, docking and editor types over any domain's design; every edit a decided operation with its author and its `undo` | preview | [editors_test](modules/editors/tests/editors_test.cpp), [workbench_test](tests/workbench_test.cpp), [acceptance_test](apps/mstudio/tests/cli/acceptance_test.cpp) |
| Designers as script plugins on the subjects' own operations: state machines and canvas behaviours, skeletons, timelines, formulas, 3D scenes, worlds, vector paths | preview | [plugins](modules/plugins/README.md), [the designers' tests](apps/mstudio/tests/cli) |
| What each participant does is seen as it is done: the pointer goes there, then the thing answers, each kind of act with a motion of its own; the motions are data a theme, a plugin, a project or a person writes over, and none of them touches the work | preview | [acts_layer_test](../omui/modules/components/base/tests/base/acts_layer_test.cpp), [acts_strips_test](../omui/modules/components/base/tests/base/acts_strips_test.cpp), [acts_correct_test](apps/mstudio/tests/cli/acts_correct_test.cpp) |
| The same workbench in a browser: the editors, the domains, the script plugins with their bounds, over a project the page keeps; what is not saved yet is said, and all that was is there after a reload | experimental | [page_test](apps/mstudio-page/tests/page_test.cpp), [project_test](modules/project/tests/project_test.cpp) |
| A workbench shared with another machine: an invitation, encrypted sessions, grants by place, time and budget, a signed book of what was done | preview | [remote_test](apps/mstudio/tests/cli/remote_test.cpp), [workbench_test](tests/workbench_test.cpp) |
| A plugin may be a program of its own, in any language, held to its memory, processor time and network, started again after an end and given up after three; plugins are packed, signed by their publisher and installed only when every byte is what was signed, from a file or by name from a catalogue | preview | [service_test](tests/service_test.cpp), [tables](examples/tables), [bundle_test](apps/mstudio/tests/cli/bundle_test.cpp), [plugins_test](apps/mstudio/tests/cli/plugins_test.cpp) |
| A settings page designed live by an agent, checked against the person's expectations | stable | [live_design_test](examples/live-design/tests/live_design_test.cpp) |

## A project

Every source file is code or data. `src/` holds what runs, `assets/` material with its source and licence, `data/` definitions and texts, `plugins/` the project's own plugins, `out/` what is made and not kept; a manifest names the entries (`film = "src/film.ts"`). `animation` comes from `"hanim"`, `music` and `sounds` from `"meng/audio"`, `film` from `"meng/video"`: each owner's module, with its types. `mstudio check` reads the layout, the types and every entry, and says each problem at its place. An app and a plugin begin through the same command (`--kind app`, `--kind plugin`); [One Dot](examples/one-dot) is a whole film.

An application on omui is designed while it runs: with `mstudio.player = { git = "https://github.com/meng-engine/mstudio", rev = "…" }` among its dependencies, `omui dev` opens it with its designer. Saved while the window is open, a change shows at once and the count stays:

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

## Agent surface

One protocol (`meng.agent`) serves a person's window, an agent's session and a command line: each request is decided, kept on record, and an edit answers its `undo`. Its subjects: `design` ([operations](modules/designer/design.ops.xdef.ts)) in an application with the designer linked; `mstudio` ([operations](apps/mstudio/mstudio.ops.xdef.ts)), the command, where `describe` and `find` say what there is and `mstudio agent design.sources <app>` reaches a running application; in the workbench `workbench` ([operations](workbench.ops.xdef.ts)), `replay` ([operations](replay.ops.xdef.ts)) and each domain's own — a project's code, films, banks and music among them: `code` ([operations](../magent/code.ops.xdef.ts)), `film` ([operations](../meng/modules/kernel/video/tool/film.ops.xdef.ts)) and `sound` ([operations](../meng/modules/kernel/audio/sound.ops.xdef.ts)), over one evaluation of its modules (`mstudio.project.content`) —; `plugin` ([operations](plugin.ops.xdef.ts)) while a plugin is written. Levels, roles and grants, plugins an agent wrote, sharing with another machine and the chained book of facts: [docs/design.md](docs/design.md). What a plugin, a bundle or a received project says about itself grants nothing (D-455).

## Packages

| Package | Label | What it is |
|---|---|---|
| `mstudio` (this directory's `src/`) | preview | The core, without omui: plugins' manifests (`plugin@1`), the workbench's layout (`workbench@1`) and a plugin's cases (`cases@1`), declared with `mstudio/define`; a new plugin's template; the plugin host, the workbench and its catalog as the design's slices arrive ([design](docs/design.md)) |
| [mstudio.plugin.cts](modules/plugin/cts) | preview | The plugin suite: manifest, decided operations, commands headless, undo byte for byte, views' explicit ids, budget, state across a reload, the author's level, the plugin's cases, a domain's design; `mstudio plugin check` runs it |
| [mstudio.assets](modules/assets) | preview | A project's assets: `asset@1` descriptions, a content-addressed store beside the history, image and font importers that replay to the same bytes, the asset browser |
| [mstudio.vector](modules/vector) | preview | The vector operations: the subject `vector` makes shapes and pen paths, reads and edits anchors and handles, and combines, offsets and transforms paths, as SVG path data over mlibs.geom; the vector tools (the plugin `vector.tools`) write what it answers through a domain's property of type `path` |
| [mstudio.part](modules/part) | experimental | Parts designed in Meng Studio: the `part@1` document (a constrained sketch, combined regions, a thickness) and the subject `part` over it — drawn, dimensioned, measured in closed form, written as STL, SVG and DXF — with the part designer (the plugin `part.designer`); not in the Web page yet |
| [mstudio.editors](modules/editors) | preview | The window and the editors any design is seen and changed with: outline, preview, properties, keys, curves, timeline, history ([design](docs/design.md#the-editors-and-the-window-mstudioeditors)) |
| [mstudio.project](modules/project) | preview | A project opened as a workbench: its domains, each by feature, the designers carried with the program, its plugins, its layout as the person left it; what the command and the page both open |
| [mstudio.designer](modules/designer) | preview | The designer: `design.*` and its catalog, the history, previews and variants, the timeline, the show; it fills omui's designer slot and passes its suite |
| [mstudio.workspace](modules/workspace) | experimental | Live Design across domains: an interface's and an animation's documents in one workspace under one history |
| [mstudio.cli](apps/mstudio) | preview | The command `mstudio`: `new`, `check`, `render`, `open`, `work list`, `work cut`, `work still`, `work film`, `plugin new`, `plugin check`, `plugin dev`, `plugin index`, `plugin list`, `pack`, `install`, `design sync`, `design film`, `agent`, `mcp` |
| [mstudio.page](apps/mstudio-page) | experimental | The workbench in a browser, over a project the page's own store keeps |
| [mstudio.player](apps/mstudio-player) | preview | The development player: omui's player with the designer linked (`mstudio-player --manifest DIR --dev`) |
| [mstudio.devhost](apps/mstudio-devhost) | stable | The development host for C++ applications (`mstudio-devhost --project DIR`) |
| [examples/plugins](examples/plugins) | preview | Four script plugins to begin from, one of each role: `contrast`, `palette`, `align`, `audit`; not packages, directories a workbench opens |
| [mstudio.example.tables](examples/tables) | preview | A project's CSV tables as a designed subject in a program of its own: the service plugin to begin from |
| [mstudio.example.live_design](examples/live-design) | stable | A subscription settings page designed live by an agent ([examples](examples/README.md)) |

The core is in [src](src), the packages in [modules](modules), the programs people type in [apps](apps), this repository's tools in [tools](tools). Nothing below depends on them: they offer themselves in their manifests, and `omui dev`, `omui build` and `meng` find them at run time ([docs/contributions.md](docs/contributions.md)).

## Status

Preview. The designer passes omui's designer slot suite on TypeScript. The `mstudio.devhost` row is stable over a preview part (the designer's history verbs).

### Known limitations

- **Not yet here** (specialised): a participant's own window over a shared workbench, from a page over `wss` too, and edits made offline merged as a branch.

## In the system

Layer 5, above meng: a product, and the designer of every application on omui. It depends on [magent](https://github.com/meng-engine/magent) (what a request is, the history, the record of the work), [mrender](https://github.com/meng-engine/mrender) and [hanim](https://github.com/Sunrisepeak/hanim) (pictures and motion), [omui](https://github.com/meng-engine/omui) (the window itself), [meng](https://github.com/meng-engine/meng) (worlds, music, sounds and films) and [mlibs](https://github.com/meng-engine/mlibs). Used by the [site](https://github.com/meng-engine/site), whose page carries the designer.

## Licence

Apache-2.0 (`LICENSE`).
