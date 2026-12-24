# magent

The agent kernel every program of the system is a subject of: one operation catalog served as a command line, MCP and a protocol, decided by openas.

A program states what it can do once, as data. magent serves that to people and agents alike, decides each request before it runs, and answers it the same way whichever entry it came through.

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| **One catalog, three entries**: a command line, MCP and the protocol, no tool code per program | stable | [host_test](tests/host_test.cpp) |
| **Decided before it runs**: by the operation's effect, the actor and the session (openas) | stable | [policy_test](modules/control/tests/policy_test.cpp) |
| **A subject anywhere is a subject here**: one in another process or on another machine is held through a session with its operations, its design's facets and its undo; the kernel's design suite passes through it | preview | [proxy_test](modules/cts/tests/proxy_test.cpp) |
| **Served at the owner's safe point**: no request touches the owner's state from another thread | stable | [endpoint_test](tests/endpoint_test.cpp) |
| **No skill needed**: `describe` and `find` answer from the catalog; every error carries its ways out | stable | [subject_test](tests/subject_test.cpp) |
| **One suite for every subject**: the eight native properties, for an interface, a world, a stage or a frame | stable | [contract_test](modules/cts/tests/contract_test.cpp) |
| **Any domain in one editor**: a designed subject's structure, typed properties, time and pictures read alike (`meng.agent.design@1`); every write its own catalog's | preview | [design_test](modules/cts/tests/design_test.cpp) |

## Start

```toml
[dependencies]
meng.agent = { git = "https://github.com/meng-engine/magent", rev = "…", features = ["host"] }  # import meng.agent; host: the command line and MCP
```

A subject asked over the protocol and from a command line, the same answer: [host_test](tests/host_test.cpp) (`readme`).

## Agent surface

magent is the surface itself: a program's subjects (`meng::agent::Subject`) are found, described and operated through its endpoint, and the kernel's own requests (`subjects`, `describe`, `find`, `log`) answer for every subject alike; where each participant is — what they point at, where they type, what they have selected, a place in what is designed rather than a pixel — is the kernel's too (`presence`, `point`, `select`; D-419), a request that names an address moving its asker's pointer there; what each participant did is a book of acts (`acts`; D-434): a request that names a place, changes something, points, selects, claims, takes back or fails is one act — who, which kind, where, from what to what, how it ended and why —, told before it runs and as it ends, and made only where someone is told; a session's work is kept from them as `requests@1` lines and played again on a copy to the same files, or to the step and file that differ (`Recorder`, `replayed`; D-438, D-439); a designed subject's facets (`tree`, `props`, `time`, `preview`, `at`, `space`, `diff`, `assets`) too, and claims on a node's stretch of time or area (`claim` with `span`, `region`). Remarks on places and their threads are a book the sessions share (`annotate`, `annotations`, and a person's `resolve`): a remark follows its node as changes move, remove and put it back, and what it says reaches an agent as data with its author, never as guidance. A review is a round of such remarks, its marks, on one held version (`review.begin`, `annotate` with a box, ink and pictures, `review.submit`; D-482..D-484): while it is made it holds nothing and others are told only that it is under way; handed over, each mark comes whole with what happened at its place since, is taken and done by an agent (`review.take`, `mark` on each write, `review.done`), and a node to be kept or taken refuses the others' writes. A running subject offers seats (an entity, a player's slot; `seats`, `sit`, `leave`): a seat is a claim of its own kind — the whole part, one sitter, kept while renewed, never meeting an edit — open to whom the game says (`agent:*`, `person:*`); its world steps at its pace (`live`, `lockstep`, `turns`; `Gate`), and the actions it is given are kept by step (`Inputs`), so it plays again bit for bit without its sitters (D-395). Contract: [CONTRACT.md](CONTRACT.md). In depth: [docs/kernel.md](docs/kernel.md).

