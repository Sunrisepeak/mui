# modules

mlibs' libraries, by layer group; each group's README says what belongs in it and lists its packages. A package depends only on its own group and the groups below it; the lint checks every dependency.

| Group | What it holds | Depends on |
|---|---|---|
| [base](base) | `mlibs.*` foundations that know nothing of interfaces, graphics or games: the agent kernel, data (JSON, TypeScript, xdef), mathematics, geometry, memory, stepping, images, small tools in `utils` | the standard library, third-party libraries |
| [gfx](gfx) | The device interface (`mlibs.rhi`) and the shader toolchain (`mlibs.shader`): pure abstract interfaces and general toolchains | base |
| [content](content) | Text, layout, Markdown and locales | base, gfx |

A package's directory is its name (D-80): the leaf directory is the last segment of the package name; grouping directories only group. General things go here, concrete implementations to the project that owns them: a renderer's text drawing is [mrender](https://github.com/meng-engine/mrender)'s, an interface's components are [omui](https://github.com/meng-engine/omui)'s. A small tool that is not yet a library of its own goes to [base/utils](base/utils) and leaves for a library of its own when it grows a cohesive API or needs its own third-party dependencies.

A library that satisfies the graduation criteria (a one-sentence definition, signature features with evidence, two independent consumers, a frozen v1 API, an operation catalog with its tasks, a CTS, documentation and benchmarks) may become a project of its own.
