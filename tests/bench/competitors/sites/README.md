# Sites of documents, side by side

The same minimal documents built by oweb, VitePress, Astro Starlight and mdBook at their pins, and each route visited cold in headless Chromium on Lighthouse's mobile profile.

```sh
showcase-devtools bench sites
showcase-devtools bench sites --no-install --scale 1000 --ledger
```

| Directory | What |
|---|---|
| `vitepress/`, `starlight/`, `mdbook/` | each side's configuration |
| [sites.bench.xdef.json](sites.bench.xdef.json) | routes, pins, the visit's conditions |

Chromium and one connection profile only. What is measured, the numbers and what they do not say are in [the document](../../../../showcase/docs/benchmarks/sites.md).
