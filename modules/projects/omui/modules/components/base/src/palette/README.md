# omui.ui.palette

A palette of commands from any catalog, and the key bindings that run them as data: `catalog_palette` and `keymap@1` (module `omui.ui.palette`, the feature `palette` of `omui.ui.base`).

```cpp
import omui.ui.palette;

auto& set = omui::palette::command_set("workbench");
set.add_catalog("hanim", hanim_ops, [&](const omui::palette::Call& call) { return session.run(call); });  // every operation a command
omui::palette::keymap("workbench") = *omui::palette::Keymap::read(text, "workbench.keymap.xdef.json");
omui::catalog_palette({.id = "commands", .keymap = "workbench", .set = "workbench"});
```

**Why a feature (D-99).** It needs the catalogs' types (`meng.agent.control`) and a reader for the keymap (`mlibs.json`, `mlibs.xdef`); an application that wants only the base components does not carry them. It is not a package: it is the base components' own part, and it adds one declared data kind to the package that owns it, `keymap@1`. Enable it with `features = ["palette"]`.

- **Any catalog.** `CommandSet::add_catalog(source, entries, runner)` turns each `CatalogEntry` of a catalog (a product's `<product>.ops.xdef.ts`, generated) into a `Command`: its id (the operation's name; `<source>.<name>` where two sets have one name), its summary, parameters (type, closed set of words, optional), effect and the words its catalog gives it. The set runs nothing itself: the `Runner` does — an agent session, a subject, the application's own function — and is given only what fits the parameters (a parameter missing, of the wrong type or outside a closed set is said, with the parameter's own words, before it is called). A set is found by name (`command_set(name)`), as scenes and models are.
- **A person's way.** The palette over the window's middle: words in the field find commands (by name, summary and keywords); the arrows choose (the eight rows follow the chosen one), Enter takes one. It runs at once when it asks nothing; else the field asks for each argument in turn — a number read as one, a yes or no, JSON as JSON, a closed set's words listed to choose from — Enter skipping an optional one, Escape going back; and for what cannot be taken back or reaches outside, a last Enter, which answers it as the person. Each row shows the first key the keymap binds the command to.
- **An agent's way.** The same commands by id with their arguments as data: `run {command, args}`, and `run_confirmed {command, args}` — an external action answered "yes" — for what asks; each command is also an `option` item of its own (`<id>/<command>`) with `activate` (one that asks nothing and takes no arguments), `run` or `run_confirmed`. Every operation of every catalog in a set is therefore run from the palette, by either (`tests/base/palette_test.cpp` runs all nine of a catalog both ways and checks the runner was given the same call).
- **Keys are data.** `keymap@1` (`Keymap::read`, `write`, `*.keymap.xdef.json`, `"$format": "keymap@1"`, the kind registered in this package's manifest, D-209): bindings `{keys, command, when?, doc?}`, `keys` a chord as contracts write them (`Mod+Shift+P`), `when` the scope a binding holds in. A problem — a chord that does not read, a binding with no command, an unknown key, another format — is said with the file, line, column and JSON pointer. **A conflict is reported, not resolved**: two bindings of one chord (`Mod` resolved for the platform) in one scope are listed by `conflicts()` with their commands and where they are, and the palette says them in its description and value. `find(key, modifiers, scopes)` is what a host's key handler asks (a binding of an active scope before one for everywhere), `keys_of(command)` what a menu shows, `overlaid(person's)` a person's own keys over a default. The palette shows and runs; it does not take the window's keys.
- **`command_keys` takes them.** A box in which a chord that nothing in it took runs the command the keymap binds it to, with the focus anywhere in it or nowhere; `scopes` says which bindings hold now. A command that wants arguments or an answer does not run from a chord: `asked` says which, and a palette opened at it takes it up.
- **No history of its own.** Running a command is the runner's act, and the operation's own undo is its catalog's (`undoable`); the palette keeps the query and what the last command said.

## Agent surface

The part of the palette an agent reaches (the package is `agent = { part = "omui.agent" }`: the application's interface is its subject).

- **Subject and addresses.** The node `<id>` (role `dialog`) and, while it is open, a node for each command listed, `<id>/<command id>` (role `option`).
- **Observation.** The node's value is the query, the step (`choosing`, `asking`, `confirming`), the command and the arguments so far while asking, and the keymap's conflicts; its description is what the last command said or the conflicts in words. A command's description is its operation, effect, parameters and keys.
- **Operations and effects.** `show`, `dismiss`, `set_query`, `next`, `previous`, `accept`, `back` (Escape: from an argument back to the commands, from the commands closed), `reply {text}` and `run {command, args}` are reversible (the first and `set_query` have inverses); `run_confirmed` is external and answered "yes" (S-1, S-2), as the operations it runs that cannot be taken back or reach outside are.
- **Causes.** `ran {command, ok, text}` is told for every command run, by a person's Enter or an agent's `run`; the journal says which.
- **Preview and time.** A dry run states what an action would do; nothing here depends on time.
- **Budgets and tiers.** Matching is a scan of the set's commands for each change of the words; a few hundred operations are a few thousand string searches, well inside a frame, no allocation in painting beyond the rows shown (eight).
- **What it cannot do.** Run an operation with a parameter no text can say (a file's bytes, a handle: `run` takes it as data); resolve a conflict (it tells whose it is).

Tests (`mcpp test -p omui.ui.base`, file `tests/base/palette_test.cpp`, the feature on):
- a catalog's operations as commands, found by words, arguments checked before a runner is called;
- every operation run by an agent as data and by a person at the field, the runner given the same call;
- keymap@1 read to the same bytes, problems with their places, a conflict reported, scopes and overlays;
- the picture pinned.
