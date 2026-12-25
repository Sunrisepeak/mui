# mrender.effect

A program's own pixel effects, as data (`*.effect.xdef.ts`) and a Slang fragment shader, loaded and reloaded while the program runs; and sub-frame accumulation for motion blur.

```cpp
mrender::effect::Library fx({.formats = device.caps().formats});
auto loaded = fx.load("fx/scanlines.effect.xdef.json");   // its ref, or every problem
for (const auto& r : fx.poll()) if (!r.ok()) for (const auto& d : r.problems) log(d.text());
```

## What it offers

| | |
|---|---|
| `Library` | loads, checks and compiles an effect, registers it beside the built-ins, reloads it when its files change |
| `Accumulator`, `GpuAccumulator` | the frames drawn at a shutter's instants added with integer weights; CPU reference and device path |

## Edges

- A program's effect has a device path only; the CPU renderer counts it in `effects_skipped`.
- A shader that binds more than the template offers is refused.
- This package evaluates no TypeScript: it reads the JSON snapshot, or a `.ts` through `Options::data`.
- A file that no longer loads keeps the effect as it was.
- The loader brings file polling and runtime Slang compilation, so it is a package of its own.

## Agent surface

The command `mrender` checks and previews an effect (`effect.check`, `effect.preview`); a mistake is reported at its file, line and column.

In depth: [docs/effects.md](../../docs/effects.md). Tests: `mcpp test -p mrender.effect`.
