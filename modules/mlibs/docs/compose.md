# Composition: slots, providers, roots

Leaving a capability out of a program is not installing it. The core stays small; everything else is a provider that a program's root installs by name. A provider that is not named is not referenced, so the linker leaves it out, and a program without it behaves as a platform that never had it: one state, one path, one refusal that says the way out. The package is [`mlibs.compose`](../../base/compose) (preview).

## Concepts

| Concept | What it is | Owner |
|---|---|---|
| slot | a typed, versioned contract others may provide at (`Slot<Service>`) | one package declares it as a constant |
| provider | an implementation of a slot: a table of functions, a stage, a pack of data | any package |
| world | a named choice of what a program carries (`lean`, `app`, `full`) | a feature of a composition root |
| composition | the value that says which providers were installed, and for an empty slot why and the way out | the program (`process()`), a test, a second world |

Three questions are answered apart: whether a program carries something (a feature of the root), which implementation a platform has (target blocks of the provider's package), and how it is obtained, static, shared or the system's (the build profile).

## Using it

The owner of a contract declares the slot and reads it where it prepares.

```cpp
import mlibs.compose;

struct Service { std::string_view name; Attach* attach; };          // only what the owner calls
inline constexpr mlibs::compose::Slot<Service> service_slot{{
    .id = "acme.accessibility.service", .summary = "the platform's assistive-technology service",
    .absent = "build with acme.sdk's feature `accessibility-bridge`, or call acme::accessibility::bridge::install()"}};

const Service* service = mlibs::compose::process().get(service_slot);
if (!service) return std::unexpected(mlibs::compose::process().missing(service_slot.info));   // compose.absent
```

A provider is a package that exports `install()`, which makes its table and installs it. A root (an SDK, or a program that composes itself) names its providers and worlds, and its build program writes the unit that installs what this build chose ([`mlibs.build.compose`](../../base/build)).

```toml
[package.metadata.openmui.compose]           # in each package: what it declares
slots    = ["acme.accessibility.service"]    # an owner
provides = ["acme.accessibility.service"]    # a provider
root     = true                              # a root
```

```cpp
// a root's build.mcpp
mlibs::build::compose::unit({.module = "acme", .imports = {":shown"}, .function = "acme::hosting::install_services",
    .providers = {{.feature = "accessibility-bridge", .package = "acme.accessibility.bridge",
                   .call = "acme::accessibility::bridge::install()", .targets = mlibs::build::compose::Targets::desktop}}});
```

An application chooses a world and capabilities on its dependency line (`default-features = false, features = ["lean", "accessibility-bridge"]`). Worlds only add (`lean` ⊂ `app` ⊂ `full`). A reduction, a third-party library's inner switch forwarded by the root, takes away; no world implies it. Development builds the full world. `mlibs::build::compose::report()` in an application's build program writes `composition.json` (`composition@1`): each declared slot, its owner, its providers, and for each whether a root installs it or why not.

## Rules

- Only a program's root installs. A library depends on a slot's owner, never on a provider or a root; nothing installs itself from an initialiser.
- A provider's table is made when it is installed, not at program start: a start-up initialiser is a root to the linker, which then keeps the whole provider (measured on omui's example 01: 18,049 KiB against 16,461 KiB).
- Absent is unsupported: left out, never installed and not on this platform are one state, refused as `compose.absent` with the slot and the way out.
- Features only add. No exclusive pairs, no `no-*` features.
- Slots sit at the grain of a service or a batch, never a node, pixel or sample. An owner reads its slot where it prepares and keeps the pointer; a frozen composition is read without a lock.
- A provider may live in its slot's owner when there is no dependency, licence or platform to keep apart.
- An owner tests the empty slot, a provider the filled one (the owner cannot depend on its provider).
- A slot earns its place: it saves 100 KiB or more that the linker cannot collect, or keeps a system dependency, licence or platform apart.

| Provider | How it is brought in |
|---|---|
| code, light to build | the root depends on it always; unnamed, it is collected |
| heavy to build, or with a system dependency or licence | `[feature-deps.<feature>]`: in the graph only when chosen |
| data (fonts, themes, packs) | a data package by `[feature-deps]`, or `deploy` by feature |
| a third-party subsystem | its `compat.*` feature, forwarded by the root |

Lint `compose` checks what can be read: a slot has one owner and is named after it; a provider names a declared slot; only a root depends on a provider; no library depends on a root; a root's unit names providers it depends on. The slot contract's cases run on each slot in its owner's tests ([cts](../../base/cts)).

## Run time

`Slot<Service>` has an id (`owner.name`), a version, one or many providers, a summary and the way out. `Composition` offers `install`, `get`, `all`, `provider`, `leave_out`, `missing`, `freeze` and `describe`; `process()` is the program's. It is not a container that builds objects, finds services by string, or discovers providers at start-up.

## Users

| Slot | Provider | Root's feature |
|---|---|---|
| `omui.accessibility.service` | `omui.accessibility.bridge` | `accessibility-bridge` of `omui.sdk` |
| `omui.host.sdl3.gpu` | `omui.host.sdl3.gpu` | `gpu` |
| `omui.agent.endpoint` | `omui.agent` | `agent` |
| `omui.sdk.generation` | `omui.sdk` | `generate` |

omui's example 01 (Linux x64, `-O3`) is 18,088 KiB with `full`, 17,307 with `app`, 13,154 with `lean` and 12,676 reduced; 18,040 before any part could be left out.
