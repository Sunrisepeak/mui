# meng's tools

The toolchain's total entry and the tools built on the whole engine (D-305; design 2026-12-17 §4.5: a repository's project entries live in `tools/`).

| Package | Program | What it is |
|---|---|---|
| [meng.cli](cli) | `meng` | The total entry: one command and one MCP server over every project's toolkit, each command behaving as it does on its own |
| [meng.inspector](inspector) | `meng-inspector` | The Inspector: a world's fields and motion read, edited, stepped and replayed, by a person or an agent |
| [meng.audition](audition) | `meng-audition` | A timeline's gain automation heard and seen: a WAV, an omui view's frames and a report |
| [meng.devtools](devtools) | `meng-devtools` | meng's tool: the repositories' common commands (mlibs.devtools: lint, ci, govern, api, docs …) for this repository |
