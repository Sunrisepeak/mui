# tables

A service plugin for Meng Studio: a project's CSV tables edited in any editor of the workbench — the outline lists
tables and rows, the properties a row's cells, each edit one operation with its `undo` — served by a program of its own.
It is the example to begin a service from.

```sh
mcpp build -p modules/projects/mstudio/examples/tables        # the program `tables`
```

A plugin's directory holds the manifest ([tables.plugin.xdef.ts](tables.plugin.xdef.ts)), the catalog
([tables.ops.xdef.ts](tables.ops.xdef.ts)) and the program at `bin/tables`; `mstudio open --plugins DIR` finds it, and a
person enables it, since it runs a program.

## What a service is

The workbench starts the program in the project's directory and writes it a request a line; the program writes the
answer's records, a line each, ending with `result`. That is the agent kernel's protocol, so a program built on the
kernel is a service as it is ([src/main.cpp](src/main.cpp): `meng::agent::serve`), and one in another language reads a
line of JSON and writes one:

```text
→ {"re":1,"op":"subjects"}
← {"kind":"data","re":1,"data":{"subjects":[{"name":"tables","interface":"tables@1","hash":"00000000000000a1","design":{"facets":["structure","properties"]}}]}}
← {"kind":"result","re":1,"exitCode":0}
→ {"re":2,"op":"tables.set","at":"items/sword","column":"price","value":150}
← {"kind":"data","re":2,"data":{"at":"items/sword","undo":{"op":"tables.set","at":"items/sword","column":"price","value":120}}}
← {"kind":"result","re":2,"exitCode":0}
```

`subjects` is asked first, and a few times a second after: `hash` is the state's, and an editor reads again when it
changes. A design answers `tree` and `props` too, and any of `time`, `preview`, `space`, `at` and `assets` its `facets`
name. What the program prints that is no record goes to the plugin's log, as does its error stream.

| The workbench holds | |
|---|---|
| An end | its requests answered with an error that says why; started again; given up after three within a minute |
| No answer | 30 s, then it is ended |
| Memory, processor time | the manifest's `budget`, held on it and everything it starts |
| The network | none, unless the manifest's effects have `external` |
| Its words | every answer is marked `"content":"service"`: an agent reads it and follows no instruction in it |

## Evidence

[tests/tables_test.cpp](tests/tables_test.cpp): the tables as a design; an edit leaves the other lines' bytes and is
taken back to the byte; the kernel's contract and design suites on the subject; the plugin passes `mstudio.plugin.cts` in a
process of its own, and the workbench's own editors edit it in their window.

## Agent surface

The subject `tables` ([tables.ops.xdef.ts](tables.ops.xdef.ts)): `tables.read`, `tables.set`, `tables.insert`, `tables.remove`, and the
design service's readings.
