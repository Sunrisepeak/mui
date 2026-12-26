// oweb's operations (0.1.0 plan §4.4, D-275): what a person at a terminal or an Agent does with a site without
// opening a page, through the `oweb` command — the subject `site` behind the tool kernel's entries
// (`oweb site.build --site docs --out dist`, `oweb mcp`; records out, exit 0 done, 1 failed with why). ops-gen
// makes the catalog (src/catalog/catalog.cppm), the listing (oweb.ops.json) and the reference (oweb.ops.md);
// effects are openas's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "oweb",
  module: "oweb",
  namespace: "oweb",
  doc: "A site states its title, address, languages, routes and budget in its oweb.config.ts; every operation reads it and a request's options stand over it. Build a directory of pages into a site whose every route is its semantic tree written as HTML and as Markdown. Ask a site what it is, list its routes, read one page as an agent that only fetches would, and search every page's sections — of its source, without building it, or of the site as built: the directory a build wrote, read as it was published. Writing an application is omui's; the engine on the page, layouts, search and deployment come with the framework's later tasks (README).",
  generated: "src/catalog",
  operations: [
    {
      name: "site.build",
      effect: "reversible",
      summary: "Build the site: each page of pages/ a route with its index.html (the tree as HTML: readable with no script) and index.md (the tree as Markdown), the routes table, llms.txt, the search index, 404.html for a lost address, given the site's address sitemap.xml, and the delivery manifest — every file as stored and as a static host sends it, each route's bytes before it reads held to a budget (over it: written, and failed with where). A link inside the site that leads nowhere fails the build with each one said, and nothing is written",
      params: [
        { name: "site", type: "path", doc: "the site's directory (it holds pages/)" },
        { name: "config", type: "path", doc: "the site's configuration, where it is not the oweb.config.ts in its directory: the same pages as another site — what it states beside the pages (an engine, a route's built page, a catalog) is from its own directory", optional: true },
        { name: "out", type: "path", doc: "the directory written" },
        { name: "title", type: "string", doc: "the site's title (default: its first page's)", optional: true },
        { name: "languages", type: "string", doc: "its languages, the default first: en,zh — a first directory of that name is that language's pages", optional: true },
        { name: "url", type: "string", doc: "where it is served (https://example.org/docs/): the sitemap's addresses", optional: true },
        { name: "readable", type: "string", doc: "the most bytes a route sends before it reads, its index.html as gzip (default 100000; 0 holds none)", optional: true },
        { name: "engine", type: "path", doc: "the program its pages load in a browser: a world's directory (omui build --web of oweb.reader) — served once from engine/, each page still its document until it takes the program", optional: true },
        { name: "load", type: "string", doc: "when a page takes the program where its route does not say: eager (default), idle, interaction", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "delete the directory written",
    },
    {
      name: "site.describe",
      effect: "read",
      summary: "What a site is, as it says it at each of its doors: its title, address and languages, each route with its title and its Markdown's address, the requests to go on with — and the text a build writes as llms.txt, the same words an agent that only fetches is given",
      params: [
        { name: "site", type: "path", doc: "the site's directory: its source (it holds pages/), or the site as built (the directory a build wrote: read as published, nothing evaluated)" },
        { name: "config", type: "path", doc: "the site's configuration, where it is not the oweb.config.ts in its directory: the same pages as another site — what it states beside the pages (an engine, a route's built page, a catalog) is from its own directory", optional: true },
        { name: "languages", type: "string", doc: "its languages, the default first", optional: true },
        { name: "url", type: "string", doc: "where a source is served, where its configuration does not say: the addresses its description gives (a built site states its own)", optional: true },
      ],
      result: "json",
      cost: "instant",
    },
    {
      name: "site.routes",
      effect: "read",
      summary: "The routes a site's pages give: each its address, source, title, language and headings with their anchors",
      params: [
        { name: "site", type: "path", doc: "the site's directory: its source (it holds pages/), or the site as built (the directory a build wrote: read as published, nothing evaluated)" },
        { name: "config", type: "path", doc: "the site's configuration, where it is not the oweb.config.ts in its directory: the same pages as another site — what it states beside the pages (an engine, a route's built page, a catalog) is from its own directory", optional: true },
        { name: "languages", type: "string", doc: "its languages, the default first", optional: true },
      ],
      result: "json",
      cost: "instant",
    },
    {
      name: "site.page",
      effect: "read",
      summary: "One route as it is written — evaluated now from a site's source, or read from a site as built: its Markdown (what an agent that only fetches reads) or its HTML",
      params: [
        { name: "site", type: "path", doc: "the site's directory: its source (it holds pages/), or the site as built (the directory a build wrote: read as published, nothing evaluated)" },
        { name: "config", type: "path", doc: "the site's configuration, where it is not the oweb.config.ts in its directory: the same pages as another site — what it states beside the pages (an engine, a route's built page, a catalog) is from its own directory", optional: true },
        { name: "route", type: "string", doc: "its address (/guide/start/)" },
        { name: "as", type: "string", doc: "markdown (default) or html", optional: true, values: ["markdown", "html"] },
        { name: "languages", type: "string", doc: "the site's languages, the default first", optional: true },
      ],
      result: "json",
      cost: "bounded",
    },
    {
      name: "site.search",
      effect: "read",
      summary: "The sections of a site's pages that hold every word asked for, best first: each its route, its anchor, the headings it is under and the line that says so — the same index a built site serves as site.search.xdef.json",
      params: [
        { name: "site", type: "path", doc: "the site's directory: its source (it holds pages/), or the site as built (the directory a build wrote: read as published, nothing evaluated)" },
        { name: "config", type: "path", doc: "the site's configuration, where it is not the oweb.config.ts in its directory: the same pages as another site — what it states beside the pages (an engine, a route's built page, a catalog) is from its own directory", optional: true },
        { name: "query", type: "string", doc: "the words; text without spaces between words matches by characters in a row" },
        { name: "limit", type: "string", doc: "how many at most (default 8)", optional: true },
        { name: "languages", type: "string", doc: "the site's languages, the default first", optional: true },
      ],
      result: "json",
      cost: "bounded",
    },
  ],
  tasks: [
    {
      name: "read-a-site",
      summary: "What a site is and holds, the sections that answer a question, then the page as Markdown — its source, or the site as built",
      doc: "Not knowing the site, `site.describe` says what it is: title, address, languages, each route with its Markdown's address, and the requests to go on with, sent as they stand; its `text` is the site's `llms.txt`, word for word. `site` is the site's source (it holds `pages/`) or the site as built (the directory `site.build` wrote, or a copy of what its host serves): a built site is read as it was published, nothing evaluated. A question comes first: `site.search` answers with the sections that hold every word (route, anchor, the headings above, the line that says so, and where the page's Markdown is); then read that page. `site.page` gives the page as Markdown, the same text the built site serves at `/guide/start/index.md`: read this, not the HTML; `as` `html` gives the whole page as it reads with no script. `site.routes` says the routes: address, source, title, language, headings with their anchors. On a published site with only its address there is no command: fetch `llms.txt` (every page's title and its Markdown's address), then the `index.md` of the page; `site.routes.xdef.json` has the headings and anchors, and `site.search.xdef.json` every section's text. An answer is the one `oweb <operation> --site <the built site>` gives: compare `text` of `site.describe` with the site's `llms.txt`, a `site.page` with the route's `index.md`.",
      steps: [
        { op: "site.describe", site: "docs" },
        { op: "site.search", site: "docs", query: "install" },
        { op: "site.page", site: "docs", route: "/" },
      ],
    },
    {
      name: "build-a-site",
      summary: "Every route written as HTML and as Markdown, with the site's tables",
      doc: "A site is a directory with `pages/`: each Markdown file is a route; the stated `routes` (`defineSite` from `oweb/define`: `title`, `url`, `languages`, `routes`, `budgets`) are the site's pages and their order, and without them every page of `pages/` is a route. A site with more than one language names them, the default first (`languages: [\"en\", \"zh\"]`, or the request's `languages`): the pages under `pages/zh/` are then the Chinese ones. A stated route with `reference: \"<product>.ops.xdef.ts\"` instead of `source` is that catalog's reference, generated at each build; link to it by its address (`/reference/ops/`). A stated route with `page: \"<directory>\"` is an application's page as its build wrote it (`omui build --web`): served as built with its files, and listed, searched and read as Markdown by what its own document says; link to it by its address (`/`), and from it by addresses from where it is served (`start/`). `site.build` writes every route's `index.html` and `index.md`, the pictures beside the pages, `site.routes.xdef.json`, `llms.txt`, `site.search.xdef.json` and `site.delivery.xdef.json`; `404.html` (the site's `pages/404.md`, or a default) and `.nojekyll`; with `url` also `sitemap.xml`, and `404.html`'s links are from that address's path. The answer lists each file with its bytes, and its `budgets` say what each route sends before it reads: over the budget the build fails (exit 1) naming the route, so the page is shortened or the budget stated (`readable`, in bytes). A link between pages is written `guide/start.md` in the source: check it became the route's directory in `index.html` and its `index.md` in the Markdown. Two pages of one address (`a.md` and `a/index.md`) are refused, naming both. Keep the command and the answer's `files`.",
      steps: [{ op: "site.build", site: "docs", out: "dist" }],
    },
  ],
});
