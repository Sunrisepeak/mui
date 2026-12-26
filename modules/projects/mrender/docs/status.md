# mrender's status

## Labels

Each package's manifest says its label (`maturity`); lint `maturity` holds a stable package to stable dependencies. Stable: kept source-compatible within 0.1.x. Preview: complete within its stated scope, its interface may change. Experimental: ships with its target and gap written.

| Capability | Label | Packages | Evidence |
|---|---|---|---|
| 2D: raster, vector, text, effects, frames, the render graph, device backends | stable | `mrender.raster`, `mrender.vector`, `mrender.text`, `mrender.effect`, `mrender.frame`, `mrender.graph`, `mrender.rhi.*` | [raster_test](../tests/raster/raster_test.cpp), [the conformance suite](../modules/cts) |
| 3D core: scenes, the mesh pass (metal-roughness, shadows, environment, fog, glow, temporal antialiasing), glTF core, particles, sprites | preview | `mrender.scene`, `mrender.mesh`, `mrender.mesh.gpu`, `mrender.asset`, `mrender.particle`, `mrender.tool` | [mesh_test](../modules/mesh/tests/mesh_test.cpp), [the mesh pass on WebGPU](../modules/mesh/gpu/cts/tests/mesh_webgpu_test.cpp) |
| Transmission and volume, the rest of clearcoat, sheen and anisotropy on devices, files' own lights, morph targets | experimental (inside the preview packages, not claimed) | — | the platform table |

## Platforms

Each capability on each platform is real, software, unverified or unsupported; the system's platform table is the site's [platforms page](https://github.com/meng-engine/site/blob/HEAD/docs/en/platforms.md). Unverified for mrender: the Direct3D 12 backend (Windows reaches the device through Vulkan) and 2D on a device in a real browser on a real GPU.

## Known limitations

- **Materials beyond metal-roughness on devices** (foundation): transmission, volume, sheen and the rest are experimental, not claimed.
- **Direct3D 12** (foundation): implemented to the contract, unverified; Windows reaches the device through Vulkan.
- **2D on a device in the browser** (foundation): implemented to the contract, unverified on a real GPU.
- **Rays on a device** (part): a ray meets a surface cut out by a picture as if it were whole, and a lamp with a size casts hard shadows where a device reads no storage buffers.
- **Importer** (part): animations and skins are read as numbers and not played; some material extensions are notes only.
- **A glyph's mask** (part): placed a quarter pixel off where its fraction is in [7/8, 1).

## Planned

With hanim's representations: strokes trimmed by arc length (a start, an end and an offset that animate) as a drawing capability of the vector renderer, CPU and GPU alike; glyph outlines handed to hanim's glyph adapter as `mlibs.geom` paths.
