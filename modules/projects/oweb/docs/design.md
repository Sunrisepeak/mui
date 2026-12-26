# oweb: design

[中文](design.zh.md)

## The problem

A site has three readers: a person, a search engine and an agent. Frameworks write for the first with a script application, then add metadata for the second and a separate text for the third, and the three drift apart. A visitor who only reads also pays for the program that draws the page.

## The model

```text
pages/*.md, oweb.config.ts ──▶ route ──▶ one semantic tree ──▶ index.html   (a person, a search engine)
                                             │           ├──▶ index.md     (an agent that only fetches)
                                             │           └──▶ site tables  (routes, search, llms.txt, delivery)
                                             └──▶ canvas, only if the route says: the program
                                                  reads the page's own HTML back and draws the same tree
```

## Core contracts

| Contract | What it holds | Where |
|---|---|---|
| Writings | a page's HTML read back, and its Markdown parsed again, are the document it was given | omui's semantic writers; held on every route by `template_test` |
| Tables | `site.routes`, `site.search` (`search@1`), `site.delivery` (`delivery@1`), `llms.txt` | `oweb`, `mlibs.delivery` |
| One view | the builder and the program make the page's view from one function, so a node has one id in both | [oweb.shell](../modules/shell) |
| The page's program | it starts on the built page and takes the written elements over one for one | [oweb.reader](../modules/reader) |
| Agent doors | the command, the page's tools, an agent connected to the page and the fetched files answer alike | `tests/site/doors_test.cpp` |

## Decisions

**One tree, written twice.** Nothing is written that the tree does not hold, and neither writing loses what it holds. Not taken: a template engine per output, or a second Markdown source for agents.

**A page reads without a script.** The program is a route's choice (`eager`, `idle`, `interaction`, or none). Not taken: an application shell that must load before a page is read.

**The program reads the page's own HTML.** No state, parser or second copy of the text is sent. Not taken: a serialized state beside the page.

**An agent needs only the address.** `llms.txt`, a page's `index.md`, the tables and the page's own tools are the same answers. Not taken: a separate agent API with its own content.

**What a visitor downloads is counted and held.** A route over its budget fails the build and says which. Not taken: a report nobody reads.

## What bounds it

The program is heavier than the Web line the system holds for the platform; a long page scrolled in a browser with its program drops frames; a face cut to the pages' characters keeps glyph ids, so a look is opt-in ([status](status.md)).
