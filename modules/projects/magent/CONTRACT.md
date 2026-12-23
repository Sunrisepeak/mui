# The agent contract on one page (`meng.agent.contract@1`)

What any subject — an interface, a world, an animation stage, a frame — gives an agent, and what an agent can count on, whatever engine is behind it. The parts are explained in the [README](docs/kernel.md); the cases that hold a subject to this are [meng.agent.cts](modules/cts/README.md). Records, exit codes, error codes and decisions are [openas](https://github.com/openlifa/openas)'s; this page says how the kernel uses them. `tests/contract_test.cpp` in [cts](modules/cts) holds every list here to the code.

## 1. Where

A program is found at a local connection named after it (a Unix socket, a named pipe), with a descriptor beside it (`<name>.endpoint.xdef.json`: its application and the interface its sessions speak). One JSON object a line in, records a line out. Requests are served at the owner's safe point (a frame's or a step's boundary), never from another thread.

## 2. A request and its answer (openas §6)

A request is `{"op": …, "re": …, …}`; `re` is echoed in every record of its answer; `answer` carries a person's answer when one was asked for. An argument `{"$last": "/json/pointer"}` is that place in the data the conversation's latest answer gave.

Records, in this order of kinds: `phase`, `progress`, `log`, `notice`, `error`, `data`, and last `result` with its exit code:

| exit code | |
|---|---|
| 0 | done |
| 1 | failed |
| 2 | needs an answer: the same request again, with `answer` |
| 3 | not ready: the same request again, later |

An `error` has a `code` — `needs-answer`, `refused`, `not-found`, `invalid-argument`, `stale`, `timeout`, `failed`, `internal` (one a reader does not know is `failed`) — a text, and `next`: ways out, each `{"why", "request"}` a request to send as it is (openas §6.6); an error that is a domain's (`mlibs.error`) also says its code's way out in words, `hint` (openas §6.1). A `result` of a change carries the number of its fact (`"fact": 7`) and, from the catalog, `next` in the same form as an error's: the reading that shows what it did. A step that is a request is `next`, one in words `hint`: one word each.

## 3. The session's own requests

| request | answers |
|---|---|
| `{"op":"subjects"}` (or `help`) | who is here — each subject's name, interface, capabilities and state hash — and the session's own requests below |
| `{"op":"describe","subject":…}` | what the subject is, the tasks to begin with (each step a request to send as it is), its operations with a line each; `"operation":…` one whole, with examples; `"detail":"full"` the catalog's listing |
| `{"op":"find","q":…}` | operations, tasks and the subjects' content that have the words, the best first, each with requests to send; whole numbers, the same answer on every machine; nothing found says where to look |
| `{"op":"log"}` | what was asked, as facts: every change and every failed request — who, of which subject, what, how it ended, and the decision's basis (`basis`); `since`, `subject`, `of` (one actor's alone), `failed`, `limit`. Reading another actor's facts is itself a fact |
| `{"op":"acts"}` | what each participant did (D-434), act by act: who (`by`), `kind` (`look`, `point`, `select`, `hold`, `set`, `type`, `insert`, `remove`, `move`, `run`, `undo`, `ask`, `refuse`, `say`), `operation`, `targets`, `place`, `time`, `property` with `before` and `after`, `intent`, `code` and `text` of one asked or refused, `at` and `ended`, `fact`, `batch`, `undoes`; those after `since`, `of` one participant's alone, `limit`. Made where someone is told of the book (a window, a record, a reader that asked once). What is read in a person's name is none — their window reads to show it —; their `approve` is a `say` at the place of what was asked, a no a `refuse`. A person's are theirs, as their place is (D-148); reading another's is itself a fact |
| `{"op":"changes"}` | what changed, by address, after a cursor: each change's subject, address, property, kind (set, insert, remove, move), value, who made it, its fact and its batch; `since`, `subject`, `at`, `limit`; the `cursor` to go on from and whether changes before it were dropped (`lost`) |
| `{"op":"claim"}`, `{"op":"release"}` | hold a place of a subject (`subject`, `at`, `property`, `intent`, `seconds`) while working on it — or a stretch of its time (`span`: `[start, end]` in seconds) or an area of it (`region`: `[x, y, width, height]`) alone —, or let it go (every reach of it); `{"op":"claim","list":true}` lists who holds what and who waits. Claims meet where their places meet and their reaches overlap. While another holds a place, an agent's write there is refused with `held_by` and `retry_after`; a person's write takes an agent's claim over |
| `{"op":"presence"}` | where each participant is (D-419): `pointer` (`subject`, `at`, a `place` in that address's own space, `time`, `doing`, its `age`), `focus`, `selection`; `of` one participant's alone, `subject` those in it. A person's is theirs (D-148): a person reads anyone's; an agent reads a person's in development or once they agree — unasked it is withheld and counted, asked by name it is `needs-answer`. Where places bound a session, others' outside them are not told. Reading another's is itself a fact |
| `{"op":"point"}`, `{"op":"select"}` | to show others a place (`subject`, `at`, `place` up to four numbers, `time`, `doing`; no `at`: nothing), and one's selection (`subject`, `at` an address or a list; none: nothing). A request of a subject's that names an address moves its asker's pointer there by itself — an agent's or a program's; a person's pointer is where their editor says they point. Neither touches a subject, and nothing of them is in a history |
| `{"op":"begin"}`, `{"op":"commit"}`, `{"op":"discard"}` | a transaction: the asker's changes apply as they come, held back from the book of changes and committed as one batch (one edit, one `undo`), or taken back in reverse when discarded — or when a person writes one of its places meanwhile, which the agent is told at its next request |
| `{"op":"approvals"}`, `{"op":"approve"}` | with a book of approvals, a request decided `ask` waits without blocking the agent (`needs-answer`, `pending`); `approvals` lists the asker's own (a person's: all); a person's `approve` (`yes`/`no`, `once`/`session`/`always`) lets it run when sent again with `approval`, or unasked from now on |
| `{"op":"review"}` | a person marks what agents changed as looked at: a `batch`, or everything under `at` of a `subject`; `changes` says `reviewed` |
| `{"op":"undo"}` | the asker's own last batch of changes taken back by the request its subject gave (`Answer::undo`), decided and recorded as any request; refused, with ways out, when another actor has changed the same place since |
| `{"op":"redo"}` | what the asker last took back, done again — as one batch, which `undo` takes back —, until they change something else; refused as `undo` is |

