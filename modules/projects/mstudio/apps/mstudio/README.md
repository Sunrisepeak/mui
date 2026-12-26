# mstudio

The command of Meng Studio: a project made, checked, opened, rendered, shared; its work played again as a film; plugins written and distributed.

```sh
mstudio new NAME [--kind film|app|plugin]    # a project in the standard layout
mstudio check [DIR]                          # layout, rules, types, every entry read
mstudio open [--dir DIR]                     # the window; --share and --join for several machines
mstudio render [ENTRY]                       # an entry made: out/<entry>.webm
mstudio work list | cut | still | film       # a session on record, played again
mstudio plugin new | check | dev | index | list
mstudio pack | install                       # a plugin or assets, signed by the publisher
mstudio design sync | film                   # an application's design history, into git or as a film
mstudio mcp, mstudio connect CLIENT          # every operation as an MCP tool; a client's configuration given it
```

- The same code renders to the same bytes. A film's cut may take a stretch of recorded work beside its animations.
- An installed plugin is checked before it is enabled: the signature, every file, then the suite.
- It offers itself to `meng` as `meng studio …`, and to `omui dev` as an application's designer.

## Agent surface

Every command is an operation of its catalog ([mstudio.ops.xdef.ts](mstudio.ops.xdef.ts)), the subject `mstudio`: `mstudio describe`, `mstudio find WORDS`, `mstudio <command> --help`. The answer is one JSON record a line; the exit code is 0 done, 1 failed, 2 needs an answer, 3 not ready. `mstudio agent <verb> <app>` speaks to a window or an application that runs. What only a person may do — a publisher trusted, a level raised — is refused to an agent.

The whole reference: [docs/cli.md](../../docs/cli.md); films of work: [docs/work-films.md](../../docs/work-films.md).
