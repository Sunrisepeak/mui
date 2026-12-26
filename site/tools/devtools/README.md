# site.devtools

The site's tool, `site-devtools`: the repositories' common commands ([mlibs.devtools](../../../tools/devtools)) for this repository — `lint`, `ci plan` and `ci request`, `govern`, `api`, `docs` and the rest — and the page as it ships (`check site`). A packed page is split, profiled and driven by omui's tool ([omui-devtools page](../../../modules/projects/omui/tools/devtools)); the page is driven through omui's page driver (`omui.devtools.browser`, `omui.devtools.cdp`, `omui.devtools.pages`). The system's tool composes the same commands with the rest of the tree's.

## check site

```sh
site-devtools check site [delivery] [path] [--page DIR] [--omui PATH]   # the site's omui build --web unless given
```

The site is held to its `delivery.budget.xdef.json` (a cold visit, frames timed while its design plays; `target/site-perf.json`), then the visitor's path is walked with real clicks (`target/site.json`, pictures in `target/site-pictures/`): the Live Design key, Copy with a pairing code on the clipboard and the circle breathing, the command tab, `omui connect <code>` pairing, the page connected with the agent's name, omui and platform, `omui page describe` and `snapshot`, the bridge stopped, reduced motion. The site's paths are named in its own terms and found in this tree through the repositories' table (`mlibs.devtools.repos`'s `in_tree`).
