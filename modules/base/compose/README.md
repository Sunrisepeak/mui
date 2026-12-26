# mlibs.compose

What a program is made of, chosen at its root: typed slots, providers installed at them, and a composition that says what is absent, why and the way out. Label: **preview**.

```cpp
import mlibs.compose;

inline constexpr mlibs::compose::Slot<Service> service_slot{{
    .id = "acme.accessibility.service", .summary = "the platform's assistive-technology service",
    .absent = "build with acme.sdk's feature `accessibility-bridge`"}};
const Service* service = mlibs::compose::process().get(service_slot);
if (!service) return std::unexpected(mlibs::compose::process().missing(service_slot.info));
```

- A slot has one owner; a provider is any package that exports `install()`.
- Only a program's root installs; what is not named is not linked.
- Absent is unsupported: one state and one refusal (`compose.absent`) with the way out.
- A root's build program writes the unit that installs what the build chose, and an application's writes `composition.json` ([mlibs.build.compose](../build)).
- Not here: object construction, lookup by string, discovery at start-up.

A diagnostic for a required slot left empty and worlds derived from an application's declaration are not done. The model, its rules and its users are in [the design of composition](../../mlibs/docs/compose.md).
