# Meng Studio's tools

Meng Studio's programs (D-294): each a thin program over its library, its own catalog where it has one. omui and meng find the first three at run time by their contributions (D-313); neither depends on them.

| Package | |
|---|---|
| [cli](cli) | `mstudio.cli`: the command `mstudio` — `design sync`, `design film`, `agent` (omui's agent command with the designer's catalog), `mcp` (omui's MCP server with the `design_*` tools); `meng studio …` under the toolchain's entry |
| [player](player) | `mstudio.player`: the development player, `mstudio-player` — omui's player with the designer linked; what `omui dev` starts for a TypeScript application |
| [devhost](devhost) | `mstudio.devhost`: the development host, `mstudio-devhost` — `omui dev` for an application written in C++ (W16, D-154): it holds the window, the application's builds come and go inside it, and the design's history is the host's (stable, over the preview designer's history verbs) |
| [devtools](devtools) | `mstudio.devtools`: Meng Studio's tool, `mstudio-devtools` — the evaluations (eval) with the repositories' common commands (mlibs.devtools) |
