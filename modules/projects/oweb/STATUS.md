# STATUS — oweb

This repository's open tasks and reds, at most 200 lines; a row a task (at most 600 characters, with its evidence). Dated facts; what is done is in the commits. Started 2026-12-18 from the system's record of the same tasks.

## Tasks

| Task | State | Evidence and what is left |
|---|---|---|
| ST1 the one-page design (D-284, D-285) | written, for review | a page's own HTML is its data; `index.html` and `index.md` a route; configuration and routes two kinds of data; seven build steps; the minimal core documents, eight pages |
| ST2 routes; each route written from its tree | done; owed below | `pages/**/*.md` are routes, each `index.html` (no script) and `index.md`; `oweb.config.ts`; `look`; `engine` by route. Takeover: ten rows of `/zh/`, `/zh/start/` outside UI5's bound (to decide). Owed: views and layouts in TypeScript; the window scrolling |
| ST3 the content pipeline; the minimal documents | done; red 164 | `templates/docs`: eight routes in two languages, each read back to its source; a `reference:` route generated at each build; a live example (`view` blocks, no script engine); the seven guides as one page, 23,090 B sent of 100,000. `template_test` 9 cases |
| ST4 three presets; `omui new` | in progress (steps 1–2) | a site is a package (`oweb.rules`); `omui new N --template oweb:docs`; a route may adopt an application's built page; `--config FILE`. Next: the presets `page` and `site` |
| ST5 the search index | done | `site.search.xdef.json` (`search@1`) from a page's tree; `docs.search` and a page's box answer by one function; headless Chromium: typed, found, followed |
| ST6 delivery: the manifest, the budgets, Pages | done (published) | a route readable ≤ 100,000 B sent or the build fails naming it (the template: 13,809); the program's share counted (red 166); Pages publishes the template (run 45915256556). The action: the release's |
| AG5 the site's operations; four doors (D-265) | done (Pages green at bc9ea78b) | one subject; the command reads a site as built; the page's subject `site` (`oweb.reader`, +16.4 kB sent); `check doors` in a browser: one `llms.txt`, one `index.md`, the same sections; 18 steps |
| Side by side (`bench sites`) | measured 2026-11-27 | a route 2.4 kB (Starlight 53.9), build 27 ms (mdBook 41); 1,000 pages 1.26 s, a page 10.7 kB (mdBook 2.98 s, VitePress 32.4); the bench lives in the showcase |

## Reds

The program's weight and a long page's scrolling are omui's (reds 166, 164); the faces' cut is mlibs.text.subset's (CF3).
