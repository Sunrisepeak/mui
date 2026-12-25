# State machines

[`mlibs.statechart`](../../base/statechart) (preview) is state machines that no domain owns: hierarchical and parallel states, typed inputs with conditions, events and dwell times. A run is a pure function of its input timeline, so any kept instant is reached again exactly and a replay is the same bit for bit. It does not use `mlibs.simulation`'s timeline: that one steps at a fixed rate and records every step's input, while a chart's time is continuous and only its changes are recorded.

## Model

- **Chart.** States form a tree under a root. A compound state has one active child (its initial one when entered); a parallel state has all its regions active.
- **Inputs** are booleans, numbers, triggers (1 for the steps of the write that fired it) or choices (one of their names, compared with `==` and `!=`).
- **Transitions** go from a state (or the root, meaning every state) to another, on an event or as soon as enabled, when the condition holds and the source has been active for its dwell. An `internal` one answers its event without exiting or entering.
- **Conditions** combine comparisons with and, or, not. A term may be a predicate, an `mlibs.expr` program over the inputs. In JSON a condition may be `mlibs.expr` text (`"speed > limit * 1.5"`): comparisons with constants lower to structured terms, anything else compiles once to a predicate that runs without allocating. A name that is not an input is refused at its pointer, with the nearest named.
- **Semantics** are SCXML's: each step takes, for each active atomic state in document order, the first enabled transition of it or its nearest ancestor that has one, unless an earlier choice exits a state it would; eventless steps follow until none is enabled, and a chain that never settles stops at a bound and says so.
- **Time** is in flicks (`mlibs.time`), exact integers; `advance(to)` takes each dwell that falls due at its own instant, however far time jumps.

## Recording

A `Recording` holds only the changes of a run and a checkpoint every so many; a seek restores the nearest checkpoint and replays. A batch is one write. With `keep`, older history folds into one checkpoint so a long-running program does not grow without bound, and a seek before it is refused with the way out. A write before the latest change starts a branch.

## Hosts

A host that asks for effects (`RunOptions::effects`) receives what each step did in SCXML's order (states exited deepest first, transitions taken, states entered shallowest first), each at its instant; the kernel knows none of the actions. Past the bound the newest are counted as lost. `apply(writes, event)` is one host event with its data.

## JSON

The feature `json` (`mlibs.statechart.json`) reads a chart's structure from a JSON section and writes it back as the same text; each problem is a `statechart.format` error at its pointer, line and column. The kernel owns no kind of data: a domain's kind holds the section.

## Budget and users

`set`, `fire`, `send`, `apply`, `advance` and `seek` allocate nothing once the run is made (the allocation test counts); a recording with a reserved retention is written without allocating. Nesting of conditions is bounded at 16. Users: hanim's animation state machines and the skeleton's states, and omui's canvas behaviours.

A chart is data and a run's state is values, so a domain serves them through its catalog; every refusal is an `mlibs.error` with its way out. Test: `mcpp test -p mlibs.statechart`.
