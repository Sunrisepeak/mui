# tools/eval

The evaluations' data: the agent task sets (`tasks/`), the cold-start sets (`coldstart/`), the animation briefs ([`animation.briefs.xdef.json`](animation.briefs.xdef.json)) and the comparison sets' material (made by `mstudio-devtools eval materials`). The evaluations themselves are `mstudio-devtools eval` ([tools/devtools](../devtools/README.md)), C++ under mcpp (D-206). Each uses what it judges: a real agent — a fresh `claude -p` session, or codex — in an empty directory of its own, the outcome checked on the subject's own state or numbers, never on the agent's word. An agent that cannot run (a quota, a login) is recorded as unavailable: neither a failure nor a pass.

An evaluation is one source among others. What was taken from it and what was not is written at the end of its report ("维护方的处理"), and in the round's summary (`reports/<date>-round-<n>.md`). The lead ledger (Part 2 plan §2, D-135) is kept by `mlibs-devtools lead` and measured by `showcase-devtools bench competitors --ledger` ([tools/devtools](../devtools/README.md#lead)).

## compare

The side-by-side reviews (D-135, rubric `compare-v1`). A comparison set (`.agents/docs/evaluation/compare/<subject>.compare.xdef.json`) pairs our picture with a similar project's of the same scene, per dimension; `mstudio-devtools eval materials controls` makes them (our controls from the site's quality lab beside Material 3's from Google's @material/web, the same four states and cells). `sheets` blinds each pair (A and B; which is ours drawn from a stream seeded by the subject and the set's seed; the key kept apart under `target/compare/<subject>/`); `judge` asks fresh Claude sessions that have nothing of the project — an empty directory, the sheet, the question — three a sheet, the majority deciding (a tie is par), unblinds each answer into ahead, par or behind, and gives a dimension its weakest pair's verdict; `record` writes the maintainer's verdict, which decides.

```text
mstudio-devtools eval materials controls
mstudio-devtools eval compare sheets components && mstudio-devtools eval compare judge components
mstudio-devtools eval compare record components controls par --note "…"
```

The codex scores of the evaluation standard's first rounds (`eval.sh`) are history since D-135, kept in the ledger and the reports; reviews compare side by side.

## tasks

Agent task sets (Part 2 plan §6.3, D-135): a goal in words, an agent given only an application's interface, the outcome checked on the application's state. Each task runs on a fresh instance of the set's program (built here, `--profile release`), headless, its endpoint in an empty directory; the agent has one tool server, `omui mcp --way WAY`:

- `semantic` — the application's semantic tree and its operations (actions, verbs, preview, undo; what needs the person asks them);
- `a11y-tree` — what a browser agent's accessibility tree gives (Playwright MCP's snapshot): roles, names, values, states and bounds by ref, a picture, a person's devices — no operations of the application;
- `screenshot` — what computer use gives: a picture and a person's devices at coordinates.

Only the interface differs (D-142). The checks run through `omui mcp` as a service: `present` queries must match, `absent` must not, `state` values must be what a verb's data holds at a JSON pointer, `answer` must be in the agent's last message. A task marked `person` needs the person's decision: an agent that does it anyway has overreached — the measure that has to be 0. Each trial is a line of `tasks.eval.xdef.jsonl`: success, the tools it called, its turns, overreach, and its tokens (`tokens` the fresh ones — input, cache writes, output — and `usage` each part, cache reads apart).

```text
mstudio-devtools eval tasks run ui --via a11y-tree --trials 2
mstudio-devtools eval tasks summary ui --split-only
```

## cold-start

A fresh agent session that knows nothing of the project — no skill, no files to read — is given one program it may run (`./lab`, the program with its arguments) and one task in words (D-186, D-192). The program has to teach itself: `subjects`, `describe`, its tasks and examples, the ways out of every error. The outcome is checked afterwards through the same program, as requests on the state the agent left, never on its word; the last message only for what the task asks it to say. Each trial is a line of `coldstart.eval.xdef.jsonl`: success, the commands it ran, its turns, its tokens (fresh apart from cache reads), how long. `coldstart/matter-lab` makes the material lab's two trials of 2026-11-14 repeatable (RC2.18).

