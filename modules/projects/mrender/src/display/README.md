# mrender.display

The display list of contract ⑤ (module `mrender.display`, spec §7): what a frame draws — paths, paints and gradients, strokes, clips, transforms, layers with blend modes and effect parameters, track mattes, glyph runs, images, external textures, node and part markers — as plain data whose variable parts live in the list's arena, so a frame's list of the same shape as the last allocates nothing, and two lists compare and hash.

**Taken alone**: a renderer reads a list; what writes one, or reads it without pixels, needs only the types. [mrender.vector](../vector) (the CPU and GPU renderers) re-exports it, so `import mrender.vector;` has the types too; [mrender.cells](../../modules/cells) (a terminal's character cells) takes the package `mrender` with `default-features = false`: the list and the rasteriser, no device, render graph, shader or shaper (terminal design §9, step 3).

## Agent surface

The list is data a renderer turns into a frame; an agent reaches it through the frame's owner ([mrender.frame](../../modules/frame)'s capture and provenance, the hosts' `ui.*` operations), not here.
A track matte (`push_matte`, `matte_content`, `pop_matte`: content through another drawing's alpha or luminance, either inverted) draws its content's pixels only: `frame.at` answers the content's node, never the matte's.
