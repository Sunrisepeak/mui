# Designed subjects

## Facets (`meng.agent.design@1`)

`Design` is what a generic editor, an agent or a test reads of any domain's design without knowing the domain. A design says which facets it has (`Facets`): sources, operations, structure, properties, preview, time, space, diff, reach, assets. `DesignSubject` is a `Subject` that is a `Design`, and the session answers its facets as requests, each decided as a reading, with depth, filters, limits and cursors.

| Facet | Gives |
|---|---|
| structure | a tree of addressed nodes and each kind's insert, remove, move and duplicate requests |
| properties | each node's typed values, units and bounds, and `write`, the catalog's request that sets it |
| time | length, rate, markers and spans |
| preview | a moment as a picture (a format and bytes); what drew a pixel (`at`) |
| space | each node's box, or its position, rotation and size in three dimensions |
| assets | the assets held or used, with the nodes using each |

The facets only read. There is one write path, the catalog's operations. What differs between two states is computed by the kernel from structure and properties alone (`read_state`, `diff`: added, removed, retyped, moved, changed). The request table is [CONTRACT.md](../CONTRACT.md), section 3; the cases are [suite.md](suite.md).

## Designs over files

The feature `documents` (`meng.agent.documents`) serves a directory's files of one suffix, JSON or TypeScript data modules. `Files` does `<name>.set`, `.insert`, `.remove`, `.move`, `.rename` and `.edit` (several as one) at a JSON pointer or a node's address. A change is spliced where the value is written and the whole document is read before anything is written; the answer carries the request that takes it back, to the bytes.

`Folder` lists, reads, writes and hashes such files or a version's texts in their place; `Writes` writes off the caller's thread; `DiskTexts`, `Kept` and `FileHashes` cache what was read while it stays the same. Every write is whole: a new file renamed over the old. A file is removed only when a whole state is put in place that does not hold it.

The feature `code` (`meng.agent.documents.code`) is for content made in code. One `code::Project` serves every subject on a directory: modules are evaluated, read again when a file they reach changes, and a change is evaluated before anything is written. The subject `code` offers `code.read`, `code.write` (a passage that stands exactly once, replaced) and `code.edit` (several as one); an answer says which exports' data changed and where. Operations: [code.ops.xdef.ts](../code.ops.xdef.ts).

## History

`History` keeps states as commits, each every source's text, on branches with tags and pictures, content-addressed in a directory the owner names (`objects/`, `commits/`, `refs/`, `HEAD`). `HistoryOperations` answers `history`, `commit`, `branch`, `switch`, `revert`, `diff`, `merge` and `tag` over any `Sources`. `Sources` gives the texts, puts others in with a reason and hashes the state.

- `Workspace` holds several domains' `Sources` as one, so one history commits and goes back across all; a refusal in one domain puts the others back.
- A merge is the domain's where it has one (`Sources::merge`), else by whole lines. Places changed apart are refused as `conflict`, naming each with the request that takes theirs.
- A switch, revert or merge answers the request that takes it back.
- `Retention` (`retention@1`) says which commits are kept; tags, the current branch and each kept branch's last commit always are.

## Replay

`replay@1` is how a subject was designed, as data a release plays: a branch's steps, each with every source's text, a caption, who made it and its time on screen. `write_replay` keeps each text once by content; `read_replay` names the first mistake at its line and pointer.
