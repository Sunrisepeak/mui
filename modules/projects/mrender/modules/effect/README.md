# mrender.effect

A program's own pixel effects, as data and Slang (D-60, D-68; architecture §8). An effect is two files — `<name>.effect.xdef.ts` (a TypeScript data module, D-139, read as the JSON it evaluates to), which names it, says what it does, declares its parameters and how far it reaches outside its layer, and a Slang fragment shader written against the effect template [mrender.vector](../../src/vector) carries — and no C++. The library reads and checks the file (every mistake, where it is, with a suggestion), compiles the shader for the device's format through [mlibs.shader](../../../../gfx/shader), refuses a shader that binds more than the template offers, and registers the effect with the renderer's effects: from then on a layer, or any node's `effect` property, names it like a built-in, and the GPU renderer draws it.

```ts
// scanlines.effect.xdef.ts
import { defineEffect } from "omui/define";

export default defineEffect({
  name: "scanlines",
  doc: "Every period-th row darkened by strength, as on a CRT.",
  reach: 0,                 // logical pixels, or the name of a parameter
  params: [{ name: "strength", default: 0.5, min: 0, max: 1, doc: "how much darker a scanline is" }],
});
```

```slang
// scanlines.slang
import openmui_effect;

[shader("fragment")]
float4 scanlines_fs(EffectPixel px) : SV_Target {
    const int2 p = at(px);
    const uint4 s = source_texel(p);
    return out8(p.y % 2 == 0 ? scaled(s, 1 - param(0)) : s);
}
```

```cpp
mrender::effect::Library fx({.formats = device.caps().formats});
auto loaded = fx.load("fx/scanlines.effect.xdef.json");   // its ref, or every problem (a .ts through Options::data)
// between frames, on the thread that renders:
for (const auto& r : fx.poll()) if (!r.ok()) for (const auto& d : r.problems) log(d.text());
```

**The template** (`shaders/effects/lib/openmui_effect.slang` in mrender.vector, carried in the program as text): the source surface, an auxiliary texture, the parameters (`param(i)`), values the renderer derives (`derived(i)`), the surface's size and the device scale, and the CPU reference's helpers — `source_texel`, `source_bilinear`, `q8`, `scaled`, `ramp`, `hash01` (the 64-bit hash, in pairs of 32-bit words), `lround_exact` — so an effect computes what a CPU reference would. A shader that binds anything else (a buffer, a storage texture) is refused: an effect cannot change pipeline state or reach outside its layer's surface.

**Its JSON.** This library evaluates no TypeScript: it reads `<name>.effect.xdef.json` (what `xdef snapshot` writes), or a `.effect.xdef.ts` through `Options::data`, the host's evaluator (the player gives its own, so an application's effects are written in TypeScript and reloaded as they are saved).

**Reloading.** `poll()` loads again every effect whose file, shader, or any file the shader imports changed, and replaces the registry's entry in place: its ref stays, its generation grows, and the GPU renderer makes the new pipeline on its next frame. A load names its entry point, so mlibs.shader compiles it in one slangc start with every format's run at once: about 170 ms on the Linux CI machine, under the 500 ms M4 asks for (`tests/effect_test.cpp` measures it on every run). A file that no longer loads keeps the effect as it was and reports where it is wrong — slangc's messages become diagnostics with the file, line and column — and is not tried again until it changes again.

**CPU.** A program's effect has a GPU path only; the CPU renderer draws its layer without it and counts it in `effects_skipped` (spec R-3), as it does for an effect it does not know.

Trace category `effect`: a span per load (`effect.load`), a mark per reload (`effect.reload`), the load's milliseconds as a counter (`effect.load_ms`).

## Sub-frame accumulation (motion blur)

`mrender.effect.accumulate` adds the frames drawn at a shutter's sub-instants into one (D-360). Pure animation is a function of time, so the producer (hanim) draws each sub-instant exactly, and this weights and sums them. It is not a velocity buffer: where things turn or change shape, a velocity's straight line is wrong and the sub-frames are not. The arithmetic is integers. A `Shutter`'s weights are whole shares of 2^16 (`box(n)`, or `from(shape)` by largest remainders). Each sub-frame's premultiplied bytes times its weight are summed, and the result is (sum + 2^15) >> 16, so the same frames give the same bytes every run. `Accumulator` is the CPU reference; `GpuAccumulator` records two compute passes over the same sums in a storage buffer (WebGL2 has no compute: `unsupported`, and the CPU serves).

```cpp
mrender::effect::Accumulator blur(width, height, mrender::effect::Shutter::box(8));
for (int i = 0; i < 8; ++i) { draw(sub_instant(i), frame); blur.add(frame); }
blur.resolve(out);

auto device_blur = mrender::effect::GpuAccumulator::create(device, width, height);
device_blur->add(list, sub_frame_texture, shutter.weights[i], i == 0);   // after the pass that drew it
device_blur->resolve(list, target);
```

Evidence (`tests/accumulate_test.cpp`): the same frame N times comes back unchanged; a square moving a pixel a sub-frame gives each column exactly the share of sub-frames that covered it; two runs give the same bytes; the device's result equals the reference byte for byte, twice, on lavapipe (CI's device) and on this machine's RTX 4080.



The optional loader brings filesystem polling, TOML parsing and runtime Slang
compilation. Ordinary vector rendering, text and animation use built-in effects
without any of those runtime dependencies; native hosts opt in to author/load
external effect assets. This is the reason for its separate manifest. Parser
and reload internals remain directories of this package, not separate projects.

The new entry is `mrender.effect`, with C++ API
`mrender::effect`. The same package retains `mrender.effect`
and `omui::effect` as forwards to the one loader implementation. Shader filenames,
asset schemas, registry keys and trace categories are unchanged.
