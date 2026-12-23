# mlibs.xdef.tool

Declared data's tool kernel (D-209, stage 0 of D-205): the kinds' registry each owner keeps in its manifest, a data module's snapshot in its one canonical form (`{"$format":"<kind>@<major>","<kind>":value}`), the checker, and the migration from the earlier suffix. The container's rules are written in [mlibs.xdef](../README.md). `xdef` is its program:

```sh
xdef kinds                                  # kind@major, its owner, its define module
xdef snapshot rise.motion.xdef.ts --write   # the module's canonical snapshot, beside it
xdef check .                                # the container's rules over a tree
xdef contents .                             # what a project holds made in code: each export by address, its knobs
xdef set . src/film.ts /fps 30 --write      # a value of the content changed where it is written (or knob/<name>)
xdef insert . src/film.ts /cut 2 '{…}'      # an item of a list put in; `remove`, `move` likewise; --written: as source
xdef migrate . --write                      # the earlier suffix's files renamed, the texts that name them rewritten
```

It evaluates through mlibs.ts with the define modules the registry synthesises: each registered module's kinds, each `define<Kind>` writing its `<kind>@<major>`.

## A value changed in code

`change(project, asked)` changes one value of what a project's code makes, where it is written (`mlibs.ts`'s `:source` finds it), and evaluates the project again: the change is kept only if the value comes out as asked, and `also` names every other value that changed with it. It writes nothing; `Change` holds the file, its text before and after, and what was written there, with which the change is taken back to the byte.

- `set`: a literal is replaced; a number an expression gives is changed by one number in it, the one that changes least beside it (`STEM.x + 1.5` becomes `STEM.x + 1.7`); a point asked whole is changed only in the elements that differ.
- `insert`, `remove`, `move`: an item of a list, where the list is written.
- Refused, with the file and line: what a parameter, a loop or a call computes.

`Places` answers for many values at once where each is written, and where code computes it (`computed`): what an editor shows as fixed.
