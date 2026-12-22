# apps

Meng Studio's programs for people and agents (D-294, D-327): a directory a program, named by the command people type. Each is a thin program over its library, its own catalog where it has one. omui and meng find them at run time by their contributions (D-313); neither depends on them.

| Directory | Package | The command |
|---|---|---|
| [mstudio](mstudio) | `mstudio.cli` | `mstudio`: `open`, `plugin new`, `plugin check`, `plugin dev`, `design sync`, `design film`, `agent` (omui's agent command with the designer's catalog), `mcp` (omui's MCP server with the `design_*` tools); `meng studio …` under the toolchain's entry |
| [mstudio-page](mstudio-page) | `mstudio.page` | `mstudio-page`: the workbench in a browser over a project the page keeps; packed by `mcpp pack --target wasm32-emscripten --profile web --pkg-format dist-toy` |
| [mstudio-player](mstudio-player) | `mstudio.player` | `mstudio-player`: the development player — omui's player with the designer linked; what `omui dev` starts for a TypeScript application |
| [mstudio-devhost](mstudio-devhost) | `mstudio.devhost` | `mstudio-devhost`: the development host — `omui dev` for an application written in C++ (W16, D-154): it holds the window, the application's builds come and go inside it, and the design's history is the host's |
