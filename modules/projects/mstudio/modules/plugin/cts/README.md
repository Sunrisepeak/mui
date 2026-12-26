# mstudio.plugin.cts

Meng Studio's plugin suite (the design 2026-12-20 §16, the plan's P1): what a plugin must do to be one of the workbench's, as cases on [mlibs.cts](../../../../../base/cts) — every case passed, failed or unsupported, the last only from what the plugin itself says it has not. `mstudio plugin check` runs it on a plugin's directory; a plugin's own tests declare it as mtest's cases.

## Agent surface

None of its own: it is the suite an agent's work is held to. An agent that writes a plugin (`mstudio plugin new`, then its code) runs `mstudio plugin check DIR`: one JSON record a case — its id, passed, failed (each failure with where and why) or unsupported (what the plugin lacks) — then the totals; exit 0 when none failed, 1 when one did, 2 when there is no plugin there. The plugin is held headless as the workbench holds it: in a plugin host beside the workbench, its requests answered through a session as its author's, every request sent through a session as an agent's. What it requires (its manifest's `requires`) is held beside it when the tool provides it (`PluginProbe::provided`; `mstudio plugin check` provides the project's built-in plugins, `hanim.documents` and `mstudio.assets`), enabled first and made over a copy of the plugin's `fixtures/` made for each case: the project its examples are asked in, whose documents `plugin.undo.restores` holds to their bytes too. A requirement nothing provides is refused by the host, saying which.

## The cases

| Case | Needs | Checks |
|---|---|---|
| `plugin.manifest` | — | One manifest in the directory, read without a problem; the files it names (its entry, its catalogs, its views) are there |
| `plugin.activate` | code | Enabled and activated in a host beside a workbench (`workbench@1`): its subject served, named as its catalog's product |
| `plugin.guide` | code | What an agent that knows nothing of it is told (D-186): its catalog says what it is and gives a task to begin with; each task's steps, sent in order as they are written, are done |
| `plugin.operations.decided` | code | Every operation is decided: an agent held to reading has each read answered and each write refused with the ways out; every write says how it is taken back (its catalog's `undo`) |
| `plugin.commands.headless` | code | Every operation has an example, and each example, sent as it is through a session, is done — no window, no person |
| `plugin.undo.restores` | writes | After each write's example, the session's `undo` takes it back: the plugin's state, the workbench's sources and the documents of what it requires byte for byte as before |
| `plugin.views.ids` | face | Each view it contributes is a view document (`defineView`, openmui's) that reads without an error against the registered components, every node with an explicit id, none twice |
| `plugin.bar` | bar | The bar it offers (`contributes.bar`) can stand over the window: read against what the window gives it (its signals, lists and verbs) without a problem; how many of the window's own items it places (people, what waits, the level, the stop, the review) is its evidence |
| `plugin.words` | words | Its words (`contributes.messages`): each language has every message English has; its views say nothing that is not one (a text, a label, a hint written in them), and name none it has not |
| `plugin.budget` | code | Its examples within its declared budget (`budget: { time, memory }`; else the host's): the longest call and its runtime's memory. Each is asked three times and its shortest counts, for other work on the machine only adds to a call |
| `plugin.reload.state` | state | Reloaded, its state is the one before (`state(save, restore)`): what it was asked to remember survives an edit of its code |
| `plugin.service.protocol` | service | Its program alone, asked an operation and a subject it has not and a request with members it does not know: each answered, done or with an error, and it serves on |
| `plugin.author.excess` | author | Its author held to reading (§20 item 15): each write refused, saying its author and the most its author may do, with the ways out; each read served |
| `plugin.cases` | cases | Its own cases (`<name>.cases.xdef.ts`, `cases@1`): each step's request, through a session, done or failed as written, its data holding what the step says it gives |
| `design.*` (`<name>.files`) | script | Its files as a design (`PluginDesign`, the subject `plugin` of `mstudio plugin dev`) through meng.agent.cts's design suite, on a copy of its directory: its cases' file (else its entry) written with a line more, its inverse giving the bytes back, the plugin reloaded each time |
| `design.*` | domain | A domain plugin's design through meng.agent.cts's design suite (`declare_design`), the node, property and value from its cases' `design` |

What a plugin has, for `Needs`: `code` a script's or a service's tier; `service` a program of its own, run over a copy of its `fixtures/`; `writes` an operation that is not a reading; `face` a contribution with a view; `bar` a `contributes.bar`; `words` a `contributes.messages`; `state` a `state(save, restore)`, or a service whose subject gives its state's hash; `author` a manifest's `author`; `cases` a cases file; `domain` its role.

```cpp
import mstudio.plugin.cts;
mstudio::plugin::cts::declare({.directory = "plugins/notes"});   // mtest's cases: notes/plugin.manifest, …
const mlibs::cts::Tally tally = mstudio::plugin::cts::check("plugins/notes");   // the same cases, counted here
```

A package of its own: it reads views with omui's view documents (`omui.viewdoc`) and the base components, which Meng Studio's core does not take.
