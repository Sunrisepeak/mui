# mlibs.statechart

State machines that no domain owns: hierarchical and parallel states, typed inputs, events and dwell times; a run is a function of its input timeline. Label: **preview**.

```cpp
import mlibs.statechart;
namespace sc = mlibs::statechart;

sc::Builder b;
const auto hovered = b.boolean("hovered");
const auto idle = b.state("idle"), hover = b.state("hover");
b.transition({.from = idle, .to = hover, .when = sc::Condition::is(hovered)});
b.transition({.from = hover, .to = idle, .after = sc::flicks(0.2)});
auto chart = b.build();                       // std::expected: each refusal with its way out
sc::Recording recording(*chart);
recording.set(sc::flicks(1.0), hovered, 1);
recording.seek(sc::flicks(1.1));              // hover; back is as exact as forward
```

- SCXML's semantics for transitions; time is in exact flicks.
- `Recording` seeks by checkpoints and replays; with `keep` older history folds away.
- Nothing is allocated once a run is made; the feature `json` reads and writes a chart's structure.

Domains serve charts through their own catalogs. Details: [state machines](../../mlibs/docs/statechart.md). Test: `mcpp test -p mlibs.statechart`.
