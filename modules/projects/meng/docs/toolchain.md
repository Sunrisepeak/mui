# The toolchain

`meng` (package `meng.cli`) is one command and one MCP server over every project's toolkit. It is a thin composition: each project keeps its toolkit (library, catalog, a thin program and the tasks in its catalog), and `meng` wires them into one session of the tool kernel. It writes no domain logic. A command under `meng <toolkit> ...` is that toolkit's own: the same function, request and records.

## Toolkits

| Linked | Its command | Subject |
|---|---|---|
| [omui.cli](../../omui/apps/omui) | `omui` | `omui` (the project's commands), the protocol's catalogs |
| [hanim.studio](../../hanim/apps/hanim) | `hanim` | `document`, `timeline` |
| [mrender.tool](../../mrender/apps/mrender) | `mrender` | `mrender` |
| [meng.video.tool](../modules/kernel/video/tool) | `video` | `video`, with omui's views and hanim's animations as sources |

Toolkits beside or above the engine are not linked: each offers itself in its manifest (`[package.metadata.meng.contributes] toolkit`), `meng` finds it at run time in the dependency graph of the project it was started in, and runs it as its own program (on PATH, else built with mcpp). `meng toolkits` lists them.

| Offered | Its command | Under meng |
|---|---|---|
| [gongfu.studio](../../gongfu/apps/gongfu-studio) | `gongfu-studio` | `meng gongfu-studio ...` |
| [mstudio.cli](../../mstudio/apps/mstudio) | `mstudio` | `meng studio ...` |

```sh
meng hanim document.check rise.json       # the same as: hanim document.check rise.json
meng effect.check glow.effect.xdef.json   # an operation by its whole name, whichever linked toolkit has it
meng subjects                             # every toolkit's subject
meng find "check the hurtboxes"           # what answers an intent, across the toolkits
meng video render hello.view.xdef.json --out shots/
meng mcp                                  # every linked toolkit's operations to an MCP client
```

`subjects`, `find`, `describe`, whole names and `meng mcp` cover the linked toolkits; an offered one is named when an operation is not found. What holds a terminal (`omui dev`, `run`, `connect`, `mcp`) runs from a person's command line, and `meng mcp` does not list it.

## Compositions

| Package | Composes |
|---|---|
| [meng.audition](../modules/audition) | A timeline's gain automation heard on a real audio bus and seen in a headless view |
| [meng.inspector](../apps/meng-inspector) | The Inspector: a running application's tree, frames and clock; the motion workbench; the Reaction lab |
