# omui.player.cts

The designer slot's conformance suite (D-294; [repository split](../../../../../../.agents/docs/2026-12-17-architecture-repository-split-design.md) §3.3). A program has a designer by linking one (`omui::player::provide_designer`); the player gives it the sources (`sources`, `text`, `edit`, `commit_edits`, `discard_edits`). Whatever designer it is, the suite holds the design verbs over those sources to what the runtime promises, as cases on [mlibs.cts](../../../../../base/cts) (contract `omui.player.designer@1`):

| Case | Checks |
|---|---|
| `designer.sources` | The program links a designer and development mode has it; `design.sources` lists the script with the text it runs |
| `designer.edit.frame` | `design.edit` is on screen the frame after its answer (edit to pixel within one frame); the file untouched |
| `designer.discard` | `design.discard`: the picture, the running text and the file as they were |
| `designer.commit` | `design.commit`: the edit is the file's text, what runs, and not run twice |
| `designer.refusal` | A text that does not run is refused with its text and its way out in words (`hint`); what ran before is still on screen |

The suite knows no host and no language. The designer's owner hands it a probe: how the application is made over a directory that holds its one script, and three texts of the script (two that run and are drawn differently, one that does not run).

```cpp
namespace slot = omui::player::cts;
slot::declare({.make = [](const std::filesystem::path& dir) { return std::make_unique<App>(dir); },
               .first = …, .second = …, .broken = …},
              {.subject = "mstudio.designer"});   // mtest's cases: mstudio.designer/designer.edit.frame, …
```

**The stand-in.** `provide_stand_in()` makes a minimal designer this program's: the four verbs the cases use, each the player's own call. omui's tests link it where they need development mode (`omui.lang.js` runs the suite on TypeScript with it); Meng Studio's designer (`mstudio.designer`) runs the same suite in its own tests.

## Agent surface

A conformance suite, for tests only: no subject of its own. The verbs it checks are the protocol's (`design.*`, MCP `design_*`).
