# mstudio.devtools

Meng Studio's tool, `mstudio-devtools`: the repositories' common commands ([mlibs.devtools](../../../../../tools/devtools)) for this repository — `lint`, `ci plan` and `ci request`, `govern`, `api`, `docs` and the rest — and Meng Studio's own: the evaluations that use what they judge (`eval`), moved from omui's tool (design 2026-12-17 §5.1). The system's tool composes the same commands with the rest of the tree's.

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