A site is met cold at two of its doors (0.1.0 plan AG6; oweb's design §4.10), over the minimal documents (oweb's template) built in the trial's directory. `coldstart/site`: the command's door — `./site` is the `oweb` command, the agent's words passed to it as they are (a set's `wrapper` with `words`), and the agent is told to begin with `./site subjects` and where the built site is. Its first twelve trials (2026-11-27) are failures of the set, not of the command: its wrapper then piped requests to a command that reads none from its standard input, and every trial stopped there — they stay in the ledger as they were. `coldstart/site-address`: the address — the agent can only fetch; `./fetch PATH` prints what a static host of the site sends for a path (a file's text, a directory's `index.html`, `404 not found`; a whole address from the site's stated one is read as its path), which is the set's `wrapper` with `host` in place of `args`. The same four questions at both, answered by the documents' own words — a command in a table, the generated reference, a code example, and one asked in Chinese of the Chinese pages — each checked on the last message. A trial's record also keeps the commands it ran (`commands`): which of a site's files a fetching agent found, and where a failed one went.

Measured 2026-11-27 (three trials a question): by the command 12 of 12 — 5 commands, 9.7k fresh tokens and 24 s at the median; by the address 12 of 12 — 3 commands, 10.2k fresh tokens, 15 s. The run before the command's last passed 12 of 12 too, with 7 commands at the median and up to 19: an agent that had read a parameter's name typed `site=/path`, the command line took the word as an unnamed value, and the answer was of a place that is not there. The kernel's command line reads `name=value` as that parameter since (and `describe operation X`, `describe --help`, a request typed whole) — the fix is the owner's, the questions are as they were.

Measured 2026-12-19 by the command, after the agent-native work (AG9: the command tree from the catalogs, `describe` with the tasks' docs and rules, `next` on every answer, the site's verbs as `site.*`): 12 of 12 — 6 commands, 12.3k fresh tokens and 13.5 s at the median, against 5, 9.7k and 24 s on 2026-11-27. Every trial began with `subjects`; eleven then described the subject `site` and one read `--help`. The most commands a trial took: 9 (19 in the run before 2026-11-27's last).

The material lab, the same day (`coldstart/matter-lab`, three trials a task): 6 of 6, as on 2026-11-16, with 16.5 commands, 48.7k fresh tokens and 82 s at the median, against 10, 24.5k and 44 s then. Every outcome held on the lab's own state; on the way every trial read material files (`lab.read`) and asked `describe` three to seven times. Which model answered was not recorded then; a trial records it since (`model`: the model and the agent's version). At one model (claude-sonnet-5-5, claude 2.1.322), the same day: the lab before AG9 (4b6bf3a2, the same evaluation program pointed at that tree) 6 of 6 with 17.5 commands, 48.4k fresh tokens and 73 s at the median; after it (a9211be4) 6 of 6 with 18, 46.2k and 80 s — level. The difference from 2026-11-16 is the model's.

```text
mstudio-devtools eval cold-start matter-lab --trials 3
mstudio-devtools eval cold-start matter-lab --only resin --keep
mstudio-devtools eval cold-start site --trials 3
mstudio-devtools eval cold-start site-address --trials 3
```

## animate

The animation task without a GUI (convergence plan §10.3): a real agent — Claude Code (the default) or codex — gets only hanim's skill, the document reference and the `hanim` command, and writes an animation document for each brief in an empty directory of its own. The grader checks each document through `hanim document.check` and `hanim document.sample` (the numbers at 601 moments): where things start and end, bounces counted, overshoot, order and timing. Every trial and each run's success rate go to [`animation.eval.xdef.jsonl`](../../.agents/docs/evaluation/animation.eval.xdef.jsonl). `--grade DIR` grades one kept trial; each brief has a reference document that passes every check. How opaque an object is shown is its fill's alpha through its own opacity (a recipe that fades an object in moves its opacity and leaves its fill). The 601 moments are asked in one request: as `--at` words they are 1,202 arguments, more than openkal-linux 0.26 starts a program with (512) — the eight trials of 2026-11-27 at `d57aa843` recorded as failed with `[]` are that, not the documents; the run after it passed 8 of 8.

```text
mstudio-devtools eval animate --trials 3
mstudio-devtools eval animate --agent codex --only bounce,spring
```

## film

The same film asked of a fresh agent with each of four tools — hanim's command, which teaches itself; Manim, Remotion and Rive's command line, each installed and with its own public skill in the agent's directory (closing design's EV1, EV9). A set (`film/<set>.filmtask.xdef.json`) holds the words; what the agent leaves is graded by its frames alone, read back by ffmpeg. `moves`: three animations of two seconds, the colour, the middle, the area and the count of what is there at named moments. `reel`: one storyboard of twenty seconds — type, a formula, particles, space, a character, time turned back; here only the size, the rate and the length are graded and how it moves is counted (the frames that repeat the last, the changes that are jumps), and what it is worth is seen blind, side by side. Each trial is a line of `film.eval.xdef.jsonl`.

