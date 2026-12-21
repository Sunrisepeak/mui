# mrender.overlay.gpu

The ground's grid on a device, through `mlibs.rhi` alone (OM4's frame floor, D-187): one Slang pass over the scene's picture, by the arithmetic of [mrender.overlay](..)'s `paint_grid`, hidden by the depth the mesh pass wrote.

```cpp
import mrender.overlay.gpu;

auto grid = *mrender::overlay::gpu::GridPass::make(device);
grid.record(list, colour, deep, view, {.origin = {0, 0, 0}}, width, height);   // after the mesh pass, before the picture is shown
```

| | |
|---|---|
| **What it does** | For each pixel: where its ray meets the plane, the distance in pixels to the nearest line of each direction, the fade with the distance from the eye, the depth hiding it (`deep`: `mrender.mesh.gpu`'s `Pass::record_depth`, an `r32_float` picture of the depth as the projection gives it; the rule of `Depth::hides`), drawn premultiplied over the picture. A draw of three corners |
| **Held to the reference** | `tests/grid_test.cpp` (on a device, lavapipe in CI): the same picture laid over by both, plain and reversed depth — 0 pixels further than 1 level apart, nothing under a nearer surface touched; on lavapipe 17,597 pixels covered against the reference's 17,366 of 64,000 (the device's blend rounds as the device does) |
| **Why a package of its own** | Its build program compiles a shader, and a build program's imports are not conditional on a feature (D-99; as `mrender.mesh.gpu`) |

## Agent surface

| | |
|---|---|
| State and addresses | The grid's node is `mrender.overlay`'s `grid_node`; this pass only draws what it describes |
| Observation | A picture: read back as any colour target is |
| Control | None of its own: the viewport (`omui.ui.viewport`) decides whether the grid shows |
| Time | A pure function of the view, the grid and the depth picture |
