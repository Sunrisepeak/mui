# site

The system's site: one page designed live by an agent, and the documents behind it.

![The page connected: the logo's circle closed and holding Mui's head, the visitor's agent and its omui beside it](media/state-connected.png)

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| A page designed live by an agent in TypeScript, its design history a replay the page plays in place, each step the real page as it was | preview | [design_test](tests/design_test.cpp), [main.replay.xdef.json](design/main.replay.xdef.json) |
| The visitor's own agent links to the page and redesigns it in their browser; nothing goes to a server and a reload shows the page as it ships | preview | [page_test](tests/page_test.cpp), [visitor-agent.json](tests/visitor-agent.json) |
| The logo's circle is the design's course: one picture in four states (at rest, Live Design, waiting, connected), each a different picture, returning to rest the first again | preview | [page_test](tests/page_test.cpp), [the page](app/README.md) |
| Delivery held to a budget on a cold visit (bytes before the first frame, in all, first paint); the page's first screen is a document before the program runs | preview | [delivery.budget.xdef.json](delivery.budget.xdef.json), [build.mcpp](build.mcpp) |
| The documents are pages of one tree (oweb's), in English and Chinese with matched headings (lint `docs-code`) | preview | [docs/en](../docs/en), [docs/zh](../docs/zh) |

## Start

The page is TypeScript run by the player, like any omui application:

```sh
omui dev                  # design it (Meng Studio's development player)
mcpp run                  # the page in a window
omui build --web          # the page on the Web, as a static site
```

The page's source is [app/main.ts](app/main.ts); an agent drives it through the protocol:

```sh
omui-player --manifest site --serve --size 1280x800 --agent-name site
omui agent invoke site page.state '{"state":"waiting"}'
omui agent capture site --out waiting.png
```

## Agent surface

The page serves omui's agent endpoint: `page.state` (its four states), the semantic tree, captures of any region, and, once a visitor's agent has linked (`omui connect <code>`), the designer's `design.*` verbs (`omui page design.sources`, `design.edit`) in that visitor's browser. What each state says is read from the tree; the designer ships with the page (`designer.release` in [omui.config.ts](omui.config.ts)) and starts only when the link pairs.

## Packages

One package, the root: `site` (the page, its tests, its brand and its design history). The documents are `docs/`; [tools](tools) holds `site-devtools`.

| Directory | What it is |
|---|---|
| [app](app) | The page's TypeScript and its description |
| [brand](brand) | The logo's marks and Mui's sprite |
| [design](design) | The design's start, its history as a replay, the show's direction, timeline and sound |
| [media](media) | The four states' pictures, written by `omui-devtools media site` |
| [tests](tests) | The page, its design and its show, headless |
| [docs](../docs) | The documents: guide, reference, closure and platforms pages, in `en` and `zh` |
| [tools](tools) | `site-devtools`: the repositories' common commands for this repository |

## Status

Preview. Platforms: the Web (published by Pages) and the desktop window. The page's detail, its states and its decisions: [app/README.md](app/README.md).

### Known limitations

- **Size before the first frame** (foundation): 1,190,677 B against the budget's 1.2 MB and D-247's 1.1 MB; first frame 793 ms (red 148).
- **The show's sound in a browser** (foundation): up to 40.0 ms from the show against a frame, 16.7 ms (red 181).
- **Pages' check of the breathing circle** (application): fails on CI's software frames, 27 of 27 pass locally (red 180).

## In the system

Layer 5, a product: depends on [mlibs](https://github.com/meng-engine/mlibs), [mrender](https://github.com/meng-engine/mrender), [hanim](https://github.com/Sunrisepeak/hanim), [omui](https://github.com/meng-engine/omui), [oweb](https://github.com/meng-engine/oweb) (the documents), [meng](https://github.com/meng-engine/meng) and [mstudio](https://github.com/meng-engine/mstudio) (the designer the page ships); nothing depends on it. It draws in two dimensions and links nothing of three. The train: [mui](https://github.com/Sunrisepeak/mui).

## Licence

Apache-2.0 (`LICENSE`).
