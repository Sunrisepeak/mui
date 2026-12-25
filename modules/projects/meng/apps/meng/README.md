# meng

The toolchain whole: one command and one MCP server over every project's toolkit, each command behaving as it does on its own.

| Capability | Label | Packages | Evidence |
|---|---|---|---|
| One command and one MCP server over every toolkit, each command as it is on its own | experimental | `meng` | [cli_test](tests/tool/cli_test.cpp) |
| The Inspector: a running application's tree, frames and clock; the motion workbench; the Reaction lab | stable | `meng.inspector` | [inspector_test](../meng-inspector/tests/inspector_test.cpp), [motion_test](../meng-inspector/tests/motion_test.cpp) |

```sh
meng hanim document.check rise.json        # as: hanim document.check rise.json
meng subjects                              # every linked toolkit's subject
meng toolkits                              # the toolkits the project offers
meng mcp                                   # the linked toolkits' operations to an MCP client
```

How toolkits are linked or found at run time: [toolchain](../../docs/toolchain.md).

## Agent surface

Nothing of its own: each toolkit's subject and catalog are its project's package. `describe` and `find` reach across the linked ones, and each request is decided and answered by the subject that holds the operation.

## Experimental

- **Target** (plan §4.5, RC3.10): the toolchain's whole is one entry and one workbench: each project's toolkit reached the same way alone or composed, and the cross-project tools (the inspector) here as compositions.
- **Now**: the unified command and MCP server over the linked toolkits, and the toolkits a project offers (gongfu's studio, Meng Studio's `mstudio`) found at run time and run as their own programs; the Inspector composed here. Live Design's composition of the interface's and hanim's design adapters in one workspace is Meng Studio's (`mstudio.workspace`, D-294), as the designer is.
- **Gap**: the workbench (an omui application composing the toolkits' panels and the workspace's history); the workspace reached through `meng` as operations; the interface's live script sources (the player's) as an adapter beside the view documents'.
- **Limits**: nothing of its own beyond the wiring: a toolkit neither linked into it nor offered by the project is not reachable through it; an offered toolkit runs as its own program, so `subjects`, `find`, `describe`, whole names and `meng mcp` cover the linked ones only (an offered one is named when an operation is not found).
- **Graduation to preview**: the workbench, with a headless case that drives every toolkit through one session.

## Known limitations

- **No workbench yet** (application): the toolkits are composed as one command and one MCP server; the omui application composing their panels and the workspace's history is owed.
- **Only what is linked or offered** (part): an offered toolkit (gongfu's studio, Meng Studio) is reached as its own command, `meng <name> ...`; its operations are not in the one session.
