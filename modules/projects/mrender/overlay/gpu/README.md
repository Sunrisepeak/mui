# mrender.overlay.gpu

The ground's grid on a device, through `mlibs.rhi` alone (OM4's frame floor, D-187): one Slang pass over the scene's picture, by the arithmetic of [mrender.overlay](..)'s `paint_grid`, hidden by the depth the mesh pass wrote.

```cpp
import mrender.overlay.gpu;

auto grid = *mrender::overlay::gpu::GridPass::make(device);
grid.record(list, colour, deep, view, {.origin = {0, 0, 0}}, width, height);   // after the mesh pass, before the picture is shown
```

| | |
|---|---|
| **What it does** | For each pixel: where its ray meets the plane, the distance in pixels to the nearest line of each direction, the fade with the distance from the eye, the depth hiding it (`deep`: `mrender.mesh.gpu`'s `Pass::record_depth`, an `r32_float` picture of the depth as the projection gives it; the rule of `Depth::hides`). A pixel with a line on it is written as the reference works it out — colour × alpha + what was there × (1 − alpha), in the picture's own levels, rounded in the shader — over a copy of the picture the pass takes first (a device's own blend rounds as that device does: a level off in one pixel of five, on lavapipe as on the RTX 4080); the others are not written. A draw of three corners and a copy of the picture |
| **Held to the reference** | `tests/grid_test.cpp` (on a device, lavapipe in CI and the machine's GPU), plain and reversed depth, lines 1.5 and 40 pixels across, near and far: the device covers the same pixels as the reference and writes the same levels but for 5 pixels of 17,366 off by one level (a rounding) and, where a line's depth edge falls, one in 39,102 off by more; the mean difference 0.0001 levels (it was 0.164 when the device blended). Nothing under a nearer surface is touched |
| **Why a package of its own** | Its build program compiles a shader, and a build program's imports are not conditional on a feature (D-99; as `mrender.mesh.gpu`) |

## Agent surface

| | |
|---|---|
| State and addresses | The grid's node is `mrender.overlay`'s `grid_node`; this pass only draws what it describes |
| Observation | A picture: read back as any colour target is |
| Control | None of its own: the viewport (`omui.ui.viewport`) decides whether the grid shows |
| Time | A pure function of the view, the grid and the depth picture |
