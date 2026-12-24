# mstudio.project

A project opened as Meng Studio's workbench: the built-in domains over its directory, its plugins, its layout, and the
studio a window draws. `mstudio open` is this library in a window, [the page](../../apps/mstudio-page) this library in a
browser.

```cpp
auto project = mstudio::Project::open({.directory = dir, .domains = {animation(), project_assets(), vector_operations()}});
spec.view  = [&] { return editors::window((*project)->studio()); };
spec.setup = [&](omui::Runtime& runtime) { (*project)->attach(runtime); };
```

`Project::open` enables each domain in the order given, then the script plugins (`plugins` by directory, `installed`
by name in `.mstudio/plugins`), and arranges the project's own layout or a first one: the outline, the preview over
its timeline, and the properties, on what the project starts from (its manifest's entries: the film) or else its first
document. A plugin that does not load is told (`told`) and the project opens without it; a domain that does not start
is an error. `attach` keeps the workbench's facts with the project (`.mstudio/facts.jsonl`), serves the studio's
operations and defines the project's roles. While a window is attached, a declared file (`*.xdef.*`) or a script
(`*.ts`) that another program saves in the project is read at the window's next frame.

| Module, by feature | Domain | Subjects |
|---|---|---|
| `mstudio.project` | `animation()` | hanim's documents, timelines, state machines and rigs |
| `mstudio.project.worlds` (`worlds`) | `worlds()`, `material_lab()` | `world`; `lab`, `matter`, `field`, `frame` (where the project has a `matter/`) |
| `mstudio.project.behaviors` (`behaviors`) | `behaviors()` | `behavior` |
| `mstudio.project.assets` (`assets`) | `project_assets()` | `asset` |
| `mstudio.project.vector` (`vector`) | `vector_operations()` | `vector` |
| `mstudio.project.works` (`works`) | `works(processes)` | `work` |
| `mstudio.project.content` (`content`) | `content(film_sources)` | `code`, `film`, `sound` |

**The work on record** ([operations](work.ops.xdef.ts)). The subject `work` reads the project's records
(`.mstudio/work/*.requests.jsonl`) and lists (`*.requests.xdef.ts`): the record, its participants, their acts in order,
with what, where, from what to what, why and how each ended; nothing is run. `work.cut` makes a first cut of a record
at once, from the record alone, a timeline in the project (its camera track has nothing on it: the camera follows what is done, worked out as it is played), at the director's pace or one chosen (`pace`: `real`, `shown`, `even`; the record is read, never changed, and a clip's speed may be keyed); `work.act` hides
one act of it or says how it moves (a table beside the cut), one undo for both files; `work.film` is a job (`work.job`,
`work.cancel`); `work::pictures` draws a cut's moment for a timeline editor (a moment before 0 lets its process go).
The cut named `.catch-up` is what a window shows of what was missed (D-445): no source of the history, so no step of a
record, and taken away when the project is opened. A step that looks at the record itself (`work.*`, or anything of the
subject `work`) is told when the record is played and not asked again: a film shows who did it, as that act, and what it
wrote — a cut — only from the first later step that changes or names it. Records are read by the library; the work is played by a process
the program names (`mstudio open` starts `mstudio serve`), never by the window. A window designs one subject, the first domain's that has a structure: `work`'s
where it is that domain.

The feature `designers` carries the workbench's own script plugins ([modules/plugins](../plugins)) in the program;
`mstudio::designers(cache)` lays them in a directory once, `Opening::carried` enables them. A plugin of the same name
found in the project is the person's and is kept instead.

Every domain's sources are one design too: the subject `project` ([the core](../../docs/design.md#the-projects-history)),
its history in `.mstudio/history`. `Project::share` makes the window the project's authority for other machines;
`Opening::follows` opens this participant's copy of a project another shares
([how](../../docs/design.md#a-project-shared-and-followed)).

A program names its domains and carries those alone. A domain of a program's own is a `Domain`: a manifest
(`domain_manifest`), what serves it over a directory, and how the preview draws a subject of it.

**Why a package of its own (D-99).** The editors (`mstudio.editors`) know no domain, and the two programs that open a
workbench would each repeat this composition.

**Evidence.** [tests/project_test.cpp](tests/project_test.cpp), natively and as WebAssembly: a project opened with its
documents and drawn, a domain that does not start, a plugin that does not load.
[tests/shared_test.cpp](tests/shared_test.cpp), natively: two windows on one project over a relay that takes the
network's time and is cut and put back.
