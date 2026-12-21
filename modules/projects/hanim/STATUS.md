# STATUS — hanim

This repository's open tasks and reds, at most 200 lines; a row a task (at most 600 characters, with its evidence). Dated facts; what is done is in the commits. Started 2026-12-18 from the system's record of the same tasks.

## Tasks

| Task | State | Evidence and what is left |
|---|---|---|
| FE4 Lottie playback; a show's direction | Lottie done (ThorVG; ledger owed); the director steps 1–2 | Lottie 0.879 ms a frame, ThorVG 0.925 (2026-11-27). Director: `hanim::timeline::direct` — beats to states, camera, captions, markers; rules `direction@1`; the same text hash on GCC and Wasm. Next: the show measured by its consumers (Meng Studio's `design.show`) |
| The layout (D-327) | done | the core at the root (`hanim.core` and `hanim.timeline` into `sunrisepeak.hanim`: `default-features = false` is the core, `timeline` a feature; `control` into `agent`); `modules/`: `visual` (the bridge to mrender, with `hanim.render.vector`), `rhi`, `skeleton`; `apps/hanim`, the `hanim` command with the subjects `document` and `timeline` (`hanim-timeline` merged in); README 49 lines (2026-12-20) |
| AG10 H1–H3: hanim's documents in Meng Studio's generic editor (`meng.agent.design@1`) | done (2026-12-20) | `Documents` given a directory is a designed subject: nodes, typed properties written by `document.set`, structure by `insert`, `remove`, `move` (by node or file and pointer), time, preview, `at` by the raster's object ids; edits spliced at a pointer, a change and its inverse byte for byte (`design_test`: the suite's 12 cases pass, 18 cases). H3 (61685748): each edit answers its changes by address and the request that takes it back; `design.changes.follow` passes |
| A cold start's finding | done (2026-12-20) | an agent's `fade_in` beside a drop on one object was refused (`scope-conflict`); a group's effect chain is now its leaves' chains in author order, each leaf sampled at its own eased progress (2c74848a); the cold-start set `studio-fade` 3 of 3 after it, 0 of 3 before |
| Closure item 9, independent use | owed | the probes (`tools/consumers/`) build from paths; from published packages once the channel publishes them (closure page, 2026-11-18) |
| HA1–HA2 animation state machines and bindings (D-358) | done (2026-12-21) | `hanim.machine` (feature `machine`, preview): mlibs.statechart's charts whose states play sources, layers crossfaded by nested weights, a machine a function of its input timeline (any instant sought to the same bits); bindings by a range or a curve, both ways through the map's inverse (d1be43d9, b5b15d52; `machine_test`). Owed: the skeleton's state machine on it (HA7) |
| HX6 machine documents and the subject `machine` | done (2026-12-21) | kind `machine@1` (`read`, `tried`, `spans`; `defineMachine` in "hanim/define"); the chart read by mlibs.statechart's reader with hanim's keys beside it; the subject `machine` (six operations), over a directory a designed subject: the design suite passes (preview unsupported), its time the trial's state spans; Meng Studio's hanim domain offers it (`machine_tool_test`, `machine_test`); a state's `at` (where a designer draws it) and `check`'s lengths, `taken` and fades for the state machine designer |
| HX7 rig documents, masks and the subject `rig` | done (2026-12-21) | `flat::Mask` (an outline cutting the slots after its own up to `until`, `inverted`; drawn before what it cuts, closed by `closes`); kind `rig@1` (`hanim.skeleton.rig`, feature `rig`: names resolved, problems at pointers); the subject `rig` (rig.ops.xdef.ts: check, at, set, insert, remove, move; the changes shared with `machine` as `edit::change`), over a directory a designed subject with a picture (masks as track mattes); Meng Studio's hanim domain offers it (`rig_test`, `rig_tool_test`; docs/rig.md) |
| HA3 turns between two drawings (D-360) | done (2026-12-21) | `hanim::Turn`: the least-squares similarity between a matched part's two ends, raised to the power t — points on arcs about its fixed point, the rest along lines, the ends exact; `hanim.visual`'s `Options::turn` (paths over all contours; transforms by mlibs.math's polar form); the recipe `turn`. A quarter-turned arrow keeps every point within 1e-3 of its distance to the centre, the straight morph cuts to 0.71 (`turn_test`, `shape_test`). omui's tree chevron is drawn under a turn about its centre, so `mix` already turns it |
| Skeletons' later stages | open (part) | blend spaces, inertialised transitions, IK and motion matching: interfaces reserved in `hanim.skeleton` |
| The repository's place | to do at the switch | hanim is in `Sunrisepeak/hanim`, outside the organisation: the system's cut-over pushes, proposes and merges it with its owner's login (the table's `account`), as it does every other repository; the 2024 tree is kept as the tag `legacy-2024` and replaced by a pull request |

## Reds

Kind: R regression, E environment, F flaky or time, T test expectation.

| # | Failure | Where; since | Kind | State |
|---|---|---|---|---|
| 2 | `hanim.render.vector.pcm` has no rule (a consumer's `hanim` feature) | Web build | E (mcpp) | the workaround left with its site on 2026-11-21; to see at the next Web build whether mcpp still needs it |
