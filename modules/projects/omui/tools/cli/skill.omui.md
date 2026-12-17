# omui — the project's commands, for an agent

What the commands are, their arguments and effects: `cli.ops.xdef.ts` (the `omui_*` tools of `omui mcp`, or `omui <command>` in a shell: records a line each). This page is the order to use them in.

## Make, run, check, ship

1. `omui doctor`: what is installed. A required tool missing (`mcpp`, `xlings`) is the person's to install. Say which, and stop.
2. `omui new NAME`: a project from a template (`app-ts` unless asked). It writes a directory to keep, so the person is asked first. Never answer for them.
3. `omui dev`: the application in development mode — hot reload and the agent endpoint; with Meng Studio in the project, with its designer (Live Design, `design_*` under `mstudio mcp`). From here the work goes through the application's own tools (`ui_*`), not through files.
4. `omui check`: the TypeScript against the API the application registers. Fix every problem it lists before running the tests. `--portable` also reports what ties the scripts to omui.
5. `omui test`: the project's tests. A failure is a fact to read (its records), not to retry blindly.
6. `omui build --release`: what people get, with no designer linked.
7. `omui package`: an artifact to hand out. It writes something to keep, so the person is asked first.

## The design's history

Live Design's history (`.omui/design/`) is Meng Studio's to carry: `mstudio design sync` into git, `mstudio design film` as a film. With Meng Studio in the project, `omui dev` starts its development player; without it, `omui dev` says how to add it.

## How it is verified

Every operation answers records (its data, an error with its ways out, the result with the exit code: 0 done, 1 failed, 2 arguments that make no request). A command that writes something to keep (`new`, `package`, `design sync`, `design film`) needs the person's answer. With MCP, the client asks them. Without one, the tool refuses until it is called again with `answer: "yes"`, which only the person's own word allows.
