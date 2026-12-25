# oweb

A site framework on omui: one semantic tree published as a site that people, search engines and agents each read in their own way.

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| One content, three readings: canvas, HTML and Markdown are writings of one tree, each route read back to its source | preview | [site_test](tests/site/site_test.cpp), [template_test](tests/site/template_test.cpp) |
| An agent arrives as a person does: an address is enough; four doors, one answer | preview | [doors_test](tests/site/doors_test.cpp) |
| A route is one request of 2.4 kB painted at 238 ms: against Starlight 22× fewer bytes and 2.0× sooner; the build 27 ms where mdBook's takes 41 (2026-11-27) <!-- claim:oweb.docs-route --> | preview | [site_test](tests/site/site_test.cpp) |
| A page takes the program that draws it only when its route says, and the program reads the page's own HTML back | preview | [layer_test](tests/site/layer_test.cpp), [reader](modules/reader/README.md) |

## Start

Depend on `oweb = { git = "https://github.com/meng-engine/oweb", rev = "…" }`, or use the command: `oweb site.build --site docs --out dist` writes each route of `docs/pages/` as HTML and Markdown.

## Layout

| Directory | What it holds |
|---|---|
| [src](src) | The builder, the command `oweb` and its catalog |
| [modules](modules/README.md) | `rules` (build rule), `reader` (the page's program), `shell` (the page's view and search) |
| [docs](docs/README.md), [tools](tools/README.md), [templates](templates) | [Design](docs/design.md) ([中文](docs/design.zh.md)), [guide](docs/guide.md); `oweb-devtools`; the documents template |

## Agent surface

The subject `site` (`oweb@1`): `site.build`, `describe`, `routes`, `page`, `search` ([catalog](oweb.ops.xdef.ts), `oweb mcp`). A built site is itself a surface: `llms.txt`, each route's `index.md`, the routes and search tables; a page with its program answers from inside.

## Status

Preview (0.1.0). The system's [site](https://github.com/meng-engine/site) is built with it ([status](docs/status.md)).

### Known limitations

- **The program's weight** (foundation): a documents site's program is 1,412,187 B as sent, held to 1,450,000; the Web line of about 1.1 MB is not met. A page takes it by its route's choice, not by default.
- **A long page scrolled in a browser drops frames** (foundation): omui's Web host.
- **Faces cut by characters keep glyph ids** (foundation): a face used for two characters is still 0.38 MB; a look stays opt-in until that is cut.

## In the system

Layer 4, a framework on omui beside the game layer: neither knows the other. Depends on [omui](https://github.com/meng-engine/omui) and [mlibs](https://github.com/meng-engine/mlibs); nothing of meng. Apache-2.0.
