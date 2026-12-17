Meng Studio — Live Design's product: the application is its own designer, people and several agents work on one design, and its course replays as a work.

# Meng Studio (`mstudio`)

Founded 2026-12-18 by the repository split ([design](../../../.agents/docs/2026-12-17-architecture-repository-split-design.md) §3.3, D-294). The designer, its catalog and commands, the development player and host, and the Live Design example moved here from omui in SP8; omui keeps the runtime's substrate — the designer slot (`omui::player::provide_designer`) and its conformance suite ([omui.player.cts](../omui/player/cts)), the sources' interface, incremental evaluation and the Replayer — and depends on nothing here.

## How omui and meng find it

Nothing below Meng Studio depends on it (D-313). Its packages offer themselves in their manifests, and the front ends find them at run time in the dependency graph of the project they were started in ([mlibs.project](../../base/project)'s contributions):

| Package | Offers | Found by |
|---|---|---|
| [mstudio.player](tools/player) | `[package.metadata.omui.contributes] dev-player = "mstudio-player"` | `omui dev` in a TypeScript project: the application its own designer |
| [mstudio.devhost](tools/devhost) | `dev-host = "mstudio-devhost"` | `omui dev` in a C++ project: the host holds the window, builds come and go (W16) |
| [mstudio.designer](designer) | `designer = "mstudio.designer"` | `omui build` and `omui-gen closure`: a program that links it has a designer |
| [mstudio.cli](tools/cli) | `[package.metadata.meng.contributes] toolkit = { name = "studio", program = "mstudio" }` | `meng studio …` |

Without Meng Studio in the project, `omui dev` is development mode with hot reload and the agent endpoint, and says how to add it.

## Packages

| Package | What it is | Label |
|---|---|---|
| [mstudio.designer](designer) | The designer: the `design.*` verbs and their catalog ([design.ops.xdef.ts](designer/design.ops.xdef.ts)), the history, previews and variants in stand-ins, the timeline, the show; it fills omui's designer slot and passes its suite | preview |
| [mstudio.workspace](workspace) | Live Design across domains: an interface's view documents and an animation's documents in one workspace under one history (RC3.10) | experimental |
| [mstudio.cli](tools/cli) | The command `mstudio`: `design sync`, `design film`, `agent` (omui's agent command with the designer's catalog), `mcp` (omui's MCP server with the `design_*` tools) | preview |
| [mstudio.player](tools/player) | The development player: omui's player with the designer linked (`mstudio-player --manifest DIR --dev`) | preview |
| [mstudio.devhost](tools/devhost) | The development host for C++ applications (`mstudio-devhost --project DIR`) | stable |
| [mstudio.example.live_design](examples/live-design) | A subscription settings page designed live by an agent, checked against the person's expectations | stable |

The `mstudio.devhost` row is stable over a preview part (`mstudio.designer`, its history verbs).

## Agent surface

The designer's operations are `design.*` (MCP `design_*` under `mstudio mcp`), served in the application it is linked into at omui's agent endpoint; their names are part of the protocol. The `mstudio` command is the subject `mstudio` ([mstudio.ops.xdef.ts](tools/cli/mstudio.ops.xdef.ts)) behind the tool kernel: `describe`, `find`, and every command an operation.

```sh
omui dev                                # with Meng Studio in the project: the development player, the designer linked
mstudio agent design.sources <app>      # a running application's design verbs, typed by the designer's catalog
mstudio mcp                             # omui's MCP server with the design_* tools
mstudio design sync                     # the design's history into git as design/<branch>
mstudio design film --out design.webm   # the history as a captioned film (meng video encodes it)
```

## Status

Preview. The designer passes omui's designer slot suite on TypeScript (an edit on screen the frame after its answer, commit, discard, a refusal with its way out). The workbench and the interfaces of D-151 and D-160 (multi-agent canvas, history browser, replay editor) are not yet built.
