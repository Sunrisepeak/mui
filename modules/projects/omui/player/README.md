# omui.player

The player (component-binding §9, §10.2): what a script-first application runs in. The `entry-player` entry reads the application's manifest (`[package.metadata.openmui]`: `components`, `views`, `scripts`, `themes`, and `effects` — a directory of the application's own `*.effect.xdef.ts` effects (evaluated by the player), which the desktop host loads with the window and loads again when one changes) and gives it to a `Player` over the runtime of a desktop or headless host.

- **Start**: the component documents are defined first, in whatever order they need one another. The view documents are then mounted, each at its file's stem (`ui/main.view.xdef.json` is `main`). Last, the scripts run.
- **Languages are plugins** (`Language`): a name, extensions, how to make an `Engine` over the C ABI, and optionally how to load an entry (TypeScript with its types blanked, [mlibs.ts](../../../base/ts)). The player knows none of them; the entry registers TypeScript and JavaScript ([lang/js](../lang/js); D-138 made TypeScript the one script language). Each script runs on a thread of its own.
- **Reload in place** (`poll`, or `watch` on the runtime's timers):
  - a saved view keeps its nodes and state;
  - a saved component rebuilds its instances;
  - a saved script runs again, keeping its signals.
- **Problems**: a file with a mistake changes nothing, and the error is logged and kept in `problems()` with its place (`ui/main.view.xdef.json:1:43: error: no component is named "colum"`). What cannot start is reported together by `start()`.

- **Development mode** (`PlayerOptions::design`, the entry's `--dev`, `omui dev`; D-149): the application is its own designer. `design.sources` (the text each script and imported module runs), `design.edit` (new text run at once, state kept, its semantic changes and time answered; presented — what it adds written in, what it removes unwritten — and an agent's edit noted beside it), `design.expect`/`design.check` (what the person expects, checked as facts), `design.handover`/`design.save_scenario`/`design.replay` (a demonstration saved as `tests/<name>.scenario.xdef.json` and played again), `design.commit`/`design.discard`.
- **The designer slot** (`provide_designer`, D-294): a program has a designer by linking one, and the player gives it the sources (`sources`, `text`, `edit`, `commit_edits`, `discard_edits`, `language_of`). Whatever designer it is, [cts](cts) (`omui.player.cts`) holds its design verbs to what the runtime promises — an edit on screen the frame after its answer, commit and discard, a refusal with its way out (`way`) — and gives a stand-in for programs with no designer of their own.

Observability: the log category `player`, and the trace spans `player.start` and `player.reload`.
