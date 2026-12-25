# A program's own effects

Package [mrender.effect](../modules/effect): pixel effects as data and Slang, with no C++.

## An effect

Two files. `<name>.effect.xdef.ts` names it, says what it does, declares its parameters and how far it reaches outside its layer. A Slang fragment shader is written against the template that the renderer carries.

```ts
import { defineEffect } from "omui/define";

export default defineEffect({
  name: "scanlines",
  doc: "Every period-th row darkened by strength, as on a CRT.",
  reach: 0,                 // logical pixels, or the name of a parameter
  params: [{ name: "strength", default: 0.5, min: 0, max: 1, doc: "how much darker a scanline is" }],
});
```

```slang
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
auto loaded = fx.load("fx/scanlines.effect.xdef.json");   // its ref, or every problem
for (const auto& r : fx.poll()) if (!r.ok()) for (const auto& d : r.problems) log(d.text());
```

The loader reads the JSON snapshot; a `.ts` file goes through the host's evaluator (`Options::data`). It checks the file (each mistake with its place and a suggestion), compiles the shader for the device's formats through `mlibs.shader` and registers the effect: a layer or a node's `effect` property then names it like a built-in.

## The template

`shaders/effects/lib/openmui_effect.slang`: the source surface, an auxiliary texture, the parameters (`param(i)`), values the renderer derives (`derived(i)`), the surface's size and device scale, and helpers that match the CPU's arithmetic (`source_texel`, `source_bilinear`, `q8`, `scaled`, `ramp`, `hash01`, `lround_exact`). A shader that binds anything else is refused: an effect cannot change pipeline state or reach outside its layer's surface.

## Reloading

`poll()` reloads an effect whose file, shader or imported file changed. Its ref stays, its generation grows, and the GPU renderer makes the new pipeline on its next frame. A file that no longer loads keeps the effect as it was and reports where it is wrong. Trace category `effect`: `effect.load`, `effect.reload`, `effect.load_ms`.

## CPU

A program's effect has a device path only. The CPU renderer draws the layer without it and counts it in `effects_skipped`.

## Sub-frame accumulation

`mrender.effect.accumulate` adds the frames drawn at a shutter's instants, for motion blur. Animation is a function of time, so each instant is drawn exactly; a velocity buffer is wrong where things turn or change shape. The arithmetic is integers: a `Shutter`'s weights are shares of 2^16, and each premultiplied byte is (sum + 2^15) >> 16.

```cpp
mrender::effect::Accumulator blur(width, height, mrender::effect::Shutter::box(8));
for (int i = 0; i < 8; ++i) { draw(sub_instant(i), frame); blur.add(frame); }
blur.resolve(out);

auto device_blur = mrender::effect::GpuAccumulator::create(device, width, height);
device_blur->add(list, sub_frame_texture, shutter.weights[i], i == 0);   // after the pass that drew it
device_blur->resolve(list, target);
```

`Accumulator` is the CPU reference. `GpuAccumulator` records two compute passes; without compute (WebGL2) it is `unsupported`. The device's bytes are the reference's ([accumulate_test](../modules/effect/tests/accumulate_test.cpp)).
