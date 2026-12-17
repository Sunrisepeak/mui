# omui.devtools

omui's own checks beside the repositories' common commands (mlibs.devtools, design 2026-12-17 §5.1): CI's acceptance steps, the agents' evaluations, AT-SPI, the README media, a wasm program in a real page, the site's page tools and the benchmarks. Its program is `omui-devtools`; `mui-system` composes it with the rest of the tree's.

## atspi

Examples 03 (the tally) and 07 (the notes) read and operated through AT-SPI, as a screen reader does (D-21): the accessibility bus turned on as Orca turns it on, each example on SDL's offscreen driver found in the registry by its window's name, its tree walked (names, roles, states, values), the +1 button pressed through Action, the goal slider read and set through Value, the draft field's text read through Text and written through EditableText, its caret and a word's selection moved, and the note added. It speaks D-Bus through mpal's own client (no libdbus, no busctl); mpal is preview, so `atspi` is the one part of this tool that rests on a preview package. A JSON report of every check; exit 1 when one failed.

With `--screen MONITOR` (RM2) the same walk runs on this machine's desktop: its own accessibility bus and registry (every other application in it; ours found by its program's name), each example in a real window of the machine's X server, opened on that monitor. What AT-SPI says is held to the window: a node's place on the screen is the window's corner plus its place in the window, the window's own pixels there are drawn, a press through Action is drawn in the window. The desktop's accessibility switch is its person's and is left alone: the examples find the switch on on a session bus of the check's (an AT-SPI bus launcher there, its settings in memory) and are told the desktop's accessibility bus (`AT_SPI_BUS_ADDRESS`). With `--ime` too (RM3), a fresh notes window composes in its field through the desktop's input method over XIM: `n` and `i` typed (XTEST, only while the window has the keyboard), the composition drawn in the window, the candidates opened at the field — read as what is drawn over the window on the screen inside its rectangle against the window's own pixels (where the window's own were the same before and after, two readings agreeing), nothing outside it — and the first candidate taken by the space (read back through Text: the field holds the composition and no space, so nothing was committed before it; AT-SPI's Text gives a field with its composition in it). Where the engine begins a window's input in direct mode (a first letter committed at once), the engine's own switch (Shift) turns composition on for the case and off after. The window's picture while composing goes to `target/atspi/composing.png`.

```sh
dbus-run-session -- omui-devtools atspi <tally> <notes-agent>    # the client alone
omui-devtools check atspi                                         # CI's Linux x64 rows: both built, a private bus
omui-devtools check atspi --screen HDMI-0                         # the desktop's buses, real windows on that monitor
omui-devtools check atspi --screen HDMI-0 --ime                   # and a composition through its input method
```

## site

The website's page tools (moved from `tools/ci/site-split.sh`, `site-profile.mjs` and `drive-page.mjs`, D-206). The site is one page (`site/`, G5): `omui build --web` in `site/` packs it.

```sh
omui-devtools site split [DIR] [--routes R,…] [--names MAP]   # the program cut in two by what its first screen runs (wasm-split; a profile at each route, default ""); --names: the first half by owner
omui-devtools site profile DIR OUT [--route R] [--idle MS]    # an instrumented page's first screen used; the functions that ran written
omui-devtools site drive URL OUT.png [SECONDS] [WIDTH] [HEIGHT] [SCRIPT] [--flag SWITCH]… [--click X,Y]
```

`split` gives up with a notice where there is no wasm-split or headless Chromium, and fails instead under `OMUI_REQUIRE_BROWSER=1` (CI).

## check site, dist-toy-loading

The site's checks in a real browser (moved from `tools/ci/site-browser.sh`, the page driver and `dist-toy-loading.mjs`). Chromium is headless and driven over the DevTools protocol by `omui.devtools.cdp`: the built site served on 127.0.0.1 as Pages serves it (gzip for the kinds a host compresses — `mlibs.delivery`'s, the same a site's delivery is measured by — made before the first request), a WebSocket client (masked frames, fragments, ping and pong, payloads of several MB), a deadline on every call (`OMUI_CDP_TIMEOUT_S`, default 120 s; after one stall later calls fail at once), events delivered in order on the caller's thread. The JavaScript a check evaluates in the page stays JavaScript (the allowlist's browser host JS); gzip is `mlibs.delivery`'s (preview: the site's server and its measures are the parts of this tool that rest on it).

```sh
omui-devtools check site [delivery] [path] [--page DIR] [--omui PATH]   # the site (G5): site/'s omui build --web unless given
omui-devtools check dist-toy-loading [--fixture FILE]                  # omui.gen's dist_toy tests first unless a fixture is given
omui-devtools check takeover --page DIR [--path /ROUTE/] [--widths 1280,768,390]   # a page built with its look (omui build --web --look), or a route of a site with its engine
omui-devtools check doors --page DIR [--path /ROUTE/] [--oweb PATH] [--omui PATH]     # a built site with its engine: its four doors, one answer (AG5)
```

`doors` holds a site's four doors to one answer (AG5; oweb's design §4.10). The built site is served as a static host serves it and one of its pages opened; an agent reaches the site by fetching its files, by the `oweb` command over the directory, by the tools the page offers, or connected to the page. Fetched: `llms.txt`, the route's `index.md`, the two tables. The command: `oweb site.describe` (its `text` must be `llms.txt` word for word), `page.read` (the route's `index.md`), `docs.search` for the route's title. The page's tools: what the page gave `document.modelContext` — the browser's own where it has one, else the check's stand-in set before the page's scripts, which the output says — must hold `site_describe`, `routes_list`, `page_read`, `docs_search` beside the interface's, each marked as only reading and with its listing's schema; called, they answer the same text, the same Markdown and the sections the command found, and the words searched for are then in the page's own search box with results under it (read through `window.omui.snapshot`). Connected: `window.omui.link()`'s code given to a real `omui connect` (a bridge directory of the check's own), then `omui page subjects` (the interface and the site), `omui page site.describe`, `omui page page.read --route …` and `omui page docs.search --query …` (and the same as a request whole, `omui page call`) — the same answers again. One step that differs fails; the report is `target/doors.report.xdef.json`. `oweb` and `omui.cli` are built here unless given.

