# omui.devtools

omui's own checks beside the repositories' common commands ([mlibs.devtools](../../../../../tools/devtools)): assistive technology, a wasm program in a real page, a packed page, the pictures of READMEs.

| Command | What it does |
|---|---|
| `check atspi [--screen MONITOR] [--ime]` | Two examples read and operated as a screen reader does |
| `check browser`, `browser PROGRAM.js` | A test program in headless Chromium, with WebGPU and WebGL2 |
| `check dist-toy-loading`, `check takeover`, `check doors` | A built page: its loading, the static page taken over in place, its doors with one answer |
| `check sweep` | Every action of every node of every program, performed and undone |
| `check features`, `size`, `templates`, `toy`, `tools-e2e`, `agent-e2e`, `android`, `web` | Acceptance steps, one verdict each |
| `page split`, `page profile`, `page drive` | A page's program cut in two by what its first screen runs; a page driven and pictured |
| `ask-page` | A page asked as the agents in it ask it |
| `media [--check]` | The READMEs' pictures, made by their tests, copied in or held to them |

```sh
omui-devtools check atspi
omui-devtools page split target/dist/app --budget size.budgets.xdef.json
```

Frames are judged from outside the program (`omui.devtools.x11`): the display's own count of refreshes and the drawings the X server had in each. `tests/pacing/` holds the 3D viewport and one to three windows to the frames' gate so, on a real display (`OMUI_REAL_WINDOW_AT=x,y`).

Its page driver, `omui.devtools.browser`, serves other repositories' checks. A step whose browser or device is missing says so; under `OMUI_REQUIRE_BROWSER=1` it fails.

In depth: [docs/checks.md](../../docs/checks.md).
