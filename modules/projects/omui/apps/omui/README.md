# omui

The command of an omui application: a project from its start to its package, the running application operated by an agent, documents checked.

```text
omui new NAME [--template app-ts]   a project (omui templates lists them)
omui dev [--headless] [-- ARGS]     development mode: hot reload and the agent endpoint; with Meng Studio, live design
omui run [--release] [-- ARGS]      the application as it ships
omui build [--release | --web]      the program, or a page with its first screen as static HTML
omui test [-- CASES]                its tests
omui doctor                         which tools are there, which are missing, and the project's health
omui agent snapshot <app>           the running application: also find, act, wait, capture, timeline, undo …
omui page …, omui connect           the same for a page, and the bridge between a page and an agent
omui mcp                            every operation as an MCP tool
```

- The project commands go over mcpp: omui's build steps are mcpp plugins, so `omui build` and `mcpp build` give the same.
- The installed tool carries the player: a TypeScript application is made and run without a compiler.
- Output is one JSON record a line. The exit code: 0 done, 1 failed, 2 needs an answer, 3 not ready.
- `omui agent sweep <app>` performs every action of every node and checks that what is undone is undone.

## Agent surface

Every command is an operation of a catalog ([cli.ops.xdef.ts](cli.ops.xdef.ts); the application's own are [omui.agent](../../modules/agent)'s), served as a command line, over MCP and as a protocol by the agent kernel's host. Effects are declared; an irreversible or external one asks for `--answer`; `--dry-run` says what would happen; `--actor` names who asks.

Films are not its part: they are Meng Studio's and meng's. The whole reference: [docs/cli.md](../../docs/cli.md).
