# mlibs.cts

What a contract's conformance suite is written with, on [mtest](https://github.com/mcpp-community/mtest)'s conformance kind. A suite lives with the owner of the contract it checks, as a function that declares its cases against the subject it is given; each implementation runs it in its own tests. The runner, selection and reports are mtest's. Label: **stable**.

```cpp
import mlibs.cts;
namespace cts = mlibs::cts;

// The owner's suite: a function that declares its cases against a subject.
void declare(Device& device, cts::Against who = {}) {
    who.has = [&](std::string_view capability) { return has(device, capability); };
    cts::against(std::move(who), [&] {
        cts::declare({.id = "rhi.copy", .contract = "mlibs.rhi@1", .level = cts::Level::exact, .needs = {"copy"},
                      .body = [&](cts::Check& c) { c.that(cts::exact(read(device), want).same, "the bytes"); }});
    });
}
// An implementation's test: UTest backend{"rhi.sdl", [] { declare(device, {.subject = "lavapipe"}); }};
```

- **Cases** have a stable id, the contract and version they check, a level (S semantics, A identical bits, B within a declared tolerance), the capabilities they need, and a body that records failures and evidence.
- **Three results**: pass, fail, or unsupported, which comes from the subject's capabilities alone and never counts as passed. A capability the run requires and the subject lacks fails once.
- **Comparisons** say what differs where: `exact`, `within`, `image`, `pinned` (a hash against its pin), `sampled` (a process at given times).
- **Contracts no one engine owns** live here: preparation (`prepare::declare`: a refusal leaves the engine as it was), the world as a value (`world::declare`: same steps, same hash; image, restore, branch; `declare_presentation`), error codes (`errors::declare`: every code `domain.code`, with what went wrong and the way out) and slots (`slots::declare`, on the preview `mlibs.compose`).
- `tally` runs a suite's cases outside a test program, for a tool that reports them.

For tests and the tools that run a suite: no application depends on it. Benchmarks are not cases. It is a package of its own because it takes the test library.

```sh
mcpp test -p mlibs.cts
```
