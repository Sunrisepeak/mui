# mstudio.project

A project opened as Meng Studio's workbench: its domains, its plugins, its layout, and the studio a window draws. `mstudio open` is this library in a window, [the page](../../apps/mstudio-page) this library in a browser.

```cpp
auto project = mstudio::Project::open({.directory = dir, .domains = {animation(), project_assets(), vector_operations()}});
spec.view  = [&] { return editors::window((*project)->studio()); };
spec.setup = [&](omui::Runtime& runtime) { (*project)->attach(runtime); };
```

| Module, by feature | Domain | Subjects |
|---|---|---|
| `mstudio.project` | `animation()` | hanim's documents, timelines, state machines and rigs |
| `mstudio.project.worlds` | `worlds()`, `material_lab()` | `world`; `lab`, `matter`, `field`, `frame` |
| `mstudio.project.behaviors` | `behaviors()` | `behavior` |
| `mstudio.project.assets` | `project_assets()` | `asset` |
| `mstudio.project.vector` | `vector_operations()` | `vector` |
| `mstudio.project.works` | `works(processes)` | `work` |
| `mstudio.project.content` | `content(film_sources)` | `code`, `film`, `sound` |

- A program names its domains and carries those alone. A domain of its own is a manifest, what serves it, and how its pictures are drawn.
- A plugin that does not load is told and the project opens without it. A domain that does not start is an error.
- A file another program saves is read at the window's next frame.
- The feature `designers` carries the workbench's script plugins; one of the same name in the project is kept instead.
- `Project::share` makes the window the project's authority; `Opening::follows` opens a copy of one shared.

It is a package of its own so that the two programs that open a workbench do not each repeat this composition.

## Agent surface

Its subject is `work`, the project's record: sessions, participants, acts in order with who, where and why; nothing is run to read them. `work.cut` makes a first cut of a record, `work.film` is a job that a process of the program's plays ([operations](work.ops.xdef.ts)). The other subjects are their domains'.

Tests run natively and as WebAssembly. In depth: [docs/project.md](../../docs/project.md).
