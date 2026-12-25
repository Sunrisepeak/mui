# gongfu.present2d

What a gongfu match looks like in 2D, drawn into omui's display list. A pure function of the match's state and the kept events, so a rollback redraws the same bytes.

```cpp
gongfu::present2d::Effects effects;
match.tick(p1, p2);
effects.record(match);                       // the frame's hits, blocks, throws, KOs
omui::render::DisplayList frame;
gongfu::present2d::draw(match, left_look, right_look, effects, scene, frame);
// after a rollback to `f`: match.restore(saved); effects.rewind(f + 1); and play forward again
```

- **Looks** are files (`*.look.gongfu.toml`): palettes, a skeleton with vector parts, clips keyed by frame, impacts.
- **Camera**: both fighters in view, zooming as they part and following a jump.
- **Impacts and cinematics**: shake, punch in, flashes, sparks, and a level 3's scripted sequence where the bodies really meet.
- **Overlays** line up through `view_camera` and `on_picture`.

After the first frame a `Painter` allocates nothing.

## Edges

2D only; it draws and never changes the match. A look with problems is not used: they are all listed, at line and column.

Detail: [present2d](../../docs/present2d.md). Tests: `mcpp test -p gongfu.present2d` pins pictures.
