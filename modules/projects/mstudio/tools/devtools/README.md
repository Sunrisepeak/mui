# mstudio.devtools

Meng Studio's tool, `mstudio-devtools`: the repositories' common commands ([mlibs.devtools](../../../../../tools/devtools)) for this repository — `lint`, `ci plan` and `ci request`, `govern`, `api`, `docs` and the rest — and Meng Studio's own: the evaluations that use what they judge (`eval`), moved from omui's tool (design 2026-12-17 §5.1), and the check of the editors in real windows (`check states`). The system's tool composes the same commands with the rest of the tree's.

Each evaluation asks a real agent (a fresh `claude -p` session, or codex) in an empty directory of its own and checks the outcome on the subject's own state or numbers, never on the agent's word; an agent that cannot run (a quota, a login) is recorded as unavailable, neither a failure nor a pass. The sets are this repository's `tests/eval` (found in this tree through the repositories' table, `mlibs.devtools.repos`'s `in_tree`).

```sh
mstudio-devtools eval compare sheets|judge|record SUBJECT …   # side by side, blinded, unblinded into ahead / par / behind (D-135)
mstudio-devtools eval tasks run|baseline|summary SET …        # goals in words through omui mcp --way; the outcome on the program's state
mstudio-devtools eval animate …                               # briefs animated without a GUI, graded by hanim's samples
mstudio-devtools eval duel [P1] [P2] …                        # two agents play the fighting game by turns; a third analyses the recording
mstudio-devtools eval cold-start SET …                        # a fresh agent, one program, one task in words (D-186, D-192)
mstudio-devtools eval film SET --with TOOL …                  # the same film asked of an agent with each tool, graded by its frames (EV1, EV9)
mstudio-devtools eval exact FRAMES --scene disc|needle|streak --with TOOL   # a tool's frames held to the exact coverage of each pixel (EV9)
mstudio-devtools eval hot-reload --omui … --program … --app-dir …   # save to screen, at p95 (W2)
```

The data kinds the evaluations read are this package's (`eval`, `tasks`, `compare`, `coldstart`, `filmtask`, `log`, `briefs`; mlibs.xdef's registry, D-209).

## `check states`

The editors' widgets (curve, graph, dope sheet, timeline, manipulator, weight brush, 3D viewport) and the designers, each in a real window at rest, hovered, pressed, dragged part of the way and focused by the keyboard.

```sh
mstudio-devtools check states --screen HDMI-0 [--only A,B] [--sheets] [--list] [--out DIR] [--mstudio PATH]
```

A widget's window is this program's own (`check states-window NAME`, a fixed document); a designer's is `mstudio open` on a project made under `target/states/work/` (`--mstudio` names one built with the profile `dev`: another refuses input given as a person's). Both are driven at their agent endpoint — synthesised input addressed to places in nodes, captured by the window itself —, so the person's pointer is never moved and their keyboard never taken (a window opened by `OMUI_OPEN_AT`, or `--screen`'s monitor). A state fails when its picture is the one at rest, and `focus` also when no ring of the theme's `focus` colour came with it; a state a target has no way to be in says why in the list (`none`). The list is data: [editors.states.xdef.json](editors.states.xdef.json) (`states@1`: a scene's window, what brings it there (`setup`: a press, or an agent's `ask`), its targets). Pictures, a sheet a scene and `report.json` go to `target/states/`; `--sheets` writes each designer's sheet into its README's `media/`.
