# oweb

A site framework on omui: one semantic tree published as a site that people, search engines and agents each read in their own way.

No picture of its own yet: the documents template it builds is published as a page, and the system's site in [meng-engine/site](https://github.com/meng-engine/site) is built with it.

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| One content, three readings: the canvas, the HTML and the Markdown are writings of one tree, each route read back to its source's document | preview | [site_test](tests/site/site_test.cpp), [template_test](tests/site/template_test.cpp) |
| An agent arrives as a person does: an address is enough — `llms.txt`, a page's Markdown, the page's own tools, a connection — four doors, one answer | preview | [doors_test](tests/site/doors_test.cpp) |
| A route is one request of 2.4 kB painted at 238 ms: against Starlight 22× fewer bytes and 2.0× sooner; the build 27 ms where mdBook's takes 41 (2026-11-27) <!-- claim:oweb.docs-route --> | preview | [site_test](tests/site/site_test.cpp) |
| A page takes the program that draws it only when its route says, and the program reads the page's own HTML back: no Markdown, state or parser shipped twice | preview | [layer_test](tests/site/layer_test.cpp), [reader](modules/reader/README.md) |

## Start

```toml
[dependencies]
oweb = { git = "https://github.com/meng-engine/oweb", rev = "…" }  # the commit the train names; or the command: oweb site.build --site docs --out dist
```

A site of three pages in two languages built into a directory, every route written as HTML and as Markdown:

<!-- code: tests/site/site_test.cpp#readme -->
```cpp
const auto out = scratch("docs");
const auto built = oweb::build(data() / "docs", out, {.languages = {"en", "zh"}, .url = "https://example.org/notes/"});
expect(built.has_value()) << (built ? "" : built.error());
if (!built) return;
expect(built->routes.size() == 3u && built->delivery.files.size() == 12u) << built->delivery.files.size();
```

## Agent surface

The subject `site` (interface `oweb@1`) behind the tool kernel: `site.build` (reversible), `site.describe`, `site.routes`, `site.page`, `site.search`; catalog [oweb.ops.xdef.ts](oweb.ops.xdef.ts), tasks [oweb.ops.md](src/catalog/oweb.ops.md), `oweb mcp`. The reading operations answer the same of a source or a built site; a page that has taken its program answers them from inside (the subject `site` of [oweb.reader](modules/reader)). A built site is itself a surface: `llms.txt`, each route's `index.md`, the routes, search and delivery tables, with no engine and no script.

## Packages

| Package | Label | What it is |
|---|---|---|
| `oweb` | preview | The builder, the command `oweb` and its catalog |
| [oweb.rules](modules/rules) | preview | The build rule: a package that is a site has its site written at each build |
| [oweb.reader](modules/reader) | preview | The program a site's pages load: it reads the page's own HTML back and draws it |
| [oweb.shell](modules/shell) | preview | A page's shell as a view, one function for the builder and the program; search |
| [oweb.devtools](tools) | preview | `oweb-devtools`: this repository's checks |

The documents template (`templates/docs`, `omui new N --template oweb:docs`) is the sample and the start of a site. In depth: [docs/guide.md](docs/guide.md).

## Status

Preview (0.1.0). Not yet: pages and layouts written as TypeScript views, code highlighting, the `page` and `site` presets, the window scrolling a page that has a program, the program cut to what reading needs.

### Known limitations

- **The program's weight** (foundation): a documents site's program is 1,412,187 B as sent (its launcher and first part), held to 1,450,000 (D-450); D-247's Web line of about 1.1 MB is not met (omui's red 166). A page takes it by its route's choice, not by default.
- **A long page scrolled in a browser drops frames** (foundation): omui's Web host, red 164.
- **Faces cut by characters keep glyph ids** (foundation): a face used for two characters is still 0.38 MB (`mlibs.text.subset`); a look stays opt-in until that is cut.

## In the system

Layer 4, a framework on omui beside the game layer: neither knows the other (D-275). Depends on [omui](https://github.com/meng-engine/omui) (views, the semantic tree, the headless host, the base and Markdown components) and [mlibs](https://github.com/meng-engine/mlibs) (`mlibs.markdown`, `meng.agent`, `mlibs.text.fonts`, `mlibs.delivery`); nothing of meng. Used by the [site](https://github.com/meng-engine/site).

## Licence

Apache-2.0 (`LICENSE`).
