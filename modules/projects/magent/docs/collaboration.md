# Collaboration

Books that a process's sessions share, so that several participants, people and agents, work on the same subjects. A host gives its sessions the same books (`SessionOptions`). The requests are listed in [CONTRACT.md](../CONTRACT.md), section 3.

## Changes and undo

A subject says with its answer what a request changed (`Answer::changed`: an address, a property, set, insert, remove or move, the value) and the request that takes it back (`Answer::undo`). When the answer ends done, the session publishes them as one batch with a cursor each. A property set twice in a batch is one change with its last value. Two readers from one cursor read the same sequence; a book keeps the latest 4096, and a cursor older than that is answered `lost`.

`undo` takes back the asker's own last batch by sending its `undo` request as the asker's. It is refused, naming the other actor and the fact, when another has changed the same place since. A change is unreviewed until a person looks at it (`review`).

## Transactions

`begin` opens one for the asker: its changes apply as they come and are held back from the book; `commit` publishes them as one batch with one undo; `discard` takes them back in reverse. A person writing one of its places meanwhile takes it over, and the agent is told why at its next request.

## Claims

`Claims` is a book of leases on parts: a path of words, one property of it, or it and everything inside, optionally limited to a stretch of its time and an area. Claims stand together unless parts meet and reaches overlap. While another holds a place, an agent's write there is refused with `held_by` and `retry_after`; a person's write takes an agent's claim over. A refused claimant is put in a waiting list, and a claim is renewed past `Claims::renew_limit` (30 s) only while no one waits. A gesture's lease is `Claims::gesture_seconds` (2 s).

## Presence and acts

`Presence` has one entry a participant: the pointer (a subject, an address, a place in that address's own space, a moment, what they are doing), the focus and the selection. A place is semantic, never a pixel. It holds nothing back and is in no history. A request that names an address moves an agent's pointer there.

`Acts` records what each participant did, one act a request: who, kind, targets, place, values before and after, outcome, start and end. `acts->on_act` tells a listener as an act begins and ends; nothing waits for it.

A person's presence and acts are theirs: a person reads anyone's; an agent reads a person's in development or once they agree.

## Remarks and reviews

A remark is content on a place, not an instruction. `annotate` begins or continues a thread on a node or a property; `annotations` lists threads; `resolve` is a person's. A remark follows its node through moves, removals and reinsertion, reaches an agent with its author, and is never guidance.

A review is a round of marks on one held version. `review.begin` keeps the changes' cursor. A mark is an annotation with what it asks (change, question, keep), a box and ink in fractions of the node's box, and pictures. A draft holds nothing and is its author's alone. `review.submit` hands all marks over at once, each with what happened at its place since. A mark to be kept holds its place until resolved, one taken (`review.take`) until `review.done`; a write there is refused with who, which mark and the ways out.

## Seats and pace

A running subject offers seats (`Subject::seats`): an entity or a player's slot, open to whom the game says. A seat is a claim of its own kind: the whole part, one sitter, kept while renewed, never meeting an edit (`seats`, `sit`, `leave`). The world steps at its pace: `live`, `lockstep` or `turns`; `Gate` says when the next step is taken and at which step an action takes effect. `Inputs` keeps actions by step, so the world plays again bit for bit without its sitters.

## Recording work

`Recorder` keeps a session's work as `requests@1` JSON lines: each file's hash at the start, then each request that changed something, with the hashes it left, and each act that changed nothing. `replayed` plays the record on a copy and names the first step and file that differ. A record from elsewhere is checked: hashes must be `sha256:` and 64 hex digits, paths must be inside the project.
