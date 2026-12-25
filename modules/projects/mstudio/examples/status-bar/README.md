# A status bar's making

Forty-two seconds of a status bar being designed by three agents in an open window. The pictures are not a recording of a screen: the record of their requests is played again on a copy of the project, and every frame is drawn anew at the film's size and rate.

![An agent adds what is under way: its pointer goes to the state that shows it, and the element answers](media/making.webp)

![Three agents at one file at the same moment, each at its own lines and its own place on the canvas](media/three-agents.webp)

```sh
mstudio check           # the film, its cuts and the plugin read; each problem at its place
mstudio render          # out/making.webm: 1920 × 1080, 60 frames a second
```

| | |
|---|---|
| [src/making.ts](src/making.ts) | The film: a title, two stretches of recorded work, a last word |
| [src/shots/words.ts](src/shots/words.ts) | The title and the last word, animations of hanim |
| [data/making/](data/making) | The records: [drawn](data/making/drawn.requests.jsonl), the bar put together element by element (nine changes); [written](data/making/written.requests.jsonl), its code written anew, three agents at one file at the same moment (four changes) |
| [data/drawn.timeline.xdef.ts](data/drawn.timeline.xdef.ts), [data/written.timeline.xdef.ts](data/written.timeline.xdef.ts) | The cuts: which stretches are shown, how fast, what is said, where the camera looks |
| [plugins/status.bar/](plugins/status.bar) | The bar as the second record leaves it: the plugin the work was done on |

The records are of 2026-12-24. What arranged the window then is left out, and the source stands beside the canvas as it does in the workbench now; the changes are whole and in their order. Each step of a record holds the hash of what it left, so a film that would show something else does not render.

The bar went on from here: Meng Studio carries the finished plugin as [`bar`](../../modules/plugins/bar).
