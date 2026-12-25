# The design of site

## The problem

The system's claims are that one semantic tree drives pixels, agents and tests, that an application is its own designer, and that an agent with no background finds what it can do. A site that only describes them proves nothing. The site is a page that does these things, and the documents that say how.

## The model

```
   src/main.ts ──► omui player ──► one semantic tree ──► pixels (window, Web)
       ▲                                  │       └────► the first screen as a document
       │ page.state: rest · design · waiting · connected
       │ design.*  after `omui connect` ◄─┘ agent endpoint
   data/design: the history (a replay) and the show; src/design: the start and the sound
   docs/{en,zh}: the user documents, one tree in two languages (oweb)
```

## The contracts

| Contract | What it says | Where it lives |
|---|---|---|
| The page is its source | `src/main.ts` is the one source; a change is a design step, not an edit the history cannot show | [AGENTS.md](../AGENTS.md) |
| States are verbs | `page.state` sets one of four states; each says something different in the tree, and returning to rest gives the first picture | `tests/page_test.cpp` |
| Pictures are drawn by tests | `media/` is written from the tests' pictures, never by hand | `omui-devtools media site` |
| The history replays | each step of the design is the real page as it was; a test designs it through the designer's verbs | `tests/design_test.cpp` |
| Delivery is budgeted | a cold visit's bytes, first paint, first frame and frame times are bounds that only tighten | [delivery.budget.xdef.json](../delivery.budget.xdef.json) |
| Two languages, one tree | every guide block is a region of a file that runs, or a command; headings match | lint `docs-code` |

## Decisions

1. **The page is an application, not a document.** It runs in the same player as any omui application, so it shows what a user gets. Not taken: a static page that imitates the framework. The first screen is still a document before the program runs.
2. **The logo's circle is the course.** The design's history lies along the mark's own stroke, the Live Design key is under it, and its four states are one picture. Not taken: a separate timeline widget. The brand stays a plain circle around `mui`, and the mascot Mui's head in the same circle: no ellipse, no ears.
3. **A visitor's agent designs the page in their browser.** The designer ships with the page and starts only when the link pairs. Not taken: a server that receives edits. A reload shows the page as it ships.
4. **Motion is the framework's.** The page asks for a state and hanim presents it; unseen, the page asks for no frame.
5. **A gap goes to the owner.** What the page needs and the framework lacks is made in omui, oweb, hanim or mlibs, not in the page.

## What bounds it

- The page is two-dimensional and links nothing of `mrender.mesh` or `mrender.scene`.
- Its size is bounded by the program the player needs; the budget's line is near (see [status.md](status.md)).
- A visitor's agent needs omui on the visitor's machine to link.
