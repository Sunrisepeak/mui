# The work, as a film

What is done in a workbench's window is on record as it is done: each request that changed something, when and by whom (`.mstudio/work/<when>.requests.jsonl`), the files as they were at the start; and what changed nothing — where an agent looked, what was refused, what it asked and the person's answer —, as what it was. A film plays the record again on a copy of the project. Nothing is recorded as pixels, so the size, the camera, the theme and how each act is shown are chosen afterwards, and a session worked with every motion off gives the film of one worked with them on.

```sh
mstudio work list                                        # the sessions on record: when, how long, whose
mstudio work cut .mstudio/work/2026-12-23T06-05-00Z.requests.jsonl
                                                         # a first cut: boards/2026-12-23T06-05-00Z.timeline.xdef.json
mstudio work still boards/2026-12-23T06-05-00Z.timeline.xdef.json --at 4.5
mstudio work film boards/2026-12-23T06-05-00Z.timeline.xdef.json --out out/session.webm
```

A list written by hand is work too (`<name>.requests.xdef.ts`, `defineRequests` of `"mstudio/define"`): each request with its second and who asks it, or `act: { kind: "ask", intent: "publish it", targets: [{ subject: "document", at: "title" }] }` for what is shown and not done.

## The cut

A cut is a timeline (`timeline@1`). The first one is made from what was done: the pauses pressed, each act long enough to be seen and read, the camera at what changes, the requests' intents as captions. It is then edited, by a person or an agent.

| Track | What its clips say |
|---|---|
| `work` | which stretches of the record are shown, in what order, how fast |
| `camera` | where the camera looks, and how near |
| `captions` | the words over the picture |
| `acts` | a table of motions put over the others for the acts shown while the clip lasts |
| `music`, `sfx`, `voice` | the sound |

A request is asked at its own moment whatever the cut leaves out, so what a later stretch shows is what there was.

## How an act is shown

Every request that does something, or looks at a place, is an act of one kind — `look`, `point`, `select`, `hold`, `set`, `type`, `insert`, `remove`, `move`, `run`, `undo`, `ask`, `refuse`, `say` — and a table says how each is shown: what the pointer does there, and pieces drawn at the place, each by one of hanim's recipes. An operation's own entry is of it done: one refused, or waiting for a person, is shown as every `refuse` and `ask` is. Words name what an act has (`{property}`, `{before}`, `{after}`, `{operation}`, `{intent}`, `{text}`), `{intent|operation}` the first of them that says something. A theme, a plugin (`contributes.acts`), a project (`data/<name>.acts.xdef.ts`), a person (`participants.acts`) and a film (`--acts`, the track `acts`) each write over the one before.

```ts
import { defineActs } from "omui/define";
export default defineActs({
  travel: { trail: "both" },                                              // the way there: a line and shadows
  set: { hand: "press", pieces: [{ draw: "underline", play: "write_in" }] },
  "align.*": { pieces: [{ draw: "M0 .5 H1", play: "write_in" }] },         // a plugin's own operations
  "set@reviewer": { pieces: ["corners"] },                                // one role's
  look: "none",                                                           // not shown
  "#41": { hand: "bounce" },                                              // in a film: one act of the record, by its number
});
```

`--theme dark`, `--language zh-Hans`, `--size` and `--scale` are the film's own, drawn anew and not enlarged. `--shown pointer` leaves the pointers alone, `marks` where everyone is, with nothing moving, `off` nothing of the participants; `--pace` makes their motions faster or slower.

## What holds

- In a film the pointer comes first and the thing changes as its hand does: each act is told to the window ahead of its moment. At work the thing changes at once and the pointer follows, no act waiting longer than a second.
- What a film shows is what was done: after each step the copy's files are compared with the record's hashes, and a step that comes to something else ends the film, named.
- The same record, cut and table give the same bytes.
