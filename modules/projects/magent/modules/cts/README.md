# meng.agent.cts

The agent contract's conformance suite (D-174): the eight native properties, and the norms over them that let an agent begin with nothing but the endpoint (D-186), as cases, run on any subject of [meng.agent](../..) through the same session an agent has — an interface, a game, an animation stage, a field. On [mlibs.cts](../../../../base/cts): every case passed, failed or unsupported.

The suite knows no subject's operations. A subject's owner hands it a **probe**: how one is made (the same first state each time), and which of its requests show each property.

```cpp
import meng.agent.cts;
namespace contract = meng::agent::cts;

const contract::Probe probe{
    .make = [] { return std::make_unique<Game>(first_state()); },
    .read = R"({"op":"world.observe"})",
    .change = R"({"op":"world.step","steps":3})",
    .preview = R"({"op":"world.branch","steps":30})",
    .script = {R"({"op":"world.act","axis":[1]})", R"({"op":"world.step","steps":40})"},
};
contract::declare(probe, {.subject = "meng.runtime"});   // mtest's cases: meng.runtime/agent.read.pure, …
expect(contract::unsupported(game.capabilities()) == std::vector<std::string>{"agent.source.chain"});   // what it lacks, pinned
```

| # | Property | Case | Needs | Checks |
|---|---|---|---|---|
| 1 | One source | `agent.catalog.complete` | — | What it can do is its catalog: every operation addressed under the subject, with what it does, its effect and (when it can be taken back) how; `describe` gives the same, briefly and whole; the listing has each |
| 1 | | `agent.catalog.stable` | — | Made twice: the same state hash, the same answers byte for byte; asked again, the same |
| 2 | Transactional | `agent.preview.untouched` | preview | After a preview the state hash is the one before |
| 2 | | `agent.undo.returns` | control, and history or time | A change changes the hash; taken back — undone, or sought to before it — it is the one before |
| 3 | Deterministic | `agent.time.replays` | time | The same requests on two: the same answers and the same hash after each |
| 4 | Output traced to its source | `agent.source.chain` | provenance | From something it put out, a chain that is not empty |
| 5 | The actor in the model | `agent.actor.recorded` | control, causes | The record of a change names the session's actor |
| 5 | | `agent.actor.asked` | — | A request's `actor` is who asks: what it selects is that one's, and a transaction it begins is its own to end; a person named over an agent's session is `refused` with a way on, nothing said as them; with control, a change asked in another's name over a connection held to observing is `refused` and does not run |
| 6 | Authority at the core | `agent.authority.first` | — | A request the policy refuses is answered `refused`, with no data, and did not run (the hash); allowed, the same request runs |
| 7 | Observation made for an agent | `agent.read.pure` | observation | A reading is declared a read, leaves the hash, and repeats |
| 7 | | `agent.observe.budget` | observation, budget | Asked within a budget, the answer is within it |
| 8 | The working details | `agent.errors.structured` | — | An unknown operation is `not-found`, a line that is no request `invalid-argument`; each says what is wrong, in records that echo `re` and end in a result; the state untouched |
| 8 | | `agent.causes.explained` | control, causes | A change on record is explained by a chain that is not empty; explaining changes nothing |
| 9 | It guides itself (D-186) | `agent.guide.runs` | — | It says what it is and has tasks to begin with (its catalog's `doc` and `tasks`), and `describe` gives them; every task, on a subject as it is made (with the subjects the probe gives beside it, `beside`: a step naming another catalog's operation runs on them), runs step by step as written; an operation that needs arguments shows a request of it, and no example is answered `invalid-argument`; what follows an operation (`next`) is a request of the catalog, and those the probe's change is answered with run as given |
| 10 | Every error carries a way out (D-186) | `agent.errors.next` | — | A line that is no request, a subject that is not here, each operation's name a letter short, each operation sent without what it needs: the error carries `next` — each way with why and a request; a session's own request (`describe`, `subjects`) runs as given, any other is a request of the catalog; a name a letter short is led to the name; the state untouched |
| 11 | What was asked is a fact (D-186) | `agent.log.fact` | — | A request that failed and (with control) a change are each answered with a number (`fact`, with the result) and are on record under it (`log`): what was asked, how it ended, who asked — the session's actor; a reading that answers is no fact; asked for what failed, or what came after a number, the record answers that; asked again, the same; the state untouched; of a subject that explains its changes, the change's fact says where the subject's own record has it (`at`), and what `explain` answers has the same place |
| 12 | Found by intent (D-186) | `agent.find.own` | — | `find` with an operation's own summary has the operation among the first three, and a task's summary the task; each thing found has a line and requests; what its content names (`terms()`, the first eight) is found by name and leads to a request of the catalog; words nothing has are answered with nothing found and where to look, each of which runs; `find` without `q` is `invalid-argument` with a way out; the state untouched |

