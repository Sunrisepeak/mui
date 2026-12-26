# site

The system's site: one page designed live by an agent, and the documents behind it.

![The page connected: the logo's circle closed and holding Mui's head, the visitor's agent and its omui beside it](media/state-connected.png)

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| A page designed live by an agent in TypeScript; its history is a replay the page plays in place, each step the real page as it was | preview | [design_test](tests/design_test.cpp), [main.replay.xdef.json](data/design/main.replay.xdef.json) |
| The visitor's own agent links to the page and redesigns it in their browser; nothing goes to a server | preview | [page_test](tests/page_test.cpp), [visitor-agent.json](tests/visitor-agent.json) |
| The logo's circle is the design's course: one picture in four states, returning to rest the first again | preview | [page_test](tests/page_test.cpp), [the page](src/README.md) |
| Delivery held to a budget on a cold visit; the first screen is a document before the program runs | preview | [delivery.budget.xdef.json](delivery.budget.xdef.json), [build.mcpp](build.mcpp) |

## Start

```sh
omui dev                  # design it
mcpp run                  # the page in a window
omui build --web          # the page as a static site
```

## Layout

| Directory | What it holds |
|---|---|
| [src](src), [media](media), [tests](tests) | the page (`main.ts`), its design's start and sound (`design/`), its states' pictures, its headless tests |
| [assets/brand](assets/brand), [data/design](data/design), [tools](tools) | the logo and Mui; the design's replay and show; `site-devtools` |
| [docs](docs), [en](../docs/en), [zh](../docs/zh) | [the site's documents](docs/README.md) and the user documentation |

## Agent surface

The page serves omui's endpoint: `page.state`, the semantic tree, captures; after `omui connect <code>`, the designer's `design.*` verbs in that visitor's browser.

## Status

Preview. Platforms: the Web and the desktop window. More in [docs/status.md](docs/status.md).

### Known limitations

- **Size before the first frame** (foundation): 1,095,935 B, within its budget of 1,099,000 B; first frame 800 ms (red 148).
- **The show's sound in a browser** (foundation): up to 40.0 ms from the show against a frame, 16.7 ms (red 181).
- **The check of the breathing circle** (application): fails on CI's software frames, 27 of 27 pass locally (red 180).

## In the system

A product above [mlibs](https://github.com/meng-engine/mlibs), [magent](https://github.com/meng-engine/magent), [mrender](https://github.com/meng-engine/mrender), [hanim](https://github.com/Sunrisepeak/hanim), [omui](https://github.com/meng-engine/omui), [oweb](https://github.com/meng-engine/oweb), [meng](https://github.com/meng-engine/meng) and [mstudio](https://github.com/meng-engine/mstudio); nothing depends on it. Apache-2.0 (`LICENSE`).
