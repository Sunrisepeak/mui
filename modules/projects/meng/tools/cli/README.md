# meng

The toolchain whole: one command and one MCP server over every project's toolkit, each command behaving as it does on its own (internal code name, D-208).

| Capability | Label | Packages | Evidence |
|---|---|---|---|
| One command and one MCP server over every toolkit, each command as it is on its own | experimental | `meng` | [cli_test](tests/tool/cli_test.cpp) |
| The Inspector: a running application's tree, frames and clock; the motion workbench; the Reaction lab | stable | `meng.inspector` | [inspector_test](../inspector/tests/inspector_test.cpp), [motion_test](../inspector/tests/motion_test.cpp) |

It is a thin composition (convergence plan §4.5, D-203, D-204). Each project keeps its toolkit:
- the library and its operations;
- the catalog (`<product>.ops.xdef.ts`);
- a thin program;
- the tasks in its catalog.

This project only wires those toolkits into one session of the tool kernel (mlibs.agent, T0). Everything it can do can be found in some project's toolkit. It writes no domain logic.

| Toolkit | Its own command | Its subject | Its project |
|---|---|---|---|
| [omui.cli](../../../omui/tools/cli) | `omui` | `omui` (the project's commands), the protocol's catalogs (`omui agent`, `omui page`) | omui |
| [hanim.studio](../../../hanim/studio) | `hanim` | `document` | hanim |
| [hanim.timeline.tool](../../../hanim/timeline/tool) | `hanim-timeline` | `timeline` | hanim |
| [mrender.tool](../../../mrender/tool) | `mrender` | `mrender` | mrender |
| [meng.video.tool](../../kernel/video/tool) | `video` | `video` (here with omui's sources, composed by meng' `films()`: a view's film, data modules anywhere; `mstudio design film` runs it) | meng |

The toolkits beside or above the engine's layers are not linked: each offers itself in its manifest (`[package.metadata.meng.contributes] toolkit`), and meng finds it at run time in the dependency graph of the project it was started in (D-305, D-313, [mlibs.project](../../../../base/project)'s contributions) and runs it as its own program — on PATH, else built with mcpp in its package's directory. `meng toolkits` lists them; an operation none of the linked toolkits has says which ones the project offers.

| Toolkit offered | Its command | Under meng | Its project |
|---|---|---|---|
| [gongfu.studio](../../../gongfu/studio) | `gongfu-studio` | `meng gongfu-studio …` | gongfu |
| [mstudio.cli](../../../mstudio/tools/cli) | `mstudio` | `meng studio …` | Meng Studio |

The compositions that are more than one project's toolkit live here too (D-204):

| Package | What it composes |
|---|---|
| [meng.audition](../audition) | A timeline's gain automation heard on a real audio bus and seen in a headless omui view (hanim.timeline, meng.audio, omui) |
| [meng.inspector](../inspector) | The Inspector (`meng-inspector`): a running application's semantic tree, a node's details, frame times, its pipeline and clock (omui); the motion workbench over an animation document (hanim.studio); the Reaction lab over cellular projects (meng.cellular) |

```sh
meng hanim document.check rise.json        # the same as: hanim document.check rise.json
meng omui build --release                  # the same as: omui build --release
meng effect.check glow.effect.xdef.json   # an operation by its whole name, whichever linked toolkit has it
meng gongfu-studio fighter.check showcase/fighting/fighters   # a toolkit the project offers (found at run time)
meng toolkits                              # the toolkits the project offers
meng subjects                              # every toolkit's subject
meng video render hello.view.xdef.json --out shots/   # the video toolkit with omui's view source
meng find "check the hurtboxes"            # what answers an intent, across the toolkits
meng mcp                                   # every toolkit's operations to an MCP client
```

A toolkit's command under `meng <toolkit> …` is its own command: the same library function, the same request, the same records.

An operation's whole name reaches it in the one session that holds every subject. What holds a terminal (`omui dev`, `run`, `connect`, `mcp`) runs from a person's command line, as under `omui`; `meng mcp` does not list it.

## Agent surface

Nothing of its own: each toolkit's subject and catalog are its project's package (lint `agent-surface`: a composition). `meng subjects` lists them, `describe` and `find` reach across them, and every request is decided and answered by the subject that holds the operation.

## Experimental (release 0.1, D-199)

- **Target** (plan §4.5, RC3.10): the toolchain's whole is one entry and one workbench: each project's toolkit reached the same way alone or composed, and the cross-project tools (the inspector) here as compositions.
- **Now**: the unified command and MCP server over the linked toolkits, and the toolkits a project offers (gongfu's studio, Meng Studio's `mstudio`) found at run time and run as their own programs; the Inspector composed here. Live Design's composition of the interface's and hanim's design adapters in one workspace is Meng Studio's (`mstudio.workspace`, D-294), as the designer is.
- **Gap**: the workbench (an omui application composing the toolkits' panels and the workspace's history); the workspace reached through `meng` as operations; the interface's live script sources (the player's) as an adapter beside the view documents'.
- **Limits**: nothing of its own beyond the wiring: a toolkit neither linked into it nor offered by the project is not reachable through it; an offered toolkit runs as its own program, so `subjects`, `find`, `describe`, whole names and `meng mcp` cover the linked ones only (an offered one is named when an operation is not found).
- **Graduation to preview**: the workbench, with a headless case that drives every toolkit through one session.

## Known limitations

Each names the level it is solved at (D-179: foundation, part, specialised, application).

- **No workbench yet** (application): the toolkits are composed as one command and one MCP server; the omui application composing their panels and the workspace's history is owed.
- **Only what is linked or offered** (part): an offered toolkit (gongfu's studio, Meng Studio) is reached as its own command, `meng <name> …`; its operations are not in the one session (a subject over another program's command line, in the tool kernel, is owed).

## Closure exceptions

- **7**: a composition has no scene of its own to budget: every operation it reaches is its toolkit's, measured where that toolkit's project budgets it (tests/bench), and a bench scene here would link every toolkit into the bench's release build.
