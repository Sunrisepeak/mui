// A site's reading operations as its own page answers them (0.1.0 plan AG5; oweb's design §4.10): the subject
// `site` a page's program adds to its runtime — asked through the page's tools (WebMCP) or a connection to the
// page (`omui connect`). They are the `oweb` command's reading operations without `site`: the site is the one the
// page is of, its files fetched by the page when first asked for. ops-gen makes the catalog
// (src/catalog/catalog.cppm), the listing (site.ops.json) and the reference (site.ops.md); effects are openas's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "site",
  module: "oweb.reader",
  namespace: "oweb::reader",
  doc: "The site this page is of, asked from inside the page: what it is, its routes, the sections that answer a question, a page as it was written. The answers are the ones the `oweb` command gives of the site as built and the ones its static files hold (llms.txt, each route's index.md, site.search.xdef.json) — whichever door an agent comes by, a site says the same. Its files are fetched when first asked for, once; a reader who asks nothing pays for none. Outside a page the same questions are the `oweb` command's or plain fetches of the site's files. Operating the page, following a link or pressing a button of a live example, is the interface's (`ui.snapshot`, `ui.act`); building a site is the `oweb` command's.",
  generated: "src/catalog",
  tasks: [
    {
      name: "read-the-site",
      summary: "What the site is and holds, the sections that answer a question, then a page as Markdown",
      doc: "The page has taken its program (a route that loads it `eager` has at once; one that waits takes it at the first thing only a program answers); nothing of the site is fetched until something is asked, and the first asking fetches the table it needs (the routes, or the search's index), once. The subject is asked where the page's interface is asked, by its operations' whole names: in the page, `window.omui.request({op: \"site.describe\"})`, or the tools the page offers a browser's agent (WebMCP: `site_describe`, `routes_list`, `page_read`, `docs_search`); connected by `omui connect <the page's code>`, `omui page site.describe`, `omui page docs.search --query \"words\"`; `subjects` says who is there (`omui page subjects`). Not knowing the site, `site.describe` gives its title, address, languages, each route with its title and its Markdown's address, and the requests to go on with, sent as they stand; its `text` is the site's `llms.txt`, word for word. `docs.search` with a `query` gives the sections that hold every word, best first: route, anchor, the headings above, the line that says so. The words are put in the page's own search box, and what they find is listed under it, so whoever reads the page sees what was asked. `page.read` with a `route` gives its Markdown, the file the site serves at that route's `index.md`: read this, not the page's nodes, for what a page says; `as: \"html\"` gives the page as written. `routes.list` gives every route with its headings and their anchors. An answer is the one `oweb <operation> --site <the built site>` gives: compare `text` of `site.describe` with the site's `llms.txt`, a `page.read` with the route's `index.md`. A file that did not come is said with its address and why; ask again (it is fetched again), or ask `site.describe` for what the site holds.",
      steps: [
        { op: "site.describe" },
        { op: "docs.search", query: "install" },
        { op: "page.read", route: "/" },
      ],
    },
  ],
  operations: [
    {
      name: "site.describe",
      effect: "read",
      summary: "What the site is, as it says it at each of its doors: its title, address and languages, each route with its title and its Markdown's address, the requests to go on with — and the text its build wrote as llms.txt",
      params: [],
      result: "json",
      cost: "bounded",
    },
    {
      name: "routes.list",
      effect: "read",
      summary: "The site's routes: each its address, source, title, language and headings with their anchors",
      params: [],
      result: "json",
      cost: "bounded",
    },
    {
      name: "page.read",
      effect: "read",
      summary: "One route as it was written: its Markdown (what an agent that only fetches reads) or its HTML",
      params: [
        { name: "route", type: "string", doc: "its address in the site (/guide/start/)" },
        { name: "as", type: "string", doc: "markdown (default) or html", optional: true, values: ["markdown", "html"] },
      ],
      result: "json",
      cost: "bounded",
    },
    {
      name: "docs.search",
      effect: "read",
      summary: "The sections of the site's pages that hold every word asked for, best first: each its route, its anchor, the headings it is under and the line that says so. The words are also put in the page's search box: who reads the page sees what was asked and what was found",
      params: [
        { name: "query", type: "string", doc: "the words; text without spaces between words matches by characters in a row" },
        { name: "limit", type: "string", doc: "the most sections answered (default 8)", optional: true },
      ],
      result: "json",
      cost: "bounded",
    },
  ],
});
