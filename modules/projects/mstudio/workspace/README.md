# mstudio.workspace

Live Design across domains (D-160, D-204; RC3.10's bar): one design whose sources are several domains', each through its own design adapter, mounted side by side in the agent kernel's `Workspace` under one history. `Design(root)` is an interface's view documents (`<root>/ui/`, [mstudio.designer](../designer)'s `ViewSources`) beside an animation's documents (`<root>/animation/`, hanim.studio's `DocumentSources`): an agent's edit to both is one change and one commit; a branch, a switch and a revert move both; a refusal in one domain leaves the other's files as they were.

It was meng.cli's composition test; it moved with the designer (D-294), so that nothing below Meng Studio depends on the designer.

```cpp
mstudio::workspace::Design design(root);
mlibs::agent::History history(root / ".omui" / "design");
mlibs::agent::HistoryOperations operations(history, design);
```

## Experimental (release 0.1, D-199)

- **Target**: a workspace of every domain a work has (interface, animation, a game's data), reached through Meng Studio's verbs and its workbench.
- **Now**: two domains in one workspace, headless; the composition keeps the adapters' contract (mlibs.agent.sources@1) itself ([workspace_test](tests/workspace_test.cpp)).
- **Gap**: the workspace reached as operations of a running program; the interface's live script sources (the player's) beside the view documents'; the workbench.
- **Limits**: two domains only, both of documents on disk; the interface's domain is its view documents, not a running application's scripts.
- **Graduation to preview**: the workspace served as operations in the development player, with a headless case that designs a UI and an animation through them.
