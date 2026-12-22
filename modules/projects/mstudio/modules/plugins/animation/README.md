# animation.timeline — the animation designer

A script plugin of Meng Studio's workbench (view role) over the timeline an area names (`of`):

- **Clips.** One row a clip with its track and name, where it starts and how long it is — drag across a number to scrub it (one edit when the hand lets go) or type one — and whether it plays at the area's moment. Pressing a clip's name chooses it (`animation.timeline.choose`).
- **Keys.** Every clip's keyed properties on one dope sheet (omui.ui.timeline's), a row each on the timeline's time. A box chooses keys across clips, a drag moves them together, Alt scales their times.
- **Curves.** The chosen clip's keyed properties as curves of value over time (omui.ui.curve's editor): a key's time and value dragged, its easing's handles shaped.
- **Properties.** The chosen clip's other properties, read.

It reads the timeline through the design service (hanim's `timeline` subject: its time facet's spans and each clip's properties, the keyed ones typed `keys`) and writes nothing itself. A clip's start and length are the timeline's own `timeline.edit`, sent as the person's request through the editors' `studio.write`. Keys go through `studio.keys`: each property a gesture changed is written by its own request, in one transaction, so one gesture is one entry of the history; `studio.hold` holds those properties from agents while the hand is down. Its settings are how many frames a drag steps by (`animation.timeline.snap`) and the clip chosen.

```text
mstudio open --dir <project> --plugins modules/plugins     an area of the editor type `animation-timeline` shows a timeline
mstudio plugin check modules/plugins/animation             Meng Studio's suite on it
```

## How it was made

Written live by an agent (`agent:claude`, 2026-12-20) in a dev session, every step a request through the plugin's design (`mstudio plugin dev`, the subject `plugin`), as the design's §16 and the plan's P3 ask:

1. `mstudio plugin new animation.timeline --role view --actor agent:claude`: the template, its author the agent.
2. `mstudio plugin dev …` served it at `mstudio.plugin.animation.timeline`; the agent sent each step there (`mstudio agent call`), its own name on each request.
3. Each step a `plugin.edit` — the plugin reloaded with its state kept, or the edit refused with nothing changed — then a `plugin.history.commit`:

| Commit | Who | What |
|---|---|---|
| e4c4d84e | agent:claude | the template, as `mstudio plugin new` wrote it |
| ad8a8259 | agent:claude | its operations: clips read from the `timeline` subject, a snap setting kept as state (the catalog and the code in one edit: `files`, since one without the other does not load) |
| 6fb5e5fe | agent:claude | its view: a row a clip, start and length scrubbed or typed (each the timeline's own edit, as the person), what plays at the moment |
| d0b732e8 | agent:claude | its cases: clips without a timeline beside it, the snap set and taken back |
| 494924c8 | agent:claude | its manifest: the editor opens timelines, a timeline opened activates it |
| 33e1acaa | agent:claude | what the suite found in its view (`mstudio plugin check`: 20 passed, 1 failed): provided signals carry no value; a row is named by its key |

The animation designer (plan 2026-12-21 DS1) extends it in the repository, by the same author: the operations `keyed`, `curves`, `properties`, `view` and `choose`, the dope sheet, the curve editor and the properties in its view, and their cases. Its view is still edited live through the plugin's design (the acceptance below, item 6).

The history itself was the dev session's (`.mstudio/history`, beside the files and no code of the plugin); this table is its record. Its author is the agent that wrote it: run under the agent's level, its `snap` (reversible) is refused when that agent may only read (§20 item 15), and enabling it outside the dev session is a person's decision, shown its effects.

## Acceptance

[timeline_designer_test](../../../apps/mstudio/tests/cli/timeline_designer_test.cpp) (the design's §20 items 6, 7, 15): one drag of a clip's start is one `timeline.edit` in the kernel's changes and the person's `undo` gives the timeline its bytes back; an agent's edit of this view through the plugin's design shows at the next settle and its undo puts the view's bytes back; `snap` beyond its author's level refused; `mstudio plugin check` passes. DS1: a box on the dope sheet across both clips and one drag move their keys in one transaction (one batch, held from agents while the hand is down), a key's value dragged on the chosen clip's curve is one write, each undone to the byte.

## In a window

The dope sheet, the curves and a clip's start, each in a real window — at rest, hovered, pressed, dragged part of the way and focused by the keyboard, as far as each has the state — written by `mstudio-devtools check states --sheets` ([the tool](../../../tools/devtools/README.md)).

![The designer's states, left to right](media/states.webp)

## Limits

- The rows are models of the window (`clips`, `keyed`, `curves`, `properties`, `view`): two areas of this editor showing different timelines share them (the last read wins).
- The chosen clip's other properties are read here; they are edited in the generic `properties` editor.
- A clip moves within its track: `to_track` and the timeline's own split, remove and ripple-remove are the `timeline` subject's, not yet buttons here.