`takeover` holds the bound of a page with a look (UI5, D-288): the page is served with its program held back, each word a reader sees is placed where the page's own document sets it, the program is let through, and when it has presented the same word is placed where the document layer sets it over the canvas — at each width, at the top of the document and with the reader scrolled 700 px down it. A word moves at most 2 px, half of them at most 1 px, none goes to another line, and at least 50 words are compared; one row over it fails, naming the two words that moved furthest (`target/takeover.report.xdef.json`). The page is still a text then: phrases of the document — two words that follow one another in one run of its text, up to eight on one line and eight where the line ends between them, and in a script written without spaces the two characters either side of a line's end — are asked of the browser's own find (`window.find`) once the words are placed, and one it does not reach fails, named in the report (`phrases.lost`; red 167). A page's live examples (the layer's elements marked `data-output`) are then operated: each one's first button that can be pressed is brought into view and pressed where the canvas shows it, and what the example shows must change — one that does not answer fails. Last, a link to another page of the site (the first the layer shows whose address has no scheme and another path) is pressed where the canvas shows it, and the browser must then be at its address — a page whose program follows nothing fails. Chromium only: Firefox's and WebKit's numbers are the design's own measurements.

`site` holds the site to `site/delivery.budget.xdef.json` (a cold visit, frames timed while its design plays; `target/site-perf.json`), then walks the visitor's path with real clicks (`target/site.json`, pictures in `target/site-pictures/`): the Live Design key, Copy with a pairing code on the clipboard and the circle breathing, the command tab, `omui connect <code>` pairing, the page connected with the agent's name, omui and platform, `omui page describe` and `snapshot`, the bridge stopped, reduced motion. `dist-toy-loading` runs the generated loader in a frame of its own in the page (node's vm context before), against the browser's own fetch, streams and WebAssembly.

`bench sites` (ST7) measures sites of documents side by side (tests/bench/competitors/sites): one corpus — the minimal documents — built by oweb (documents alone, and with the program that draws them), VitePress, Astro Starlight and mdBook, each at its pin. A round is, for each side in turn, a build from nothing written (the wall time of the side's own command) and a cold visit of every route in headless Chromium on the catalogue's connection and processor (Lighthouse's mobile profile): the bytes transferred, the requests, what the first paint waits for (the document and what the browser marks as blocking the rendering), the first and the largest contentful paint, the time long tasks blocked, when a page's program had drawn it. The first round also measures what was written (as stored, as a static host sends it) and visits each route with scripts off (are its words there). `--ledger` judges the rounds' samples into the lead ledger (`site.*` of the project `oweb`).

```sh
omui-devtools bench sites                      # every side, the catalogue's rounds; npm installs their pins into target/bench-sites
omui-devtools bench sites --no-install --rounds 1 --only oweb,mdbook
omui-devtools bench sites --no-install --ledger
omui-devtools bench sites --no-install --scale 1000   # how a build grows with the site: 1,000 pages made from the documents', built by each side
```

`omui-devtools bench material3 OUT` captures Material 3's controls in four states from their page (`tests/bench/competitors/compare/material3`, once bundled), the competitor's side of the controls' review.

## check, browser, media

The CI steps that were shell scripts (D-206), each a subcommand whose verdict is what the script's was:

- `check features | size | atspi | templates | reflect | sweep | toy | tools-e2e | agent-e2e | android | web | browser`: a feature chosen alone builds; a page's WebAssembly within its budget; examples read and operated as a screen reader does; the templates built from the release; the reflection canary; a sweep's agents; Toy's package and its doctor; the tools and the agent end to end; the Android row; the Web row's members; every wasm test program in Chromium.
- `browser PROGRAM.js [--preload DIR:AT]…`: a wasm test program in a real page of headless Chromium (its server on the loopback with mlibs.http's framing, the program's lines relayed, its summary line judged); `--headed` under `gpu --real` for the full browser on this machine's GPU.
- `media [--check] [--showcases] [SHOW…]`: the showcases' and the site's README pictures, made by their tests (scratch `readme-<name>`), copied in or held to them.

## eval

The evaluations, each using what it judges: a real agent (a fresh `claude -p` session, or codex) in an empty directory of its own, the outcome checked on the subject's own state or numbers ([tools/eval](../../../../../tools/eval/README.md)): `compare` (side-by-side, blinded, D-135), `tasks` (goals in words through `omui mcp --way`), `animate` (briefs graded by hanim's samples), `duel` (two agents play the fighting game), `materials controls` (the comparison's pictures), `hot-reload` (save to screen).
