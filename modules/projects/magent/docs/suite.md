# The conformance suite

Package [meng.agent.cts](../modules/cts) holds a subject to the contract, through the same session an agent has, on [mlibs.cts](https://github.com/meng-engine/mlibs): each case passed, failed or unsupported. The suite knows no subject's operations. A subject's owner gives it a probe: how one is made, in the same first state each time, and which requests show each property.

## The twelve properties

| # | Property | Cases | Needs | Checks |
|---|---|---|---|---|
| 1 | One source | `agent.catalog.complete`, `.stable` | | every operation is in the catalog with its effect and undo; `describe` and the listing agree; two instances answer byte for byte |
| 2 | Transactional | `agent.preview.untouched`, `agent.undo.returns` | preview; control and history or time | a preview leaves the state hash; a change taken back restores it |
| 3 | Deterministic | `agent.time.replays` | time | the same requests on two give the same answers and hashes |
| 4 | Traced to source | `agent.source.chain` | provenance | an output has a chain to what made it |
| 5 | Actor in the model | `agent.actor.recorded`, `.asked` | control, causes | a change names its actor; no one speaks as a person over an agent's session |
| 6 | Authority first | `agent.authority.first` | | a refused request did not run; allowed, it runs |
| 7 | Observation for an agent | `agent.read.pure`, `agent.observe.budget` | observation, budget | a reading leaves the hash and repeats; a budget is kept |
| 8 | Working details | `agent.errors.structured`, `agent.causes.explained` | ; control, causes | errors are records with a code; a change's cause is explained |
| 9 | Guides itself | `agent.guide.runs` | | every task runs as written; no example is `invalid-argument`; `next` runs |
| 10 | A way out | `agent.errors.next` | | each error carries requests to send, and they run |
| 11 | Asked is a fact | `agent.log.fact` | | failures and changes are numbered facts |
| 12 | Found by intent | `agent.find.own` | | `find` leads to operations, tasks and content by their words |

- A case whose needs the subject's `capabilities()` lack does not run and never counts as passed. A runner may require a capability (`Policy::required`).
- A capability claimed with no request in the probe fails its cases.
- A catalog's tasks are its interface's: they name no node or place only one application has.
- Each subject runs the suite in its own tests (lint `agent-surface`).

## Sources (`meng.agent.sources@1`)

`declare_sources` holds a domain's `Sources`: it reads the same twice; its own texts are no change; an edit is shown and taken back to the same texts and state; what does not read is refused with nothing changed; the same texts give the same state.

## Participants (`meng.agent.participant@1`)

`declare_participant` holds a subject that offers seats: `participant.seats`, `.player`, `.npc`, `.developer`, `.one.book`, `.lockstep`, `.replay`. A player's seat is one person's at a time; an agents-only seat refuses a person; what a character senses is not what a player is shown; an agent's claim keeps another agent out and a person takes it over; under lockstep a step waits for every occupied seat; the episode replays to the same bits with no one seated.

## Designs (`meng.agent.design@1`)

`declare_design` holds a `DesignSubject`, cases `<subject>/design.<case>`:

| Cases | Checks |
|---|---|
| `describe` | the protocol and facets are given |
| `tree.walk`, `.pages`, `.filter` | every address once; pages and kind filters give the same nodes |
| `props.types`, `props.writes` | values have their type; every write is a catalog operation with one value place |
| `structure.changes`, `write.path`, `write.inverse` | insert, move, remove and writes are recorded and taken back to the same bytes |
| `changes.follow` | two readers read the same changes; `undo` restores the sources |
| `time.spans`, `preview.same`, `at.drawn` | spans within the length; the same moment, the same bytes; a pixel names its node |
| `read.decided`, `write.asked` | reads follow access; a write asked first changes nothing until answered yes |

`Poster`, a sample designed subject (shapes on layers over time), holds every case and is what clients are developed against.
