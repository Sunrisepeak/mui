# meng.cellular.present

A cellular field on screen as one mrender image, a pixel a cell, drawn by one command however large the field. The renderer knows no cells and the rules know no drawing: this is the adapter between them.

```cpp
import meng.cellular.present;
namespace ca = meng::cellular;

auto view = ca::FieldPresenter::make(store, shape, channels, palette);   // the image is in the store
program.step(shape, cells, next, {.changed_tiles = mask});               // the step says which tiles changed
view->present(next, mask);                                               // or present(next): found by comparison
view->draw(list, {x, y, width, height});
```

- **Colour**: a palette (the first swatch whose tests a cell passes) or a shade that computes each cell's colour from its row, grain and tints; tints that emit give a second image of light, drawn blurred and added. [meng.matter](../../matter)'s `Look::shade()` is such a shade.
- **Only what changed**: changed tiles are recoloured, uploaded and redrawn; the incremental CPU frame equals the full one byte for byte.
- **Immutable while drawn**: two surfaces take turns; a held snapshot is left as it is. `release()` removes the image from the store.
- **On a device**: `meng.cellular.rhi`'s `Painter` writes the same pixels into a texture drawn as one external texture.
- **Ladders** (feature `world`): `WorldPicture` lowers light and scenery under a `Governor` when frames cost too much; what the world is does not change.

More, with pictures: [cellular](../../../../docs/cellular.md).

## Edges

It draws, it does not simulate. A painter refuses a field of another device, the wrong channels or a wrong texture, appending nothing.

Tests: `mcpp test -p meng.cellular.present` (every pixel its cell's colour, damage tracking, shade and glow, refusals; the `field` subject's contract suite).
