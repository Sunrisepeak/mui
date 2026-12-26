# A service plugin

A plugin in a program of its own, in any language ([the example](../examples/tables)).

The workbench starts the program in the project's directory and writes it a request a line; the program writes the
answer's records, a line each, ending with `result`. That is the agent kernel's protocol, so a program built on the
kernel is a service as it is ([src/main.cpp](../examples/tables/src/main.cpp): `meng::agent::serve`), and one in another language reads a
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
