# mlibs.svg

Static SVG as data. `read` turns a document's text into a model. You get its elements in document order, each with its attributes as written (every one kept, `xlink:href` and `href` alike) and its own transform. You also get the root's viewport and viewBox fitted as `preserveAspectRatio` says, lengths in every unit resolved to user units (percentages of the nearest viewport), and the shapes' outlines as path data. Every problem comes with its line and column. A document that is not XML, or whose root is not `<svg>`, is refused. An element with a value it cannot take is kept and the problem said, since SVG draws what it can: a path up to where its data breaks, a polygon without its odd coordinate. Text stays data, shaped by whoever maps it (D-377). The XML is pugixml's, through mwrap's collection.

```cpp
import mlibs.svg;
namespace svg = mlibs::svg;

auto document = svg::read(text, "logo.svg");
if (!document) return document.error().front().text();   // logo.svg:3:14: not XML: …
for (const auto& problem : document->problems) log(problem.text());   // kept, said
for (std::size_t at = 0; at < document->elements.size(); ++at)
    if (auto outline = document->outline(at))          // geom::PathData, in the element's user space
        draw(*outline, document->to_root(at));          // its transforms, nested viewports, the viewBox
```

## Agent surface

A drawing is data: its SVG, the model read from it and the problems at their lines and columns, each saying what was kept. The library has no catalog of its own; a domain that imports SVG (hanim's `svg` feature, the asset importer) serves reading, the problems and the model's elements through its catalog, so an agent reads a file, is told what is wrong where, and edits the same elements a person's editor does.

## State

Preview. Done (step 1 of 4): elements in document order with their attributes and character data, ids (the first keeps a repeated one); lengths in px, pt, pc, mm, cm, in, em, ex and percentages; transform lists (matrix, translate, scale, rotate about a point, skewX, skewY) with mlibs.math's deterministic angles; the root's viewport, viewBox and preserveAspectRatio (meet, slice, none), nested viewports, the transform to the root; outlines of path, rect (radii as SVG 2 resolves them), circle, ellipse, line, polyline and polygon; problems for a value that is not one, a negative size, broken path data, an odd coordinate count, a taken id. Next: the style cascade and inheritance; paint servers, clipping, masks, `use` and images; text as data, and the comparison with resvg's test suite.

## Users

hanim's `svg` feature (the mapping to its objects, HX3), the asset importer.

Run `mcpp test -p mlibs.svg`.
