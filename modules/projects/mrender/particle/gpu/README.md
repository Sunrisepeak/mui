# mrender.particle.gpu

Particles drawn on a device: [mrender.particle](..)'s reference through `mlibs.rhi` alone, one Slang shader (`shaders/particle.slang`), held to the reference's pixels.

| | |
|---|---|
| **What it takes** | The reference's batches and view; the frame's light (`rgba16_float`, what `mrender.mesh.gpu`'s pass of light drew — kept) and how far each surface is (`record_surface` of the same view) |
| **Order** | Batches that all add their light are drawn as they are held, one draw each: added light is the same in any order. Where one is laid `over`, every particle of every batch is put in the reference's order, the farthest first, and drawn in runs of one batch — `add` by adding, `over` premultiplied |
| **On the device** | A particle is an instance as its batch holds it (40 bytes a moment it is known at); where it is at an instant, how many it is laid as along its way and which of them reach a pixel are found there. A batch's particles stay while it is the same source (its `id` and where its particles are) at the same `version`, once the list that gave them was submitted and the pass told so (`Pass::submitted`; not told, they are given again): a frame of forty-eight instants gives half a million of them once |
| **A pixel** | Where its middle is inside the square: the reference's round spot at its place there — or the batch's picture, read at the size the reference reads (each particle's texels a pixel, the same mix between two sizes, straight in the footprint) — and, a grain under 3 pixels across, the reference's laying of it by area (`grain_of`, its square drawn wide enough for every pixel it covers in part) — faded by how near it is along the eye's ray to the surface behind |
| **Pictures** | Put on the device the first time a batch shows them, on the frame's list, by `mrender.mesh.gpu`'s `picture_on` (the one way a picture goes there: each size a level, light times cover and cover) and read through `sampler_of`; kept by address, `forget` lets one go |
| **Held to the reference** | the feature `cts` ([src/cts](src/cts), `mrender.particle.gpu.cts`, contract `mrender.particle.gpu@1`): `particle.room` — what 145 sparks and puffs change in a room against what they change in the reference; `particle.pictured` — rings added and smoke laid over by their pictures, near and far; `particle.grains` — grains from under a pixel to seven across, the same pixels and as much light all told; `particle.going` — grains, rings and smoke that go, the eye too, at instants of a shutter; `particle.kept` — what is given again and what is not; backends declare it (`mrender.rhi.sdl`'s `particle_test`) |
| **Not yet** | The Web backends' runs of the suite |


## Agent surface

The reference's (`pick`, `Drawn`): a device draws what the reference says, and adds `Stats` — particles, draws, those of a picture and the pictures put on the device this frame.
