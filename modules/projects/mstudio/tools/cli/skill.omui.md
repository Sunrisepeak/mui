# Meng Studio's command line (`mstudio`)

The subject `mstudio` and its catalog, [`mstudio.ops.xdef.ts`](mstudio.ops.xdef.ts); `mstudio describe` and `mstudio find WORDS` reach it without this page.

1. **Design a running application**: start it with Meng Studio in the project (`omui dev`), then drive the designer's verbs — `mstudio agent design.sources <app>`, `mstudio agent design.edit <app> app.ts "<text>"` — or connect an MCP client to `mstudio mcp` (the `design_*` tools beside omui's `ui_*`). The procedure is the designer's skill ([designer/skill.omui.md](../../designer/skill.omui.md)).
2. **Keep the design beside the code**: `mstudio design sync` (`mstudio.design.sync`) carries the history into git as `design/<branch>`, the work tree untouched; it asks the person first (it writes references to keep).
3. **Show how it was made**: `mstudio design film --out design.webm` (`mstudio.design.film`): the development player makes the frames, `meng video render` encodes them; without meng the frames stay where they were made, and it says the command.

## Verifying

- `mstudio.design.sync` answers a record per branch (`{"branch","design","git","ref"}`); `git log design/<branch>` shows the design commits by their actors.
- `mstudio.design.film` answers a record per step it ran (`{"step","command","exit"}`): `frames`, then `film`.