A session's work is recorded as `requests@1` JSON lines (`meng.agent`'s `Recorder`, D-438): a head with each file's hash at the start, then each request as it ended — `at`, `as`, `request`, `fact`, and the hashes of the files it left changed —, another program's writes among them. An act that changed nothing — an agent's look, what was refused, a question, its answer — is a step with the `act` it was in place of a `request`: told again as the record is played, never asked. A file's text is kept by its hash before its first change. What the host says is a person's view and no work (whether motions are shown, their pace) is no step of it, nor is its undo. `replayed` plays it on a copy and names the first step and file that differ (D-439); `read_requests` reads it and a list written by hand alike.

A designed subject (`DesignSubject`) answers the facets of `meng.agent.design@1` as requests of the session too, each decided as a reading; `subjects` and `describe` give its protocol and facets (`"design":{"protocol","facets"}`):

| request | answers |
|---|---|
| `{"op":"tree","subject":…}` | its nodes depth first — address, kind, label, children, parent, depth; `at`, `depth`, `kind`, `q`, `limit`, `cursor`; `"kinds":true` each kind's `insert`, `remove`, `move` and `duplicate` requests (a `remove` takes out the node and what stands on it, where the kind holds such things, and every node that goes is told `remove`, the asked one first; a copy: its name made unique, told and taken back as an insert; of code, the source as written) |
| `{"op":"props","at":…}` | a node's typed properties — `number`, `integer`, `boolean`, `text`, `vector`, `color`, `duration`, `ease`, `choice`, `reference`, `rotation`, `list`, `json`, `keys` (a property's keys over time, `[[seconds, value, ease?], …]` in order), `path` (a shape's outline as SVG path data, what a vector editor edits) — each value (`null` for an `optional` one absent), and `write`: the request of its catalog that sets it, `{"$value":{}}` where the value goes; `names`, `brief` |
| `{"op":"time"}` | its length (`ends`), rate, markers, `rows` (tracks, participants, in their order), and when each timed node runs: its `row`, the request that sets its length (`write`), its start with the end staying (`starts`), and that moves it whole (`moves`; `{"$row":{}}` in it: to the row at that address as well); further, where the subject has them: its length with all it holds faster or slower (`stretches`), a cut in two at a moment (`splits`), taking it out (`removes`), and taking it out with what follows on its row moved into the gap (`closes`) |
| `{"op":"preview","time":…}` | a moment as a picture: its format (`image/x-rgba8`, `image/svg+xml`, …), size, hash and bytes (`"bytes":false`: the hash alone); `pending` where it is not drawn yet (what is there is the last one drawn, or nothing: ask again), `sharp` where it was drawn for speed and a finer one can be had |
| `{"op":"at","x":…,"y":…,"time":…}` | the node that drew the pixel, and those bearing on it there |
| `{"op":"space","of":…,"time":…}` | where a document draws each node at a moment: its box in the picture's units at scale 1, and the properties a move (`moves`: x, y) and a resize (`sizes`: width, height) write, each a number property or a component of a vector one (`at/0`), by the amount the box moves or grows; `null` where the node is not moved or resized by hand |
| `{"op":"space","of":…,"time":…,"dimensions":3}` | where a world puts each node in three dimensions at a moment (the facet `world`): `position` (three numbers), `rotation` (a unit quaternion x, y, z, w), `size` along the node's own axes, `colour` (red, green, blue in 0…1, or `null`), the `shape` an editor draws (`box`, `sphere`, `cylinder`, `plane`), and the properties a move (`moves`: a vector), a turn (`turns`: a rotation) and a resize (`sizes`: a scale, a number or a vector, written times the size's change) write; `null` where not by hand |
| `{"op":"place","of":…,"at":…,"position":…,"rotation":…,"size":…}` | not a facet but the session's own request over one: a world's node put at a place, turn and size (any of the three). The node's placement names the properties; the session sends their writes as the asker's requests, each decided and recorded, more than one in a transaction (one batch, one undo). A resize writes the scale times the size's change. A part not written by hand is `refused`, and a node the world does not place is `not-found`, both with ways out. The 3D viewport editor and the 3D designer place nodes this way, and so does an agent |
| `{"op":"diff","from":{…},"to":{…}}` | what differs from one state of its sources to another (`from`, `to`: texts by path, one not given as it is now; `to` none: now), found from the two states' structure and properties alone, so every domain's is the same: each change's `address` and `change` — `added`, `removed`, `retyped` (`before`, `after` the kinds), `moved` (`before`, `after` `{parent, index}`: into another parent, or the fewest out of their siblings' order), `changed` (a `property`, its values before and after, `null` where it had none); `at`, `limit`, `cursor`; `count`, and `whole` while both states were read whole |
| `{"op":"assets"}` | the assets it holds or uses: `id` (what a reference names), `kind`, `label`, `hash` (`sha256:…`), `origin`, `license` (`null` where not known), `uses` (the assets it is made from), `used_by` (its nodes that use it); `id`, `at` (used at or under a node), `q`, `limit`, `cursor`. `preview` with `"asset":…` draws an asset's picture |