- **A task runs on the probe's subject**: a catalog's tasks are its interface's — what any subject speaking it can be asked — so they name no node, handle or place only one application has; a step takes such a value from the answer before it (`{"$last": pointer}`).
- **Unsupported comes from the subject alone**: a case whose needs its `capabilities()` lack does not run, and is never counted as passed. A runner may require a capability (`Policy::required`): then its absence fails.
- **A claim not shown fails**: a subject that says it has a capability whose probe names no request for it fails that capability's cases.
- **A design adapter's contract** (`meng.agent.sources@1`, `declare_sources`): what a domain's `Sources` must do for Live Design's history and a `Workspace` to hold them (D-160, D-204):
  - read the same twice;
  - take its own texts back as no change;
  - show an edit, and take it back to the texts and state before;
  - refuse what does not read, saying why, with nothing changed;
  - give the same state from the same texts.

  An adapter's probe gives how to make it, an edit that reads and one that does not. A `Workspace` keeps the contract itself.
- **Each subject runs it in its own tests** — the suite is here with the contract's owner; a package that is a subject registers its probe (lint `agent-surface`).

Its own package so that the kernel carries no test framework.

```sh
mcpp test -p meng.agent.cts
```

## Participants (`meng.agent.participant@1`)

`declare_participant` holds a subject that offers seats to the world plan's three presets (§4) through the kernel alone — a player's seat, a character's (`npc`: what it senses, agents alone) and a developer's edit claim: `<subject>/participant.<case>`. The probe names the seats, the requests that act and look from a seat (`{"$address":{}}` where the seat goes), a step, a place to claim and a write there, and the request that plays the episode again.

| Case | Needs | Checks |
|---|---|---|
| `participant.seats` | — | `seats` lists the player's seat (view `player`) and the character's (view `senses`, agents alone) |
| `participant.player` | — | A person sits and acts; a second does not share the seat or act from it; the action is on record as the person's; left, the other sits |
| `participant.npc` | — | A person may not sit where agents alone may; an agent sits and acts through the same request; what it senses is not what a player is shown |
| `participant.developer` | developer | An agent's claim keeps another agent's write there waiting; a person's write takes it over |
| `participant.one.book` | developer | The seats and the claim are one book's (kinds `seat` and `edit`); the three are one book of facts |
| `participant.lockstep` | lockstep | Under the pace lockstep a step waits until every occupied seat has acted, then steps |
| `participant.replay` | replay | The episode played again, no one seated: the same bits |

## The design service (`meng.agent.design@1`)

`declare_design` holds a designed subject (`DesignSubject`) to the facets a generic editor and an agent read, through the same session: `<subject>/design.<case>`.

| Case | Needs | Checks |
|---|---|---|
| `design.describe` | — | `subjects` and `describe` give the protocol and the facets it has |
| `design.tree.walk` | structure | The whole tree: every address once, each with a kind, children as counted, parents that are nodes |
| `design.tree.pages` | structure | A page at a time by the cursor: the same nodes in the same order |
| `design.tree.filter` | structure | Filtered by kind: those nodes, all of them |
| `design.props.types` | structure, properties | Every property's type is the protocol's and its value is of it |
| `design.props.writes` | structure, properties, operations | Every write (and every kind's insert, remove, move, duplicate) is an operation of its catalog that changes something, with one place for the value |
| `design.structure.changes` | structure, operations | A kind's insert, duplicate, remove and move done on a node: told by the new or old address, undone to the sources byte for byte. A `remove` may take what stands on the node too: the node asked is told first, every node gone from its holder is told `remove`, none told that did not go |
| `design.write.path` | properties, operations | The probe's write, filled and sent: done, the property has the value, on record as its operation |
| `design.write.inverse` | properties, operations, sources | The write and the value before written back: its sources byte for byte as they were |
| `design.changes.follow` | properties, operations, sources | The write is a change at its address and property; two readers from one cursor read the same changes; from its cursor nothing is read twice; another participant has nothing to take back; the writer's `undo` restores the sources byte for byte |
| `design.time.spans` | time, structure | Spans are nodes and run within the length |
| `design.preview.same` | preview | The same moment twice: the same bytes |
| `design.at.drawn` | preview | The probe's pixel: the node that drew it |
| `design.read.decided` | structure | Nothing allowed: the tree refused; reading allowed: answered, a write refused |
| `design.write.asked` | properties | A write its person is asked about first ends `needs-answer` with nothing changed — a delegated one too (`Request::may_run`) — and runs answered yes |

`Poster`, the suite's sample designed subject — shapes on layers, each shown for a span of time, its source one canonical text — holds every case (`design_test`), and is what clients such as Meng Studio's generic editors are developed against before a real domain joins.
