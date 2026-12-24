# modules

mrender's packages beside its root package `mrender` ([src/](../src): the display list, the CPU rasteriser and the vector renderer), a directory each; the directory is the package name's last segments (`mrender.mesh.gpu` is `mesh/gpu`). One row a package with its label: [docs/packages.md](../docs/packages.md).

| Directory | Package |
|---|---|
| [text](text) | `mrender.text`: glyphs rasterised and cached, paragraphs painted |
| [effect](effect) | `mrender.effect`: a program's own pixel effects |
| [graph](graph) | `mrender.graph`: the render graph and the texture pool |
| [frame](frame) | `mrender.frame`: layers composed, captured, a pixel traced to what drew it |
| [cells](cells) | `mrender.cells`: a display list as a terminal's character cells |
| [scene](scene) | `mrender.scene`: what there is to draw in 3D and what a view sees |
| [mesh](mesh) | `mrender.mesh`, its device pass `mesh/gpu` and that pass's suite |
| [particle](particle) | `mrender.particle` and its device pass `particle/gpu` |
| [asset](asset) | `mrender.asset`: glTF 2.0 brought in |
| [rhi](rhi) | `mrender.rhi.sdl`, `.webgpu`, `.webgl`: the backends of `mlibs.rhi` |
| [cts](cts) | `mrender.cts`: the render contract's conformance suite |
| [film](film) | `mrender.film`: a picture made of light, exposed at a shutter's instants and developed |
| [overlay](overlay) | `mrender.overlay`: what a viewport draws over a scene, and its device pass `overlay/gpu` |
