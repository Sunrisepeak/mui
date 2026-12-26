# mlibs.project

A project as the tools see it, and its health: its packages read from their manifests, the rules they keep, and what others contribute. Label: **preview** (its model may change in 0.1.x).

```cpp
auto project = mlibs::project::read(".");
auto findings = mlibs::project::check(*project, std::array{mlibs::project::general(), mlibs::project::workspace()});
```

- Every finding names its rule, its place and its fix.
- Profiles are data (`<owner>.profile.xdef.ts`) declared by their owners.
- One layout for every project: `src`, `assets`, `data`, `tests`, `plugins`, `out`, with entries said in the manifest.
- `contributions` finds what packages above offer a front end, with no dependency upward.

A library with no catalog; `omui doctor` runs its rules. Details: [projects and their rules](../../mlibs/docs/project.md). Test: `mcpp test -p mlibs.project`.
