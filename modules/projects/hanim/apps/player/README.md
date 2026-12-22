# hanim.player

hanim's animations played in a page: a document or a state machine opened, played, sought and drawn on a canvas, by the reader and the engine the studio uses. An npm package (`hanim-player`): one WebAssembly program and a thin JavaScript module.

```js
import { play } from "hanim-player";

const player = await play(canvas, animation);          // `animation@1`, or a Lottie file: an object, or its text
await player.seek(0.5);                                // any moment, in any order

const button = await play(canvas, machine, { sources: { rest, glow, squash } });   // `machine@1`
canvas.onpointerenter = () => button.set("hovered", true);
canvas.onpointerdown  = () => button.fire("press");
```

- **The same picture as the studio's.** A document is read by [`hanim.document`](../../modules/document) and drawn by mrender's raster, the reference; a moment is a function of the document, its inputs and the time, to the pixel. What the studio renders headless is what a page shows.
- **A document with problems opens nothing.** The error lists every problem, each at its JSON pointer (`error.problems`).
- **Lottie files too**, mapped to hanim's values by [`hanim.lottie`](../../modules/visual): what of a file is not drawn is listed when it opens (`player.refused`), never dropped in silence.
- **States and inputs.** A `machine@1` moves between states that play animations of either kind, crossfading as its transitions say; the page writes its inputs. A seek of a machine goes to the state its inputs up to then left it in.
- **No frame without a change.** A player asks for the browser's frames while it plays and is on screen. A machine at rest draws nothing. Playing starts at once unless the person prefers reduced motion.
- **An agent on the page has the same operations.** `load()` gives the module: `operations`, the catalog's, a method each, and `tools(catalog)`, the same for a page's agent in WebMCP's shape (`navigator.modelContext`). Under Node `load()` and `draw()` need no page.

## Build and install

```bash
mcpp pack -p modules/projects/hanim/apps/player --target wasm32-emscripten --profile web -o hanim-player.tar.gz
npm install ./hanim-player.tar.gz
```

The archive is the npm package as it stands: `package.json` at its top, `js/` (what a page imports), `bin/` (the program; its `.symbols` name a stack's functions, no page fetches them). `npm install` needs nothing else: no dependency, no install script.

| 2026-12-22, bytes (gzip) | WebAssembly | JavaScript |
|---|---:|---:|
| `hanim-player` 0.1.0 | 1,706,756 (627,965) | 33,452 (7,306) |
| Rive 2.61.0, its lite runtime | 939,774 (387,563) | 49,201 (18,810) |

Behind: 1.8 times Rive's program. About an eighth is the standard library's `std::format` with its locales, 75 KB the text of GPU shaders the page's CPU drawing never compiles; both are the framework's, and what brings them down is there. [`size.budget.xdef.json`](size.budget.xdef.json) holds what is measured.

## Agent surface

The subject `player` (`hanim.player@1`; [catalog](player.ops.xdef.ts), [reference](src/catalog/player.ops.md)): `player.open`, `close`, `play`, `pause`, `seek`, `set`, `fire` and `state`. Its clock is the page's, told as it draws. Natively `hanim-player` answers the same requests over lines on standard input.

## Tests

`mcpp test -p modules/projects/hanim/apps/player`: the subject's contract and each kind of document (`player_test`). With `HANIM_PLAYER_PACKAGE` naming the packed archive, `package_test` installs it in a clean directory, compares its pictures under Node with the native player's pixel by pixel, and plays a page in headless Chromium.

## Limits

- Formulas, graphs and 3D worlds are the studio's extensions (a text engine, a mesh pass): a page refuses a document that has one, where it asks, and says to draw it as paths instead.
- Pictures are drawn on the CPU, in the page's thread.
- A machine's bound properties (`bindings`) are values the page reads in `state`; no node of a source takes them.
