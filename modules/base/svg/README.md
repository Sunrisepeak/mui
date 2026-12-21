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

What a document draws is its rendering tree (`drawn()`): containers and what draws, in drawing order, each in its container's user space with its style as computed where it is drawn — through nested viewports and `<use>` (an instance styled from its use, context paints its paints), past definitions, symbols, servers, clip paths, masks and markers, without what `display: none` takes out. `painted(paint, opacity, element)` is a paint as a renderer draws it on an element: nothing, a colour, a gradient with its stops as drawn, or a pattern, a server that cannot draw falling back as SVG says. A mapping to another model (hanim's `svg` feature) walks the one and asks the other, so SVG's rules are kept in one place.

## Agent surface

A drawing is data: its SVG, the model read from it and the problems at their lines and columns, each saying what was kept. The library has no catalog of its own; a domain that imports SVG (hanim's `svg` feature, the asset importer) serves reading, the problems and the model's elements through its catalog, so an agent reads a file, is told what is wrong where, and edits the same elements a person's editor does.

## State

Preview. Done: elements in document order with their attributes and character data, ids (the first keeps a repeated one); lengths in px, pt, pc, mm, cm, in, em, ex and percentages; transform lists (matrix, translate, scale, rotate about a point, skewX, skewY) with mlibs.math's deterministic angles; the root's viewport, viewBox and preserveAspectRatio (meet, slice, none), nested viewports, the transform to the root; outlines of path, rect (radii as SVG 2 resolves them), circle, ellipse, line, polyline and polygon; problems for a value that is not one, a negative size, broken path data, an odd coordinate count, a taken id. The style cascade: presentation attributes, then the document's style sheets (type, universal, id, class and attribute selectors with their six operators, :first-child, the descendant, child and both sibling combinators; specificity, then order; at-rules and other pseudo-classes left out and said), then the `style` attribute, `!important` above all; inheritance as SVG has it and `inherit`; currentColor; colours as CSS writes them (148 names, hex, rgb(), hsl()); font sizes in keywords, em, ex and percentages, which em and ex lengths then follow; paints (none, colours, url(#id) with a fallback, context-fill and -stroke), opacities, rules, stroke widths, caps, joins, miter limits, dash arrays (an odd list written twice), visibility and display, fonts, text-anchor, clip-path, mask, filter, markers, stop colours, overflow (a nested viewport, a symbol, an image, a marker and a pattern start hidden, as SVG's user-agent style sheet says), color-interpolation; a value that is not valid left out and said. What elements refer to: gradients through their `href` chains (attributes from the one referred to, an attribute whose value is not one of its kind not given, linear geometry only from linear ones, stops from the first that has some, offsets clamped and in order; objectBoundingBox fractions or user-space lengths; transform and spread), patterns (their tile from the chain), clip paths (units, own transform, the children that clip), masks (units, content units, the -10%/120% defaults, luminance or alpha), `<use>` of an element or of a symbol or svg fitted into its viewport, images with their data URLs decoded; exact bounding boxes (the curves' extrema, not their control points); a reference that leads nowhere, to the wrong kind or back to itself said. Text as data: a `<text>`'s characters after SVG's white-space handling (xml:space), the spans its elements hold (each with its style; a textPath's path and start offset), x, y, dx, dy and rotate per character, textLength; shaping is the caller's. What the comparison with resvg asked for: a DOCTYPE's internal entities expanded (problems still at the reference), namespaces (an element of another one is of no SVG kind), `href` over `xlink:href`, `transform` and `transform-origin` from CSS (the outermost `<svg>`'s about its viewport's centre, outside its viewBox), currentColor inherited as itself, a `<use>`'s instance styled from the `<use>` (`style_in`), dashes scaled by pathLength (`dashes`), the root's background-color, a segment after a closepath beginning a subpath (mlibs.geom).

Compared with resvg's test suite: the static subset of 35 of its directories (shapes, the structure that places them, painting, paint servers; 608 files, tests/data/resvg) with usvg 0.51.0's output for each. Both are read with this library and the shapes drawn compared one by one (order, ids, fill and stroke as colour or stops and spread, opacities, the stroke's width, caps, joins and dashes, the exact box in the root viewport): 1277 shapes in 606 files agree; in three usvg departs from CSS and the reader keeps to it (a percentage alpha in rgba(), a stroke-miterlimit below 1 and a negative stroke-width each not valid and left out). Not compared: clipping and masks, markers, filters, text (shaped by the caller), images; each is read as data above.

## Users

hanim's `svg` feature (the mapping to its objects, HX3), the asset importer.

Run `mcpp test -p mlibs.svg`.
