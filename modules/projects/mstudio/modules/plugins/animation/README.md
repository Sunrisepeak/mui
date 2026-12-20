# animation.timeline — the timeline designer

A script plugin of Meng Studio's workbench (view role): the clips of the timeline an area names (`of`), one row a clip with its track and name, where it starts and how long it is — drag across a number to scrub it (one edit when the hand lets go) or type one — and whether it plays at the area's moment. It reads the timeline through the design service (hanim's `timeline` subject: its time facet's spans) and writes nothing itself: each edit is the timeline's own `timeline.edit`, sent as the person's request through the editors' `studio.write` (the write the design service names for the property). Its one setting, `animation.timeline.snap`, is how many frames a drag steps by.

```text
mstudio open --dir <project> --plugins modules/plugins     an area of the editor type `animation-timeline` shows a timeline
mstudio plugin check modules/plugins/animation             Meng Studio's suite on it: 21 passed, 0 failed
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

The history itself was the dev session's (`.mstudio/history`, beside the files and no code of the plugin); this table is its record. Its author is the agent that wrote it: run under the agent's level, its `snap` (reversible) is refused when that agent may only read (§20 item 15), and enabling it outside the dev session is a person's decision, shown its effects.

## Acceptance

[timeline_designer_test](../../../tools/cli/tests/cli/timeline_designer_test.cpp) (the design's §20 items 6, 7, 15): one drag of a clip's start is one `timeline.edit` in the kernel's changes and the person's `undo` gives the timeline its bytes back; an agent's edit of this view through the plugin's design shows at the next settle and its undo puts the view's bytes back; `snap` beyond its author's level refused; `mstudio plugin check` passes.

## Limits

- The rows are a model of the window (`clips`): two areas of this editor showing different timelines share it (the last read wins).
- A clip moves within its track: `to_track` and the timeline's own split, remove and ripple-remove are the `timeline` subject's, not yet buttons here.
