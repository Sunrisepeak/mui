# Designing live (Meng Studio's designer, development mode)

With Meng Studio in the project, `omui dev` starts its development player, and the application is its own designer (D-149). Its operations are Live Design's catalog, [`design.ops.xdef.ts`](design.ops.xdef.ts) (parameters and effects there; over MCP each is a `design_*` tool of `mstudio mcp`, over the protocol `invoke` {verb}; `mstudio agent <verb> <app>` from a command line). The procedure:

1. **Begin** with `design.begin`, saying what the session is for. From then every step is a commit of the design's history that says it, and the person sees your presence.
2. **Read before writing**: `design.sources` (what runs now) and `design.api` or `describe` with `api: true` (what there is to write with — the same as `omui describe --api`; `omui check` type-checks against it). Find what to change from what you saw: `design.locate` maps a node to the line that built it, and a line to its nodes.
3. **Change in the smallest form that says it**: `design.set`, `design.insert`, `design.remove` for one node (they edit the TypeScript where the node was built, laid out like the code around it); `design.edit` with a whole text when a change is structural or the node was not built in a list of children. A text that does not run is refused with its way out, and nothing changes. Each step is presented — written in, grown, dissolved — so the person can follow; `design.pace` sets how fast.
4. **Show before deciding, when it is the person's to decide**: `design.preview` for one structural change (a ghost of it over the application, `split` side by side), `design.variants` for a matter of taste (2–6 stand-ins on a board, each a branch). The person accepts, rejects or picks; do not pick for them.
5. **Write down what is wanted as facts that can be checked**: `design.expect` (a query that holds, or how something moves, measured in a twin), then `design.check`. Report facts ("springs 18 %, more than 10 %"), propose the fix, and apply it when the person agrees.
6. **Hand over** (`design.handover`) when the person wants to try it; when they are done, `design.check` again, and keep their demonstration as a test with `design.save_scenario` (`design.replay` plays it).
7. **Use the history instead of undoing by hand**: commit, branch to try another way, switch, diff, merge, revert (a new commit — nothing is lost), tag. `design.timeline` shows the person the history as one picture they can press or drag through; you move through it the same way. `design.film` makes the history a captioned film (`mstudio design film`); `mstudio design sync` carries it into git.
8. **Finish**: `design.commit` writes the edits to the files (the TypeScript is the one source), or `design.discard` drops them.

## Verifying

- What each verb did is in its answer: the semantic changes, the time, the lines it changed; `design.check` gives the facts against what was expected.
- The pixels after: `ui.capture` (the same renderer as on screen); an edit is on screen the frame after its answer (omui's designer slot suite, omui.player.cts, case designer.edit.frame).
- The history after: `design.history` lists the commits; `design.history.diff` shows what a step changed.
