# meng/kernel

The engine kernels below the interface: what the game layer, hanim and omui may all use. A package here depends on `mlibs`, on [mrender](../../../mrender) where it draws or runs on a device, and on its neighbours here; never on [the game layer](../game) or omui.

| Kernel | Layer | |
|---|---|---|
| [dynamics](dynamics) | base | Rigid bodies in 2D and 3D, materials, bodies as agents' subjects |
| [matter](matter) | base | Materials as rows of properties and laws that read properties; its suite ([cts](matter/cts)) and the material lab ([lab](matter/lab), gfx) |
| [cellular](cellular) | base (device parts gfx) | Integer rules over dense fields, matter and bodies of cells on them, [on screen](cellular/present) and [on a device](cellular/rhi) |
| [particles](particles) | base | Things that fly in 3D as a carrier of matter |
| [field](field) | base | The air and its wind as a carrier of matter |
| [audio](audio) | media | Sounds and music mixed with nothing allocated; a [device](audio/device) and [timeline](audio/timeline) automation |
| [video](video) | media | Frames and a sound track on exact counts; [webm](video/webm) and the [tool](video/tool) |

For lint, two projects live here (`project-dag`): the simulation kernels (dynamics, cellular, matter, particles, field), which hanim may use, and the media kernels (audio, video), which may use hanim. Each kernel gives agents its state, observation, operations, time, causes and authority from its data model on: see its README's "Agent surface".