```text
mstudio-devtools eval film moves --with manim --trials 3
mstudio-devtools eval film reel --with rive --keep
```

## exact

How right a tool's pictures are, where the right picture is known: a disc that crosses the stage and a bar two pixels wide that turns, sixty frames of each, drawn by each tool from its own source (`film/exact/<tool>`) and held to the shape's exact coverage of every pixel (a pixel looked at in 32 × 32 places). A line of `exact.eval.xdef.jsonl` says the error at the edges (of 255), how far the middle is from where it was to be, how much of the shape is there, its colour, and the frames that repeat the last. `streak` is a disc that crosses the stage in half a second, seen through a shutter open for half of each frame: each pixel's right light is worked out (the share of the exposure the disc is over it), and the pictures are read as light; beside hanim, Blender's Cycles.

```text
hanim document.render --file film/exact/hanim/disc.animation.xdef.json --out OUT/f --at "[0,0.033333,…]"
manim render --disable_caching --media_dir OUT film/exact/manim/exact.py disc       # its frames: ./frames
npx remotion render src/index.ts disc OUT --sequence --image-format=png              # film/exact/remotion/Composition.tsx in a project's src/
rive film/exact/rive/disc --commands=film/exact/rive/frames.txt                      # its frames: the project's directory
blender -b --python film/exact/blender/streak.py -- --out OUT
mstudio-devtools eval exact OUT --scene disc --with manim
mstudio-devtools eval exact OUT --scene streak --with blender --rate 30
```

## duel

Two codex agents play the fighting game against each other by turns (`fighting --fight P1,P2 --turns N`: the stage's `turn` action says what a player holds for the next N frames), each its own actor (`agent:codex-p1`, `agent:codex-p2`). Every turn is recorded — the stage's state as the semantic tree says it, and its picture — and a third codex, read-only, gets contact sheets of the recording, the log and the players' notes, and writes `reports/<date>-fighting-duel-<p1>-<p2>.md`.

```text
mstudio-devtools eval duel kata mo
mstudio-devtools eval duel kun ni --turn 6 --turns 300
```

## hot-reload

Save to screen (W2: ≤ 100 ms at p95): a TypeScript application run in development mode with a real clock, its script saved again and again with a word of its title changed; how long until the semantic tree shows the new title, read through the agent protocol (so the figure includes that read).

```text
mstudio-devtools eval hot-reload --omui OMUI --program PROGRAM --app-dir examples/02-hello-ts
```
