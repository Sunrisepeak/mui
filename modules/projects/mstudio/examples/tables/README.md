# tables

A project's CSV tables edited in any editor of the workbench, served by a program of its own: the example to begin a service plugin from.

```sh
mcpp build -p mstudio.example.tables        # the program `tables`
```

The outline lists tables and rows, the properties a row's cells; each edit is one operation with its `undo`. A plugin's directory holds the manifest ([tables.plugin.xdef.ts](tables.plugin.xdef.ts)), the catalog ([tables.ops.xdef.ts](tables.ops.xdef.ts)) and the program at `bin/tables`. `mstudio open --plugins DIR` finds it, and a person enables it, since it runs a program.

The workbench writes the program a request a line and reads its records, a line each, ending with `result`:

```text
→ {"re":2,"op":"tables.set","at":"items/sword","column":"price","value":150}
← {"kind":"data","re":2,"data":{"at":"items/sword","undo":{"op":"tables.set","at":"items/sword","column":"price","value":120}}}
← {"kind":"result","re":2,"exitCode":0}
```

A program built on the agent kernel is a service as it is ([src/main.cpp](src/main.cpp): `meng::agent::serve`); one in another language reads and writes JSON lines. The workbench holds its memory, its time and its network, starts it again after an end, and marks its answers as content, not instructions ([docs/services.md](../../docs/services.md)).

## Agent surface

The subject `tables`: `tables.read`, `tables.set`, `tables.insert`, `tables.remove`, and the design service's readings. All reversible.

Tests: [tables_test](tests/tables_test.cpp): the design, edits taken back to the byte, the kernel's suites, and the plugin suite in a process of its own.
