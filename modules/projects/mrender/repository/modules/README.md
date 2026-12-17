# modules

mrender's library packages, a directory each; the directory is the package name's last segments (`mrender.mesh.gpu` is `mesh/gpu`). One row a package with its label: [docs/packages.md](../docs/packages.md).

| Directory | Package |
|---|---|
| [display](display) | `mrender.display`: the display list as plain data |
| [raster](raster) | `mrender.raster`: the deterministic CPU rasteriser |
| [vector](vector) | `mrender.vector`: 2D, the display list's CPU reference and GPU renderer |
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
