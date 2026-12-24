# mlibs.shader

Slang shaders to what an [mlibs.rhi](../rhi) device takes (architecture §8.3, D-34). Every entry point of a `.slang` file is compiled by slangc to each format a target's backends take, its resources are checked against rhi's binding convention, and the result is written as a C++ module partition of `rhi::ShaderDesc` constants. The same compile works in memory, which is how a shader edited while a program runs is compiled again.

```sh
omui-shader shaders/quad.slang --out gen/quad_shaders.cppm \
    --module acme.render --partition quad_shaders --namespace acme::render::shaders::quad \
    --target-os windows --host-os windows        # SPIR-V and DXBC
```

```cpp
import acme.render;   // exports :quad_shaders
auto p = device.create(GraphicsPipelineDesc{.vertex = &acme::render::shaders::quad::quad_vs,
                                            .fragment = &acme::render::shaders::quad::quad_fs, …});
```

- **Formats per target** (`formats_for`): SPIR-V for Vulkan, MSL on Apple, DXBC for D3D12 when the host is Windows (its `d3dcompiler` compiles it), and on the Web (`emscripten`) WGSL for WebGPU and ESSL (GLSL ES 3.00) for WebGL2. `--formats` names others (`dxil` with DXC present).
- **The binding convention** (SDL_GPU's), written `[[vk::binding(index, set)]]` with the matching `register(…, space<set>)`:

  | stage | read-only resources | read-write resources | constant buffers |
  |---|---|---|---|
  | vertex | set 0 | — | set 1 |
  | fragment | set 2 | — | set 3 |
  | compute | set 0 | set 1 | set 2 |

  Read-only resources are sampled textures (`Sampler2D`, a texture with its sampler), then storage textures, then storage buffers. Read-write ones are storage textures, then storage buffers. Each kind takes the indices right after the kind before it, from 0, so index *i* of a stage's samplers is rhi's slot *i*.
- **What each entry point uses** is read from its own SPIR-V, since Slang's reflection lists every global for every entry point. A binding off the convention is refused with where it should be, as the author writes it:

  ```
  wrong_set.slang (fragment, the fragment entry point `paint`): `image` is a sampled texture at set 0, binding 0;
  as the stage's read-only resources it should be [[vk::binding(0, 2)]] … register(t0, space2) : register(s0, space2)
  ```

  A Vulkan binding and an HLSL register that disagree are refused the same way. So are separate `SamplerState`s, resource arrays, loose global uniforms, and an entry point named `main` (Metal reserves it).
- **MSL is bound as SDL_GPU binds Metal.** Slang numbers an entry point's `[[buffer]]`, `[[texture]]` and `[[sampler]]` by the HLSL register alone, dropping the space, so a compute shader's `t0`, `u0` and `b0` would all be `buffer(0)`. The MSL written instead holds, per stage, `[[buffer]]` the uniform buffers, then the read-only storage buffers, then (compute) the read-write ones; `[[texture]]` the sampled textures, then the read-only storage textures, then (compute) the read-write ones; each `[[sampler]]` beside its sampled texture. A `metallib` compiled by Slang directly is not rebound; Apple targets compile to MSL.
- **WGSL is bound as [rhi.webgpu](../../projects/mrender/modules/rhi/webgpu) binds it.** Slang splits a `Sampler2D` into a texture at its Vulkan binding and a sampler at the next one, so two of them overlap; the WGSL written instead holds, in a stage's read-only group, sampled texture *i* at binding 2*i* and its sampler at 2*i* + 1, then the storage textures and buffers. A read-write storage texture says its format (`[format("rgba8")]`: WGSL declares it, and WebGPU binds only a texture of it) — one without is refused with the attribute to write — and one the entry only writes is declared write-only. What Slang writes that is not WGSL is mended: HLSL's `precise` before a variable, and `@interpolate` on the members of a struct that is no stage's input or output. `omui-devtools check browser` compiles every WGSL entry point a Web build wrote in Chromium.
- **ESSL is GLSL ES 3.00 as [rhi.webgl](../../projects/mrender/modules/rhi/webgl) reads it**, from Slang's Vulkan GLSL (Q-21: no SPIRV-Cross). ES 3.00 binds nothing by number, so what is bound is named for rhi's slot (`omui_fs_sampler0`, the block `omui_vs_uniform0`), and its stages meet by name, so the varying at location *n* is `omui_v<n>`. Vulkan's draw parameters become `gl_VertexID` and `gl_InstanceID` with a uniform `omui_base` the backend sets; `precise` goes, and a name of the program's that GLSL reserves (Slang's `gl_0` for a variable `gl`) is renamed. The vertex stage ends by mapping rhi's clip space to GL's (y flipped, so rows are top-down in WebGL too; depth from 0–1 to −1–1). A compute entry point, or one that uses storage, has no ESSL (ES 3.00 has neither). The tests validate what they write with glslang where it is found (`OMUI_GLSLANG`); `omui-devtools check browser` compiles and links every ESSL entry point a Web build wrote in Chromium.
- **What a program carries is compact** (`compact`, `Options::compact`; omui-shader always). WGSL and ESSL are text, in the program a byte a character: the indentation, the line ends, the comments and the spaces between tokens that are two tokens without them are taken out — a space stays between two words or numbers and between two operator characters (`a - -b`), a `#` line stays a line — so a device compiles the same tokens in the same order. The ESSL header says a sampler kind's precision only where the shader has that kind, and not that matrices are columns first (GLSL ES's default). Measured on the least page that shows three dimensions (`tests/size/yard`, 2026-11-14): the Wasm's data went from 282,319 B to 239,380 B (the text of its fifty shaders 30% smaller), under its budget of 240,000 again by 620 B. An error a page's compiler reports names a place in one long line; `Options::compact = false` gives the text as Slang wrote it. The program's own names are short as well (`short_names`, before `compact`): Slang ends every name it writes for something of the program's with `_` and a number (`toward_eye_0`, `Lamp_std140_0`, a temporary `_S25`), and nothing a device or a backend finds a shader by is written so — an entry point keeps its name, and what ESSL binds by name is `omui_…` (the uniforms, the samplers, the varyings) — so each such name becomes one of one or two characters, the same wherever it stands, the most used the shortest, none a word the text already has or a language keeps; numbers, directives and all other words are untouched. The same page then: data 239,958 B → 205,957 B, shipped 663,924 B → 629,923 B (2026-11-14), and the data's budget brought down from 240,000 B to 227,000 B. Not done: Slang's struct beside a uniform block that says the same.
- **The output is deterministic** for the same program, and the depfile names every file the shader read.
- **slangc is mcpp's to provision** (`[xlings.workspace] "xim:slang"`). The build program writes its path into the library as `provisioned_slangc`, so a build or a test needs nothing on `PATH`. `OMUI_SLANGC` overrides it.
- **Compiled in the process when it can be** (`Options::in_process`, on by default): Slang's library beside that slangc (`libslang-compiler`) is loaded once and given slangc's own arguments, its sessions kept. Most of a slangc run is starting the program and loading Slang's core module (130 of 160 ms on a desktop, about three times that on a CI Mac), so a warm compile of SPIR-V and MSL takes about 20 ms and a reloaded effect about 50. The files written, the reflection, the dependencies and the diagnostics are slangc's (a test compiles both ways and compares). Without the library, or with `OMUI_SLANGC_PROCESS=1`, slangc runs.

The tests (`tests/shader_test.cpp`) compile real shaders with the provisioned slangc: a quad's vertex and fragment shaders in SPIR-V and MSL, a compute blur, WGSL's bindings, write-only storage and mended output, ESSL's names, draw parameters, clip space and omissions, every kind of refusal, the emitted C++, and the formats per target.

## Inside

- [rules](rules) (`mlibs.shader.rules`): the build rule that compiles a package's `shaders/*.slang` at build time.