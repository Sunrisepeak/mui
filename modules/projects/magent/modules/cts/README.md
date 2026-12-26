# meng.agent.cts

The conformance suite of the agent contract: any subject of [meng.agent](../..) is held to it through the same session an agent has, and each case passes, fails or is unsupported.

A subject's owner hands the suite a probe: how one is made, and which of its requests show each property.

```cpp
import meng.agent.cts;
namespace contract = meng::agent::cts;

const contract::Probe probe{
    .make = [] { return std::make_unique<Game>(first_state()); },
    .read = R"({"op":"world.observe"})",
    .change = R"({"op":"world.step","steps":3})",
    .preview = R"({"op":"world.branch","steps":30})",
    .script = {R"({"op":"world.act","axis":[1]})", R"({"op":"world.step","steps":40})"},
};
contract::declare(probe, {.subject = "meng.runtime"});   // mtest's cases: meng.runtime/agent.read.pure, …
expect(contract::unsupported(game.capabilities()) == std::vector<std::string>{"agent.source.chain"});   // what it lacks, pinned
```

## What it declares

| Function | Holds |
|---|---|
| `declare` | the twelve native properties and the norms over them |
| `declare_sources` | a domain's sources (`meng.agent.sources@1`) |
| `declare_participant` | a subject with seats (`meng.agent.participant@1`) |
| `declare_design` | a designed subject (`meng.agent.design@1`), with the sample `Poster` |

## Edges

- A case is unsupported only when the subject's own `capabilities()` lack what it needs, and never counts as passed.
- A capability claimed with no request in the probe fails.
- The suite is a package of its own so that the kernel carries no test framework.

The cases, one by one: [docs/suite.md](../../docs/suite.md). Tests: `mcpp test -p meng.agent.cts`.
