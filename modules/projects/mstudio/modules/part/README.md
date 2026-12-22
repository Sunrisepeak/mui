# mstudio.part — parts designed in Meng Studio: a constrained sketch and a thickness, by people and agents alike

A part is a project's `<name>.part.xdef.json`, the kind `part@1`: mlibs.shape's steps (sketches with their constraints and dimensions, regions as text, how each is combined, a thickness), nothing more. Read with every problem at its JSON pointer; written in one form, so that the same part is the same bytes ([document_test](tests/document_test.cpp)).

## Experimental (release 0.1, D-199)

- **Target**: a part designed by an agent from the catalog alone and by a person in the viewport, the same operations, every change undone as it was.
- **Now**: the document, read and written.
- **Gap**: the service and the designer.
- **Limits**: one thickness for a part; no solids combined with one another, fillets, chamfers, NURBS, assemblies or drawings.
- **Graduation to preview**: the service and the designer with their cases, and a second user of the parts.

```sh
mcpp test -p mstudio.part
```
