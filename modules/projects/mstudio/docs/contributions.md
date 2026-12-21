# How omui and meng find Meng Studio

Founded 2026-12-18 by the repository split (D-294): the designer, its catalog and commands, the development player and host, and the Live Design example moved here from omui. omui keeps the runtime's substrate — the designer slot (`omui::player::provide_designer`) and its conformance suite (`omui.player.cts`, D-314), the sources' interface, incremental evaluation and the Replayer — and depends on nothing here.

Nothing below Meng Studio depends on it (D-313). Its packages offer themselves in their manifests, and the front ends find them at run time in the dependency graph of the project they were started in (`mlibs.project`'s contributions):

| Package | Offers | Found by |
|---|---|---|
| [mstudio.player](../apps/mstudio-player) | `[package.metadata.omui.contributes] dev-player = "mstudio-player"` | `omui dev` in a TypeScript project: the application its own designer |
| [mstudio.devhost](../apps/mstudio-devhost) | `dev-host = "mstudio-devhost"` | `omui dev` in a C++ project: the host holds the window, builds come and go |
| [mstudio.designer](../modules/designer) | `designer = "mstudio.designer"` | `omui build` and `omui-gen closure`: a program that links it has a designer |
| [mstudio.cli](../apps/mstudio) | `[package.metadata.meng.contributes] toolkit = { name = "studio", program = "mstudio" }` | `meng studio …` |

Without Meng Studio in the project, `omui dev` is development mode with hot reload and the agent endpoint, and says how to add it.

```sh
omui dev                                # with Meng Studio in the project: the development player, the designer linked
mstudio agent design.sources <app>      # a running application's design verbs, typed by the designer's catalog
mstudio mcp                             # omui's MCP server with the design_* tools
mstudio design sync                     # the design's history into git as design/<branch>
mstudio design film --out design.webm   # the history as a captioned film (meng video encodes it)
```
