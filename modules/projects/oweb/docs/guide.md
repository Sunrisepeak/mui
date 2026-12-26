# A site with oweb

One command publishes a directory of pages as a site; the same build writes HTML for people and search engines and Markdown for agents.

```sh
oweb site.build --site docs --out dist --languages en,zh --url https://example.org/docs/
oweb site.routes --site docs
oweb site.describe --site dist                          # what a site is: routes, their Markdown, what to ask next
oweb site.page --site docs --route /guide/start/        # a page as Markdown
oweb site.search --site docs --query "first window"     # the sections that answer: route, anchor, trail, line
oweb mcp                                                # the same operations to an MCP client
```

In a program, a site of three pages in two languages is built into a directory, each route written as HTML and Markdown:

<!-- code: tests/site/site_test.cpp#readme -->
```cpp
const auto out = scratch("docs");
const auto built = oweb::build(data() / "docs", out, {.languages = {"en", "zh"}, .url = "https://example.org/notes/"});
expect(built.has_value()) << (built ? "" : built.error());
if (!built) return;
expect(built->routes.size() == 3u && built->delivery.files.size() == 12u) << built->delivery.files.size();
```

## What a site is

A directory with `pages/`. Each Markdown file is a route: `pages/index.md` is `/`, `pages/guide/start.md` is `/guide/start/`, a directory's `index.md` the directory's. A first directory named as one of the languages holds that language's pages.

`oweb.config.ts` (`defineSite` from `oweb/define`, declared data of kind `site@1`) states the title, address, languages, budgets and, where the order or addresses are not the directory's, the routes. A request's options stand over it, and `--config FILE` builds the same pages as another site. A field of no kind is a problem at its place. A route may also be:

- an application's built page (`{ path: "/", page: "<directory>" }`, the output of `omui build --web`), served as built, a route like any other in navigation, search and `llms.txt` by what its static first screen says;
- a generated reference (`reference: "../tool/tool.ops.xdef.ts"`): each build reads the operation catalog, so the page cannot go stale.

A link inside the site that leads nowhere (no route, no anchor, no picture) is not built: each is named with its page and nothing is written.

## What is built

Each route is evaluated once, headless, into its semantic tree, and the tree is written twice:

| File | Holds | Read by |
|---|---|---|
| `index.html` | the page as HTML with a small default sheet (light and dark, plain on paper) | a person before any program, a search engine |
| `index.md` | the document as Markdown | an agent that only fetches |

The page's own parts are navigation landmarks: the site's pages, the page's contents, the page before and after. `site.routes.xdef.json`, `llms.txt` and (with an address) `sitemap.xml` come from one routes table; `404.html` answers a lost address. **Search** is one index made from the tree (`site.search.xdef.json`): a page's sections, matched by every word asked (Latin words by their beginning without case; text without spaces by characters in a row). A person's search box and an agent's `site.search` read it with one function.

**Delivery** is counted and held: `site.delivery.xdef.json` lists every file as stored and as sent, and a route's `index.html` over `--readable` (100,000 bytes) fails the build. The program's share is counted beside it (`budgets: { program: N }`).

## The look

`look: true` draws each route once, light and dark, and writes into `index.html` what the frame drew: each element's layout as CSS, its face, size, colour and ground. Faces are the site's own files, cut to the characters its pages show (`mlibs.text.subset`). The document is the same: HTML read back and Markdown do not change.

## A program on a page

`engine: "<a world's directory>"` (or `--engine DIR`) lets a page load the program that draws it, built by [oweb.reader](../modules/reader). The page reads with no script exactly as before and takes the program when its route says: `load: "eager"` (default), `"idle"` or `"interaction"`. The program reads the page's own HTML back and makes the view the builder made, so the layer over the canvas takes the written elements over one for one; the page's pictures and font cuts are the page's own, asked for once. A block of the language `view` is a view document, shown running above its source; without a program it is there as it starts, and a page with such a block takes its program. A navigation of one's own is a function of the page's parts ([oweb.shell](../modules/shell)), given to the builder and the program alike.

## Templates

A site is a package: `build.mcpp` calls `oweb::rules::site()` ([oweb.rules](../modules/rules)) and `mcpp build` writes it into `target/site`. `omui new NAME --template oweb:docs` makes the minimal documents (`templates/docs`): two languages, a generated reference and a live example. The template is also what the round-trip checks, the search checks and the comparison use.

## Side by side

[tests/bench sites](../../../../tests/bench/competitors/sites/README.md) builds the template with oweb, VitePress, Starlight and mdBook and visits each route cold on a slow mobile profile. <!-- claim:oweb.docs-route -->A route of oweb's is one request of 2.4 kB, painted at 238 ms, against the strongest (Starlight) with fewer bytes and sooner; with its program a route is far heavier than Starlight's, which is why a page takes it by its route's choice.

## Not yet

Pages or layouts written as TypeScript views, code highlighting, the `page` and `site` presets, the window scrolling a page that has a program, the program cut to what reading needs.

## Entry points

`oweb site.build`; the site's configuration and request options; the library (`oweb::configured`, `collect`, `evaluate`, `build` and the table writers `routes_json`, `llms_txt`, `sitemap_xml`, `search_json`). Operations are the catalog [oweb.ops.xdef.ts](../oweb.ops.xdef.ts) ([use](../src/catalog/oweb.ops.md)). `tests/site/site_test.cpp` builds sites and reads every route back; `doors_test.cpp` holds the doors to one answer.
