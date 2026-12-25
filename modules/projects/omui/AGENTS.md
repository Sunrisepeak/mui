# AGENTS.md — omui

The rules of the whole system (layers, single owners, agent-native design, determinism, code style, tests, records) are the system's `AGENTS.md`, published in [meng-engine/.github](https://github.com/meng-engine/.github); they hold here in full. This file adds what holds in this repository only.

## What this repository is

- The UI framework, layer 3: windows, input and UI are omui's; pixels are mrender's, motion is hanim's. It is meng's UI framework and stands on its own; it never depends on a game layer, oweb, Meng Studio or a work.
- Three parts: the framework (`src/`, its root package; `modules/`, `apps/`, `tools/`), the component library (`modules/components/`, `omui.ui.*`) and the component works (`apps/markdown-wall`, `apps/style-gallery`). Components and works use only the framework's public interface; the framework depends on neither.

## Rules of this repository

- **One tree.** Pixels, accessibility, agents and tests read the same semantic tree; a new capability is a node, a property or an operation of it before it is drawn.
- **Components draw states, never motion** (lint `motion`): how a change moves is the node's motion slot and the style pack's recipe, evaluated by hanim; one hanim Engine per host. Camera navigation is the exception, marked `MOTION-OK:` with its reason.
- **Interactive nodes have explicit ids**, never derived from their text.
- **Self-drawn on every platform**: window chrome may be native; content is always drawn here. No web front end; a webview is only an optional external surface.
- **Specification first**: a component or native module begins as a contract (`*.contract.xdef.ts`); bindings are generated (`omui-gen`). Public names at the specification's level are `openmui` (`import openmui`, `openmui.h`, the C ABI `omui*`), the implementation's `omui`.
- **Scripts are TypeScript or JavaScript only**, erasable syntax, never in the per-frame path; the hot path has no virtual calls and allocates nothing a frame.
- **The designer is not here**: omui keeps the slot, its suite (`omui.player.cts`) and the sources' interface; `omui dev` finds a designer by contribution at run time (D-313, D-314).
- **Real windows** for measurements open on the second screen (`HDMI-0`, 120 Hz) and capture only their own window; synthesized input by default.

## Checks

Run through the governor (90% of the machine at most): `omui-devtools govern -- mcpp …`.

| What | Command |
|---|---|
| The repositories below, beside it (after a clone, and when its manifests take new commits) | `mcpp run omui-devtools -p tools/devtools -- lower` |
| Lint (last line `lint: 0 problem(s)`) | `mcpp run omui-devtools -p tools/devtools -- lint`; `lint --self-test` |
| A package's tests | `omui-devtools govern -- mcpp test -p omui.core` |
| Every member | `omui-devtools govern -- mcpp test --workspace --profile ci --exclude omui.reflect` (reflection: GCC 16 alone) |
| Acceptance steps | `omui-devtools check <step>` (size, takeover, doors, templates, …); `omui-devtools atspi` for the screen reader |
| Surfaces and pages | `omui-devtools api -p <member> --check`; `omui-devtools docs --check`; `omui-devtools media --check` |
| What a commit runs on CI | `omui-devtools ci plan` (lanes in `.github/ci.lanes.xdef.json`; a push runs lint, `CI: <lanes>` in the commit's last paragraph asks for more) |

## Records

- [STATUS.md](STATUS.md): this repository's open tasks and reds, at most 200 lines, a row a task (≤ 600 characters, with its evidence).
- A commit is one checkpoint with its evidence in the body; its subject at most 100 characters. Work arrives on the `design` branch's pull request; it merges to `main` with a merge commit only when the repository is at release quality, lower repositories first.
- Detail lives in [docs/](docs); the README, like each package's, stays within 50 lines.
