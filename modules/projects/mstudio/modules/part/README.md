# mstudio.part — parts designed in Meng Studio: a constrained sketch and a thickness, by people and agents alike

A part is a project's `<name>.part.xdef.json`, the kind `part@1`: mlibs.shape's steps (sketches with their constraints and dimensions, regions as text, how each is combined, a thickness), nothing more. Read with every problem at its JSON pointer; written in one form, so that the same part is the same bytes ([document_test](tests/document_test.cpp)).

## The subject `part`

The service over a project's parts, a designed subject (meng.agent.design@1): `part.make`, `part.draw` (a rectangle, discs, a slot, a polygon, a path — held and dimensioned — or raw elements), `part.constrain`, `part.set`, `part.thickness`, `part.step`, `part.edit` (a point dragged, a radius, a name), `part.remove`, `part.measure`, `part.export` (STL, SVG, DXF into `out/`, never over another file), `part.list`, `part.read`, `part.put` ([catalog](part.ops.xdef.ts)). Every change is solved from the last answer before it is written, answers the freedom left, what can move and its `undo` (the file byte for byte; where another changed the part since, only the change itself, their work kept); constraints that cannot all hold are refused by number with the way out, nothing changed; an open outline is kept and told. The document alone is the truth: places are written into it only where solving from them would not reach the same answer again, and by a drag.

The design facets read the same: parts, parameters, steps, elements, constraints and faces as nodes, each property typed and written by a request of the catalog; the outline as a picture; a pixel traced to its face. Held by [service_test](tests/service_test.cpp): the catalog's own task played, the design and sources suites of the kernel. `mstudio open` serves it (`mstudio.project.parts`). The Web page does not open parts yet (its size budget has not been measured with them).

## Experimental (release 0.1, D-199)

- **Target**: a part designed by an agent from the catalog alone and by a person in the viewport, the same operations, every change undone as it was.
- **Now**: the document, the service and the designer ([plugin](../plugins/part)): an agent's four-hole plate from the catalog alone ([service_test](tests/service_test.cpp)), a person's hole chosen and resized in the viewport ([part_designer_test](../../apps/mstudio/tests/cli/part_designer_test.cpp)).
- **Gap**: outlines drawn by hand in the designer; the Web page.
- **Limits**: one thickness for a part; no solids combined with one another, fillets, chamfers, NURBS, assemblies or drawings.
- **Graduation to preview**: outlines drawn by hand, the Web page, and a second user of the parts.

```sh
mcpp test -p mstudio.part
```
