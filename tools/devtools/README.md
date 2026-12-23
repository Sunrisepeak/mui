# mlibs.devtools

The repositories' common tool (design 2026-12-17 §5.1): the checks every repository of the system runs on itself, as a library and its program `mlibs-devtools`. A repository's own tool, `<repository>-devtools` (omui's is [omui-devtools](../../modules/projects/omui/tools/devtools)), is these commands with its own checks; the system's tool composes every repository's over the whole tree.

## ci

A CI run read row by row: each failing member, program and case with its first lines, set against the [red list](../../.agents/docs/STATUS.md#ci-red-list) (R12).

```sh
mlibs-devtools ci run 43685505783          # from GitHub (gh run view)
mlibs-devtools ci log run.log --jobs jobs.json   # a saved log (gh run view RUN --log-failed, or one job's from the API while the run goes on)
mlibs-devtools ci --json run 43685505783   # the same as JSON
```

Each failure lists the red rows that name it (its package, the package a `.cts` member checks, its suite's label, its case's words, its program); one no row names is marked `NEW`. A timeout shows the case that passed last before it; a member whose package did not build shows the build's errors. Exit 0 when every failure is in the red list, 1 when one is new, 2 when the run could not be read.

**Which lanes a run tests** (D-248, D-254). [`.github/ci.lanes.xdef.json`](../../.github/ci.lanes.xdef.json) lists CI's lanes — a row of the matrix, a job of `ci.yml`, or a workflow of its own — with what each checks and about how many runner minutes it takes, the groups (`all`, `elsewhere`: what this machine cannot run, `desktop`), and what each event runs when given nothing. A selection is names separated by spaces or commas, read left to right: a lane or a group adds, `-name` takes away, `none` empties.

```sh
mlibs-devtools ci plan                         # what pushing HEAD runs: the lint alone, or what its CI: trailer names
mlibs-devtools ci plan --lanes "all -android"  # what a run given these lanes tests, and its minutes
mlibs-devtools ci request elsewhere pages      # request them on this branch: ci.yml's lanes as one run, each workflow its own
```

A pull request's push runs the lint alone. A commit that needs more says so in its message's last paragraph — `CI: macos windows`, `CI: all -android`, `CI: pages` — and the lint job requests those as a run of their own, on the path of a run asked by hand; a later push cancels neither that run nor the lint that requests it. `[skip ci]` skips the lint too. In `ci.yml` the plan is the lint job's first step (`ci plan --dispatch --github-output …`): the matrix and each job follow its outputs, whether or not the rules after it pass. A name the catalogue does not have fails the plan with the names there are.

**A matrix is asked for after this machine has checked the same tree** (D-406). The catalogue's `before` names the steps (lint, every member's tests, the readers of foreign text on a 512 KB stack, the budgets), the command that runs them and the runner minutes from which a request needs them. `ci request` refuses a matrix whose steps are not recorded as passed and says which and what to run; a single lane, confirmed again after its fix, needs none. The record, `target/preflight.report.xdef.json`, is of git's tree: rewording or joining commits leaves it standing, a changed file begins another. Each step is recorded as it ends, so a run broken off is taken up with `--steps`.

## govern

A command held within a share of the machine (AGENTS.md §5): at most `--jobs` compilers, assemblers and linkers of all its descendants run at once, whatever the command plans (mcpp builds workspace groups and host tools side by side, each with its own job count); while available memory is under `--memory-floor` (10%) of the total, fewer. The newest beyond the limit are paused and continued as the oldest finish; test programs and the build tools are never paused, since a test may measure time. Interrupting or terminating it continues what is paused and passes the request to the whole command.

```sh
mcpp run mlibs-devtools -p tools/devtools -- govern -- mcpp test --workspace
```

Every local build and test runs through it. Without `--jobs` it takes the machine's share (90% of the cores, and of the memory at about 2.25 GB a compile; a lower `MCPP_JOBS` is kept), sets `MCPP_JOBS` to it for the command, and runs the command under `ionice -c 3` and `nice -n 10` where they exist (`--normal-priority`: not). What runs is read from the system's process table (`ps`) and paused and continued with `kill`, both run through mcpplibs.os, which does not yet list or pause programs it did not start; on Windows the command runs with its job count alone.

## incremental

The same build twice: the second, unchanged, must leave every compilation output its databases name untouched (a generated source rewritten with the same bytes would recompile every importer). Wall time is reported, never judged: it is the runner's. The report, both builds' events and logs land beside `--report` (`target/incremental.report.xdef.json`). CI's desktop rows run it after building every member.

```sh
mlibs-devtools incremental --workspace --profile ci --exclude omui.reflect
mlibs-devtools incremental -p mlibs.math
```

## api

A package's exported surface as text: the declarations its module interface units export, a class's public members, re-exported modules; bodies, initialisers and raw strings left out, one declaration a line. Committed beside a stable package as `api.omui.txt` (release plan §2.1: its API is v1), a change to the surface is a change to that file in the same commit; the tool's test holds every committed file to its package. It reads text, not the compiler's model. mrender's 2D packages (raster, vector, text, graph, frame, effect) hold theirs.

```sh
mlibs-devtools api -p modules/projects/mrender/vector            # print
mlibs-devtools api -p modules/projects/mrender/vector --write    # after a change meant to be one
```

## lint

The repository's rules (AGENTS.md; D-206: the lint in C++, a subcommand here rather than a script; `--list` names them): the sources' text (macros, headers, platform, naming, the capability owners — `owner`, from `tools/lint/capabilities.owners.xdef.json`: a line marked `OWNER-OK:` keeps a deliberate exception, and a known duplicate (`until`: the change that removes it) is said without counting…), one implementation of each ability (`repeated`, D-431: two files may not hold 100 words of implementation alike, word for word — function bodies with their heads and initialisers, not declarations, tests, examples or generated files; both places are named, with the owners' row the run answers to; `REPEAT-OK: reason` on a line of the run keeps a deliberate one, the table's `repeated.except` a standing pair; what stood when the rule began is said without counting until §19 of the closing design has removed it), the manifests (layering, project-dag, member-dag, layout, licences, platforms, pins, closures, and `compose`: slots, providers and roots as the manifests declare them, D-238), what the sources import (imports, module-closure), and the data and documents (view documents against their schema through `mlibs.json`'s check, operations and skills, the agent surface, matter, STATUS, maturity, the platform table, the lead ledger, each package's committed surface (`api`: an `api.omui.txt` is what its interface units export now), the workflows' files (`workflows`: a value written plain that holds a colon and a space would end there, the file would not parse and none of its jobs would run), the user guides' code (`docs-code`: each block a region of a file a member holds, marked `<!-- code: file#region -->`, or `sh` commands; en and zh with the same headings), and declared data's container through mlibs.xdef.tool's checker, `data-format`: mlibs.xdef.tool is preview, so that rule rests on a preview package; and `schema`: a schema's declaration reads and its generated code is what schema-gen makes now, through mlibs.schema.tool, also preview). Sources are read in parallel; the whole repository takes a few seconds. `--self-test` plants each rule's violation in a small workspace of its own and shows the rule catches it and nothing else complains. CI's lint row runs both; `devtools.lint` holds the repository to every rule in each test row.

```sh
mlibs-devtools lint                 # every rule
mlibs-devtools lint --rule layering # one
mlibs-devtools lint --list          # the rules and what each checks
mlibs-devtools lint --self-test
```

## docs

The user documents' generated pages (plan §6.3, RC3.5): `docs/{en,zh}/maturity.md` from every package's label (`[package.metadata.openmui] maturity`) with what each label promises, by project; `docs/{en,zh}/experimental.md` from the experimental packages' README sections (target, now, gap, limits, graduation). `devtools.docs` holds the committed pages to them; `platforms` does the same for the platform table.

```sh
mlibs-devtools docs          # write the four pages
mlibs-devtools docs --check  # exit 1 when one is not current
```

## lead

The lead ledger (Part 2 plan §2, D-135): our side against the strongest competitor, measured on one machine in the same job, judged by ratio.

- `sample` runs a benchmark and tags each JSON line it prints with the series (or the line's `--series-field`), the round and the key; a vector comparison's line also gives an error sample for each renderer against the reference.
- `verdict` pairs our series with each competitor's round by round, takes the ratio a round (theirs ÷ ours where lower is better), its median and a seeded 95 % bootstrap interval, takes the strongest competitor, and judges from the interval's lower end (behind < 0.95×, par, ahead ≥ 1.2×, far ahead ≥ 10×; an interval across a threshold takes the worse tier).
- `capability` records a capability against competitors (none, partial, app-defined, full).
- `docs` writes `docs/{en,zh}/lead.md` and the evaluation summary, each dated by the ledger's newest record, so the same ledger gives the same text.
- `check` is lint `lead`: the signature features against the ledger, and the pages current.

`bench competitors` drives the comparisons (tests/bench/competitors): our side built natively and for the Web, the competitors' own runtimes installed at their pinned versions (node's packages; ThorVG and rlottie through their Python bindings, the allowlist's second kind), every comparison run; with `--ledger`, `--rounds` rounds alternating, sampled, judged, and the ledger and its pages written (`--dry-run`: the verdicts only).

`bench apps` measures whole applications from outside their processes (tests/bench/competitors/apps): on an X server of its own (Xvfb), or with `--screen MONITOR` on this machine's display (RM1) — its window manager, compositor and GPU, every window opened on that monitor and only each program's own window watched (its damage, its pixels: GetImage on the window) and pressed (input only while it is under the pointer, the window kept above the person's); every side drawn at scale 1 whatever the desktop's `Xft.dpi`; omui's programs given the machine's NVIDIA driver as `gpu --real` gives it (the toolchain's C library does not search the system's); each ledger record says the display, what each side drew with and the machine's power setting and load (`display`, `conditions`).

```text
mlibs-devtools bench apps --screen HDMI-0 --no-build --rounds 10
mlibs-devtools bench competitors --ledger --rounds 15
mlibs-devtools lead capability --project omui --feature C --about "…" --test modules/projects/omui/tools/mcp/tests/mcp_test.cpp --competitor webmcp=app-defined
mlibs-devtools lead docs
```

## gpu

A GPU for the device tests, with `OMUI_REQUIRE_GPU=1` so that a missing device fails rather than being skipped. Without `--real` it is CI's software device: lavapipe (Mesa's Vulkan on the CPU) with the Vulkan loader on Linux and Windows, both from xlings (on Windows the driver manifest is registered under `HKLM\SOFTWARE\Khronos\Vulkan\Drivers`, since an elevated runner's loader ignores the variables), and the machine's Metal device through SDL's cocoa video driver on macOS. With `--real` it is this machine's NVIDIA GPU through xlings's `nvidia-gl-host-link`; performance numbers come only from that (AGENTS §2.10). Without a command, the variables are written to `$GITHUB_ENV` (CI's GPU rows) and printed; with one, it runs with them (and SDL's offscreen video driver).

```text
mlibs-devtools gpu                                          # CI's rows: lavapipe or Metal, into $GITHUB_ENV
mlibs-devtools gpu -- mcpp test -p mrender.rhi.sdl          # CI's device on this machine
mlibs-devtools gpu --real -- mcpp test -p mrender.rhi.sdl   # this machine's GPU
```

## consumer

The out-of-tree consumer probes (`hanim-core`, `hanim-api`, `hanim-play`, `omui-hanim [--web]`, `hanim-features`, `meng`): a fresh project outside the repository made from its fixture under `tools/ci/`, built and run through mcpp as a user's project is (its own lock, then `--locked`), and what mcpp resolved and compiled audited — the closure a product brings, the sources it compiles, nothing of the UI or the test harness where it must not be. The repository's own lock must not change. A report and the commands' logs stay under `target/probe/<name>/`.

```sh
mlibs-devtools consumer hanim-api
mlibs-devtools consumer omui-hanim --web
mlibs-devtools consumer meng               # a game on meng's own packages: nothing of omui's tier in its graph
```
