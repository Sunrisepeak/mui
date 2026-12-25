# omui.entry.launcher

Starts an omui application with the newest installed runtime that satisfies what it declares.

An application is data: its manifest names the specification's version, the capabilities it needs, or an exact runtime. Runtimes are installed side by side, a directory a version. The launcher picks one, starts it and becomes it; when none satisfies the application it says the command that installs one.

- It links no runtime, so it stays small.
- `--which` answers the choice as `runtime@1`, for a tool or an agent.
- `omui run` and `omui doctor` use the same rule.

Label: preview. How an application is run: [docs/cli.md](../../docs/cli.md).
