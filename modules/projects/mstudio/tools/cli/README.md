# mstudio — Meng Studio's command line

`mstudio` is Live Design's commands over omui's (D-294). They were `omui design …`; they moved with the designer, so omui's command line carries no designer and finds Meng Studio's development player at run time.

```text
mstudio open [--dir DIR] [--document NAME] [--png FILE]
                                         the workbench's window on a project: hanim's documents in the outline and the
                                         preview (mstudio.editors), the workbench and the documents served to agents
mstudio plugin new NAME [--role view|domain|service] [--dir DIR] [--author agent:NAME]
                                         a script plugin that passes the suite as written: manifest, catalog, code, an
                                         editor's view with explicit ids, a domain's design, its cases
mstudio plugin check [DIR]               Meng Studio's plugin suite (mstudio.plugin.cts) on it: a record a case, exit 1
                                         when one failed, 2 when there is no plugin
mstudio plugin dev [DIR] [--seconds S]   the plugin served at mstudio.plugin.<name> while it is written: a change of
                                         its files reloads it, its state kept
mstudio design sync [--dir DIR]          Live Design's history carried into git as design/<branch>, the work tree untouched
mstudio design film [--out F] [--branch B] [--fps N] [--seconds S]
                                         the history as a captioned film: the development player makes the frames,
                                         `meng video render` encodes them
mstudio agent <verb> <app> …             omui's agent command with the designer's catalog: design.* typed by it
mstudio mcp                              omui's MCP server with Live Design's verbs as design_* tools
```

Every command is an operation of its catalog ([`mstudio.ops.xdef.ts`](mstudio.ops.xdef.ts)), the subject `mstudio` behind the tool kernel: `mstudio describe`, `mstudio find WORDS`, `mstudio <command> --help`. `open` and `mcp` hold the terminal: a person's command line runs them. `mstudio agent` and `mstudio mcp` are omui's own command and server (`omui::cli::agent`, `omui::cli::serve_mcp`) given the designer's catalog (`omui::cli::Verbs`): omui types and lists the verbs a tool above it carries, and knows none itself.

It offers itself to meng (`[package.metadata.meng.contributes] toolkit = { name = "studio", program = "mstudio" }`): `meng studio …` runs it.

Tests: `mcpp test -p mstudio.cli` (plugin new, check and dev; design sync into git, the designer's verbs typed, the MCP server's design_* tools and their hints).
