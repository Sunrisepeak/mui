# Sites of documents, side by side

One corpus, [oweb's minimal documents](../../modules/projects/oweb/templates/docs) (seven pages in two languages and the generated reference: eight routes), built into a static site by [oweb](../../modules/projects/oweb) and by VitePress, Astro Starlight and mdBook at their pins, and measured from outside.

```sh
showcase-devtools bench sites                      # every side; npm installs their pins into target/bench-sites
showcase-devtools bench sites --no-install --ledger
showcase-devtools bench sites --no-install --scale 1000 [--ledger]   # a generated corpus of 1,000 pages
```

| Side | What builds it |
|---|---|
| `oweb` | the `oweb` command, a release build: documents alone, no program loaded |
| `oweb-engine` | the same with `--engine`: pages also take the program that draws and operates them |
| `vitepress` | VitePress 1.6.4, default theme, two locales, local search |
| `starlight` | Astro 7.4.13 with Starlight 0.43.2, default theme, two locales, Pagefind |
| `mdbook` | mdBook 0.5.2, default theme and search |

Their projects hold configuration only; the harness copies each to `target/bench-sites` with the corpus in the form the side reads. Routes, pins and visit conditions are in [`sites.bench.xdef.json`](../../tests/bench/competitors/sites/sites.bench.xdef.json).

## What is measured

- **The build**: from nothing written, the side's own command; wall time, the median of three in a row.
- **A cold visit of each route** in headless Chromium, on Lighthouse's mobile profile (1.6 Mbps, 150 ms, processor 4× slowed): bytes transferred, requests, what the first paint waits for, first and largest contentful paint, long-task blocking, and when a program has drawn.
- **What was written** (stored and as sent), a visit with scripts off, and what an agent that only fetches finds (a route's Markdown, `llms.txt`, a route table, the search index).

A round's number is the median over routes, a side's the median of rounds. `--ledger` judges the ratio a round against the strongest into `site.*` of the project `oweb`.

## The numbers

Measured 2026-11-27 (Linux x64, headless Chromium 159, five rounds; times move with load, bytes do not):

| side | build ms | files | stored kB | a route kB | requests | first paint ms | largest ms | program drawn ms |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| oweb | 27 | 24 | 91.0 | 2.4 | 1 | 238 | 238 | — |
| oweb-engine | 689 | 36 | 12407.6 | 2453.6 | 9 | 242 | 242 | 13148 |
| vitepress | 1572 | 48 | 1180.6 | 163.8 | 13 | 884 | 884 | — |
| starlight | 1006 | 53 | 1234.8 | 53.9 | 10 | 474 | 496 | — |
| mdbook | 41 | 44 | 1129.5 | 99.1 | 16 | 608 | 608 | — |

Every side's words are in the page without scripts, and the browser's find reaches them. Only oweb writes each route's Markdown and `llms.txt`.

| Ledger metric | against | ratio | verdict |
|---|---|---:|---|
| route transfer, requests | Starlight | 22.2×, 10.0× | far ahead |
| written bytes | mdBook | 12.4× | far ahead |
| render-blocking bytes | Starlight | 7.3× | ahead |
| first and largest contentful paint | Starlight | 2.0×, 2.1× | ahead |
| build | mdBook | 1.5× | ahead |
| transfer with the engine | Starlight | 0.022× | behind |
| build with the engine | mdBook | 0.059× | behind (not a core metric) |

A route of oweb's is one request: its HTML with its sheet inside. With its engine it paints as early, then takes 2.45 MB (46 times Starlight's route), which is why a site chooses it per route.

## A thousand pages

Pages of three documents' words in directories of 50, each side with the navigation its starter states for that shape; a page deep in the site is read as written.

| side | build ms | ms a page | files | stored kB | a page stored B | a page sent B | links in the page |
|---|---:|---:|---:|---:|---:|---:|---:|
| oweb | 1261 | 1.26 | 2008 | 15427.8 | 10662 | 2638 | 74 |
| vitepress | 32418 | 32.42 | 3026 | 409826.8 | 401336 | 26964 | 1007 |
| starlight | 3714 | 3.71 | 2046 | 172329.5 | 172391 | 14159 | 1012 |
| mdbook | 2976 | 2.98 | 1036 | 31330.8 | 21955 | 5791 | 8 |

Ledger: `site.scale.build.ms` ahead of mdBook (3.4× [2.4, 3.4]), pages sent 2.2× and written 2.0× ahead. A page of oweb's names its neighbourhood (its directory and each directory above), so a build grows with the pages: 0.30 s for 250 pages, 6.8 s for 4,000. Starlight and VitePress write the whole sidebar into every page; mdBook keeps its contents in one script.

## What it does not say

A sidebar with every page reaches any page in one step, oweb's navigation in two. The others' default themes carry a sidebar, a search box and a theme switch; oweb's page without a program carries the site's navigation, the page's contents and the page before and after. Chromium and one connection profile only.
