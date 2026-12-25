# omui.host.web

omui in the browser: `wasm32-emscripten`, one thread, a canvas, and the semantic tree as elements over it.

```cpp
import omui.host.web;

omui::Web w({.title = "Notes"});
w.mount("main", notes());
return w.run();
```

```js
const { data } = await window.omui.find({ role: "button", name: "Save*" });
const r = await window.omui.act("notes/delete", "activate");   // r.exitCode 2: needs-answer
```

- **Drawing**: the page's WebGPU, else its WebGL2, else the CPU. A kind of device lost twice as soon as it is made is given up. `WebOptions::renderer` insists on one.
- **Input**: pointer, touch, wheel, keys, input methods, the clipboard, standard gamepads; the person's own events only. A press on the canvas is the canvas's until it is released.
- **Frames**: the page's `requestAnimationFrame`, only while one is wanted.
- **The document layer** (`DomMirror`): each node as the HTML element the static page writes for it, so a reader, a translation or a search finds the text.
- **Agents**: `window.omui`, and the page's `document.modelContext` where the browser has it. openas decides; what only a person may do is refused.
- **The person's settings**: appearance, less motion and less transparency are followed as they change.
- **Store**: the program's `Store` is the page's `localStorage`, under `omui/<app>/`.

`omui::run` uses this host on the Web, so an application builds for the browser unchanged. Off the Web the package builds without a page: the same loop, stepped by hand, which its tests drive.

| Package | |
|---|---|
| [toy](src/toy) | Bilibili Toy's SDK (`window.toy`) as a thin optional layer: lifecycle, cloud storage, leaderboards |

Limits: no IndexedDB for what is larger than `localStorage` holds; the clipboard holds text only. In depth: [docs/web.md](../../../docs/web.md).
