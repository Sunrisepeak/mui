# mlibs.statechart

State machines as a kernel no domain owns: hierarchical and parallel states, typed inputs and conditions over them, events and dwell times. A run is a pure function of its input timeline: any kept instant is reached again exactly, and a replay is the same bit for bit (D-358).

```cpp
import mlibs.statechart;
namespace sc = mlibs::statechart;

sc::Builder b;
const auto hovered = b.boolean("hovered");
const auto press = b.trigger("press");
const auto idle = b.state("idle"), hover = b.state("hover"), pressed = b.state("pressed");
b.transition({.from = idle, .to = hover, .when = sc::Condition::is(hovered)});
b.transition({.from = hover, .to = idle, .when = !sc::Condition::is(hovered)});
b.transition({.from = hover, .to = pressed, .when = sc::Condition::fired(press)});
b.transition({.from = pressed, .to = hover, .after = sc::flicks(0.2)});
auto chart = b.build();                 // std::expected<Chart, Error>: each refusal with its way out

sc::Recording recording(*chart);        // every instant kept; {.keep = …} bounds it
recording.set(sc::flicks(1.0), hovered, 1);
recording.fire(sc::flicks(1.5), press);
recording.seek(sc::flicks(1.6));        // pressed, entered at 1.5 s
recording.seek(sc::flicks(1.8));        // hover again, entered at 1.7 s exactly
recording.seek(sc::flicks(0.5));        // idle: back is as exact as forward
```

## The model

- **Chart.** States form a tree under the chart's root: a compound state has one active child (its initial one when entered), a parallel state has all of its children (its regions) active. Inputs are booleans, numbers, triggers (1 for the steps of the write that fired it) or choices. A transition goes from a state (the root: from every state) to another, on an event or as soon as it is enabled, when its condition holds and its source has been active for its dwell. A condition compares inputs with values and combines comparisons with and, or and not; a term can also be a predicate, an `mlibs.expr` program over the inputs (`Chart::fields()`) that writes `$truth`.
- **Conditions from a tree** (CV1.4). `Builder::condition(tree, source)` takes an `mlibs.expr` tree over the inputs made so far — the JSON reader's text and the canvas kit's behaviour files both come here — and lowers it or compiles it as below; a domain's own reader parses its text and maps its own names first.
- **Conditions as text** (CV1.2, D-398). In JSON, `when` may be `mlibs.expr` text over input names (`"speed > limit * 1.5"`, `"tool == 'pen' && !dragging"`). Comparisons of an input with a constant, joined by `&&`, `||` and `!`, lower to the structured terms; anything else compiles once, when read, to a predicate that runs over a copy of the inputs without allocating. A name that is not an input, a choice compared with a name it lacks, or text that does not parse is refused at its JSON pointer, with the nearest input named; the text is kept and written back as it was.
- **Run.** Statechart semantics as SCXML has them: a step takes, for each active atomic state in document order, the first enabled transition leaving it or its nearest ancestor that has one, unless an earlier choice exits a state it would; it exits below each transition's domain and enters the target's path and initial descendants. An event is taken in one step, then steps without one follow until none is enabled; a chain that never settles stops at a bound and says so (`stalled()`). `advance(to)` takes each dwell that falls due at its own instant, however far time jumps.
- **Hosts' actions** (CV1.1; [the sub-plan](../../../.agents/docs/2026-12-22-canvas-behaviors-on-statechart-design.md)). A choice input holds one of its names by place (0 none), compared with `==` or `!=`. An internal transition (`internal`, no `to` in JSON) answers its event without exiting or entering anything. A run asked for effects (`RunOptions::effects`) lists what each step did in SCXML's order — the states exited, deepest first; the transitions taken; the states entered, shallowest first — each at its step's instant, and a host runs its own actions for each; the kernel knows none of them. Past the bound the newest are counted as lost until the list is cleared; a host then reads where the run is (hanim's layers follow it). `apply(writes, event)` is one host event with its data: every input written, one step with the event, the eventless steps after, and whether any transition was taken (a host's claim); a recording keeps it as its writes and one commit at its instant, replayed and sought the same.
- **Time.** Instants and durations are flicks (`mlibs.time`): exact integers, so a run at an instant is the same on every machine.
- **Recording.** A run's input timeline holds only its changes and a checkpoint every so many (the run's state alone, its image: restored into runs that keep their storage); a seek restores the nearest checkpoint and replays. A batch is one write: its changes at one instant, after which a seek forward holds what it did. With a retention (`keep`), what is older folds into one checkpoint, so a long-running application does not grow without bound; a seek before it is refused with its way out. A write before the latest change starts a new branch. Played forward, a seek's taken list is each frame's transitions.

- **JSON** (the feature `json`, module `mlibs.statechart.json`): `read` takes a chart's structure from its JSON section and `write` gives it back as the same text again; every problem is a `statechart.format` error at its JSON pointer, line and column, with what to write instead. The kernel owns no kind of data: a domain's kind (hanim's `machine@1`) holds the section and reads it with this.

It does not use `mlibs.simulation`'s timeline: that one steps at a fixed rate and records every step's input, while a chart's time is continuous (a dwell falls due between frames) and only its changes are recorded.

## Agent surface

A chart is data, and a run's state is values: its active states, when each was entered, its inputs, the transitions taken. Domains that build on it (hanim's `machine@1`) serve them through their catalogs, so an agent reads and writes states, transitions and inputs with the same operations a person's editor uses. Every refusal is an `mlibs.error` with its way out.

## Budget

`Run::set`, `fire`, `send`, `apply`, `advance` and a recording's `seek` allocate nothing once made (the allocation test counts); with a retention, a recording that has room (`reserve`) for what it keeps is written to without an allocation however long it runs, each checkpoint taking the storage of one folded away; conditions evaluate on a fixed stack (nesting bounded at 16, checked when built). A frame's time is measured where a run is driven each frame, with hanim's machine in the common bench suite.

## Users

hanim's animation state machines (its `machine` feature) and the skeleton's states built on them; the canvas kit's behaviours (omui.ui.canvas.kit: every declarative behaviour and the built-in select, drag, resize, connect and minimap, CV1.4–CV1.7).

Run `mcpp test -p mlibs.statechart`.