A kind of files as a designed subject takes its changes from `meng.agent.documents` (the feature `documents`): `Files` holds a directory's files of one suffix, as JSON or as data modules in TypeScript, and does `<name>.set`, `.insert`, `.remove`, `.move`, `.rename` and `.edit` (several as one) on them, at a JSON pointer or at a node's address; an insert `from` a node, of any document of the directory, puts a copy of it in, its text as written, under a name of its own — where that text does not give its value there (a name of the other module's), the values it gave, and the answer says so (`copied_as_values`). A change is spliced where the value is written and the whole document read before anything is written; the answer carries the request that takes it back, to the bytes. The kind gives where its nodes are, why a text does not read, and what a change of its own is made of. hanim's `machine` and `rig` and the canvas's `behavior` are on it.

A project's content made in code (D-421, D-425) is `meng.agent.documents.code`'s (the feature `code`; it takes `mlibs.xdef.tool`): one `code::Project` for every subject on a directory (`Projects`: a program's, one a directory, which its domains share — hanim's `document` beside `film`, `sound` and `code`), its modules evaluated, read again when a file they reach changes, a change evaluated before anything is written and written whole, and what else it changed told as the nodes of the domains that read the exports (`Reader`: a kind, its subject, the node of a pointer). The subjects `film` (meng.video) and `sound` (meng.audio) change values where code writes them through it (`Changing`, `edit`). And `code::Code`, the subject `code`, for one who writes code (D-149): the modules and their exports, `code.read`, `code.write` — a passage that stands exactly once in a module replaced by another, an empty one making a new module — and `code.edit`, several as one; each answer says which exports' data changed and where, the book of changes records those places under their own subjects, a claim another holds on any of them refuses it, and its undo takes it back to the byte. Operations: [code.ops.xdef.ts](code.ops.xdef.ts).

What every design over files shares is there too: `Folder` lists, reads, writes and hashes the files of one kind in a directory, or a version's texts in their place; `Writes` writes them off the caller's thread; `DiskTexts` keeps what was read of a file while its size and time stay (a window looks at its project several times a second, and reads what changed alone), `Kept` what was made of a text while the text is the same, `FileHashes` a file's hash while the file is. Every write is whole: a new file beside it, renamed over it. A file is removed only when a whole state is put in place of the folder's (`apply`: a version, a switch, an undo) and the state does not hold it; nothing else removes one. hanim's documents and timelines and meng's worlds are on it. A subject that is such a directory is `Designed`: its state is the files' hash, its sources their texts.

What subjects say alike is the kernel's: its name, interface, capabilities and catalog once, as a `Card` (`Carded`); of a world stepped in frames, what it keeps of its past and a request's most (`StepLimits`, `stepped_world`) and where it is (`Rewound`); a list cut to a request's `budget` (`listed_within`, `answer_within`); and a vector read and written as `[x, y, z]` (`vector_of`, `vector_json`).

## Packages

| Package | Label | What it is |
|---|---|---|
| `meng.agent` | stable | The kernel: endpoints, the envelope, sessions, subjects, history, replay; the command line and MCP (the feature `host`, with its command-line library) |
| [meng.agent.control](modules/control) | stable | Operations, catalogs, openas policy: what a subject's owner needs without the kernel |
| [meng.agent.cts](modules/cts) | stable | The agent contract's suite |
| [magent-devtools](tools/devtools) | stable | This repository's checks |

## Status

Stable. Next, in [STATUS.md](STATUS.md): the catalog format and the subject contract proposed to openas, an example, a benchmark.

### Known limitations

- **Causes across subjects** (foundation): each subject keeps its own record of causes; a record they share is owed.
- **Previews and transactions** (foundation): a subject's own today (omui's interface); the kernel's form waits for a second consumer.

## In the system

Layer 0, beside [mlibs](https://github.com/meng-engine/mlibs): under every engine, knowing none of them. Used by mrender, hanim, omui, meng, Meng Studio, oweb and gongfu.

## Licence

Apache-2.0.
