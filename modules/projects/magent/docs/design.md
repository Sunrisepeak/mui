# Design

## The problem

Every engine of a system holds state that people and agents need to see and change: an interface, a world, an animation stage, a renderer's frame. If each engine invents its own endpoint, request format, permission check and record, an agent has to learn each one, and authority has gaps between them. The kernel does this once, below every engine.

## The model

```
 command line      MCP client       local connection      WebSocket + Noise
        \              |                   |                    /
         +------ one request, one envelope (openas records) -----+
                                   |
      session: who asks -> decided (access) -> subject -> facts, changes, acts
                                   |
        interface        world        animation stage        frame
                        (subjects: state, catalog, capabilities)
```

A program says once, as data, what it can do: a catalog of operations, each with its effect, parameters, how it is undone and examples. A `Subject` carries the catalog and the state. A session is a connection's conversation with a process's subjects.

## Core contracts

| Contract | Where |
|---|---|
| The page every subject and client can count on: requests, records, exit codes, error codes | [CONTRACT.md](../CONTRACT.md), held by `contract_test` |
| `Endpoint`, envelope, `Subject`, `SubjectSession`, facts | package `meng.agent` (`src/`); [requests.md](requests.md) |
| `Access`, policy, sessions, grants, levels, catalog entries | package `meng.agent.control`; [authority.md](authority.md) |
| Books of changes, claims, presence, approvals, remarks | `meng.agent`; [collaboration.md](collaboration.md) |
| `meng.agent.design@1`, history, replay, designs over files | `meng.agent`, features `documents` and `code`; [design-service.md](design-service.md) |
| The remote authority | feature `remote`; [remote.md](remote.md) |
| The properties a subject is held to | package `meng.agent.cts`; [suite.md](suite.md) |

## Decisions

| Decision | Reason | Not taken |
|---|---|---|
| The model of actors, effects, envelopes and authorisation is openas's | one model that a program outside the system can also implement | a model of the kernel's own |
| One catalog serves the command line, MCP and the protocol | an operation decides, runs and is recorded alike whichever way it is asked | tool code per program |
| Requests are served at the owner's safe point (`pump()`) | no request reaches the owner's state from another thread; no request enters a loop over cells, pixels or samples | locks around the owner's state |
| Each operation is decided before it runs; a refusal is an answer | authority cannot be skipped by a subject | checks inside each operation |
| Every error carries its ways out; guidance is the catalog's own data | an agent with nothing but the endpoint can begin and recover | a separate manual or skill |
| Search is by the words present, in whole numbers | the same answer on every machine; no model in the kernel | a learnt ranking |
| A design's facets only read; a change is an operation | one write path: an editor's edit and an agent's request are decided, recorded and undone alike | a write API beside the catalog |
| `control` and `cts` are packages of their own | a subject's owner needs operations and policy without a transport; the kernel carries no test framework | one package |
| A new capability arrives with its second consumer and its cases | the contract stays small and checked | speculative interfaces |

## Bounds

- Layer 0, beside mlibs. `meng.agent` never depends on an engine or an interface (lint closure: omui, meng, hanim, mrender, gongfu).
- The kernel draws nothing and knows no domain. A picture is a format and bytes.
- The kernel has no model and learns nothing.
- Running a change ahead and comparing (`preview`) is each subject's own.
- Why a state is what it is (`causes`) is kept by each subject; no record of causes is shared between subjects.
- Without an `Access`, nothing decides: a host that wants authority gives one.
