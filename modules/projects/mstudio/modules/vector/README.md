# mstudio.vector

The vector operations of Meng Studio's workbench (the plan's ED9): the subject `vector`, whose operations
([vector.ops.xdef.ts](vector.ops.xdef.ts), listed in [src/catalog](src/catalog/vector.ops.md)) compute shapes' outlines
as SVG path data. It holds no state and writes nothing. The vector tools ([the plugin `vector.tools`](../plugins/vector))
write what it answers through a domain's property of type `path` (meng.agent.design@1), so the domain records each
change and takes it back.

```text
{"op":"vector.shape","shape":"star","at":[50,50],"radius":40,"inner":16,"points":5}   → {"d":"M50 10 L…","anchors":10}
{"op":"vector.insert","d":"M0 0 C10 0 20 10 20 20","segment":0,"t":0.5}               → the same curve, three anchors
{"op":"vector.combine","d":"M0 0 L20 0 …","with":"M10 10 …","how":"unite"}           → one outline, curves kept
```

| Operation | Over |
|---|---|
| `vector.anchors` | mlibs.geom's `anchors`, `segments`: each anchor's place, handles and kind (corner, smooth, symmetric) |
| `vector.shape`, `vector.pen` | `rectangle_path`, `ellipse_path`, `polygon_path`, `star_path`; `pen` (clicks and drags) |
| `vector.move`, `vector.handle`, `vector.insert`, `vector.remove`, `vector.kind` | `move_anchor`, `move_handle` (mirrored or not), `insert_anchor` (de Casteljau: the curve unchanged), `remove_anchor`, `set_anchor_kind` |
| `vector.transform` | each point scaled and turned about a point, then moved |
| `vector.combine` | the feature `outline`'s `combine_curves`: unite, subtract, intersect or exclude under either rule, each piece of the result cut from the original curve it came from |
| `vector.offset` | the feature `outline`'s `offset`: miter, round, bevel or square joins; closed outlines, bands, open lines' ends |

Combined and offset outlines start each contour at its top-left anchor (`top_left_starts`).

**Why a package of its own (D-99).** Clipper2 (mlibs.geom's feature `outline`) is a dependency the core (`mstudio`) and
the editors do not take; the workbench (`mstudio open`) enables it as a built-in service, `mstudio.vector`.

**Evidence.** [tests/vector_test.cpp](tests/vector_test.cpp): shapes and a pen path; anchors read, one put on a curve
(the split points exact), made a corner, a handle turned symmetric; two squares united (8 anchors) and subtracted (an L
of 6); a circle and a square united with the circle's curves kept; a mitred offset; a transform; every refusal with
what to give; the agent contract. mlibs.geom's `tests/edit_test.cpp` holds the editing itself.

## Agent surface

The subject `vector` (`mstudio.vector@1`): eleven read operations, each a function of what it is given, and two tasks
(`edit-a-path`, `combine-two-shapes`); refusals name what to give.