With the facet `reach`, the place a write reaches (`Design::place_of`) names the stretch of the node's time and the area of it the write touches, before and after (a clip moved, a box resized): claims on other stretches and areas of the same node stand beside it (claim units).

The facets only read: a change is always an operation of the subject's catalog, so an editor's edit and an agent's request are decided, recorded and undone alike. A facet the subject lacks is `not-found`, naming those it has.

**Who asks** is the request's `actor` (`kind:name`), else the session's own; it holds for every request, the session's own (`claim`, `point`, `begin`, `approve`, …) as a subject's operation. A name is taken for what it says where the connection proves none, and never raises: a person asks over their own connection (a session whose actor is a person names anyone; one that is not names no person, `refused`), and a connection proven by a key (`meng.agent.remote`) asks as itself (`refused` to another name). A transaction is its asker's: another's writes do not join it, and another does not end it. Asking *about* someone is `of` (`log`, `presence`), never `actor`.

Anything else is a subject's operation by its whole name (`world.observe`), decided before it runs: what a person must agree to ends in `needs-answer`, what the policy refuses is `refused` and does not run. An operation whose effect is what it runs (`delegated`: a node's action, a verb) is decided as a reading here and each effect it runs is decided where it runs; the request carries the session's decision for that (`Request::may_run`), which ends the answer as the operation's own decision would — `refused`, or `needs-answer` with an approval queued once a request where the session keeps them, run when answered yes or approved — so a subject that also decides by an access of its own applies the stricter of the two.

## 4. A subject

A name, the interface its operations speak (`meng.world@0.1`), a catalog (`<product>.ops.xdef.ts`: each operation's effect, parameters, cost, how it is undone, examples, `next`), a guide (what it is, its tasks), terms its content names, its state's hash, where its own record of changes stands, and what it can do:

| capability | |
|---|---|
| `observation` | a projection of its state designed for an agent |
| `budget` | … answered within a budget of bytes the request gives |
| `control` | operations that change it |
| `time` | steps, seeks, replays |
| `causes` | why its state is what it is, and who made each change |
| `provenance` | from what it puts out back to what made it |
| `preview` | a branch run ahead and compared, the state untouched |
| `history` | commits, branches, what was undone |

## 5. What is held (the cases)

Twelve properties, each a case or two in [meng.agent.cts](modules/cts/README.md): one source (the catalog is complete and stable), transactional (a preview leaves it, an undo returns), deterministic, output traced to its source, the actor recorded, authority first, reading pure (and within a budget), structured errors and causes explained, a guide that runs, every error with a way out, what was asked a fact, found by intent. A case needing a capability the subject does not have is *unsupported*: never a pass. A designed subject is also held to `meng.agent.design@1` (`declare_design`): the tree whole and by pages, every value of its type, every write its catalog's, a write and its inverse leaving its sources byte for byte, spans within the length, the same moment drawn the same, a pixel traced to its node, the facets read only as a reading is allowed. The suite carries a sample designed subject (`Poster`) to run it and to develop clients against.
