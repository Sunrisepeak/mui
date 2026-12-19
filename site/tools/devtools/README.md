# site.devtools

The site's tool, `site-devtools`: the repositories' common commands ([mlibs.devtools](../../../tools/devtools)) for this repository — `lint`, `ci plan` and `ci request`, `govern`, `api`, `docs` and the rest — and the site's own: its page tools (`site`) and the page as it ships (`check site`). Both moved from omui's tool (design 2026-12-17 §5.1); the page is driven through omui's page driver (`omui.devtools.browser`, `omui.devtools.cdp`, `omui.devtools.pages`). The system's tool composes the same commands with the rest of the tree's.

## site

The page tools (moved from `tools/ci/site-split.sh`, `site-profile.mjs` and `drive-page.mjs`, D-206). The site is one page (G5): `omui build --web` packs it.

```sh
site-devtools site split [DIR] [--routes R,…] [--names MAP]   # the program cut in two by what its first screen runs (wasm-split; a profile at each route, default ""); --names: the first half by owner
site-devtools site profile DIR OUT [--route R] [--idle MS]    # an instrumented page's first screen used; the functions that ran written
site-devtools site drive URL OUT.png [SECONDS] [WIDTH] [HEIGHT] [SCRIPT] [--flag SWITCH]… [--click X,Y]
```

`split` gives up with a notice where there is no wasm-split or headless Chromium, and fails instead under `OMUI_REQUIRE_BROWSER=1` (CI).

## check site

```sh
site-devtools check site [delivery] [path] [--page DIR] [--omui PATH]   # the site's omui build --web unless given
```

The site is held to its `delivery.budget.xdef.json` (a cold visit, frames timed while its design plays; `target/site-perf.json`), then the visitor's path is walked with real clicks (`target/site.json`, pictures in `target/site-pictures/`): the Live Design key, Copy with a pairing code on the clipboard and the circle breathing, the command tab, `omui connect <code>` pairing, the page connected with the agent's name, omui and platform, `omui page describe` and `snapshot`, the bridge stopped, reduced motion. The site's paths are named in its own terms and found in this tree through the repositories' table (`mlibs.devtools.repos`'s `in_tree`).
