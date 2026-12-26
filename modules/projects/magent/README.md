# magent

The agent kernel every program of the system is a subject of: one operation catalog served as a command line, MCP and a protocol, decided by openas.

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| **One catalog, three entries**: a command line, MCP and the protocol, no tool code per program | stable | [host_test](tests/host_test.cpp) |
| **Decided before it runs**: by the operation's effect, the actor and the session (openas) | stable | [policy_test](modules/control/tests/policy_test.cpp) |
| **Served at the owner's safe point**: no request touches the owner's state from another thread | stable | [endpoint_test](tests/endpoint_test.cpp) |
| **No skill needed**: `describe` and `find` answer from the catalog; every error carries its ways out | stable | [subject_test](tests/subject_test.cpp) |
| **One suite for every subject**: the same native properties for an interface, a world, a stage or a frame | stable | [contract_test](modules/cts/tests/contract_test.cpp) |
| **Any domain read alike**: a designed subject's structure, properties, time and pictures, also from another process | preview | [design_test](modules/cts/tests/design_test.cpp), [proxy_test](modules/cts/tests/proxy_test.cpp) |

## Start

```toml
[dependencies]
meng.agent = { git = "https://github.com/meng-engine/magent", rev = "…", features = ["host"] }  # import meng.agent; host: the command line and MCP
```

A subject asked over the protocol and from a command line gives the same answer: [host_test](tests/host_test.cpp) (`readme`).

## Layout

| Directory | What it holds |
|---|---|
| [src](src) | `meng.agent`: endpoint, sessions, subjects, shared books, history; features `host`, `session`, `remote`, `documents`, `code` |
| [modules](modules) | [control](modules/control): operations and authority; [cts](modules/cts): the contract's suite |
| [tools](tools) | `magent-devtools`, this repository's checks |
| [docs](docs/README.md) | the design and the topics; the contract on one page is [CONTRACT.md](CONTRACT.md) |

## Agent surface

magent is the surface: a program's subjects are found (`subjects`, `find`), described and operated through its endpoint; each operation is decided first and recorded (`log`, `changes`, `acts`), with `begin`, `commit` and `undo`.

## Status

Stable. Open tasks: [STATUS.md](STATUS.md). More limitations: [docs/status.md](docs/status.md).

### Known limitations

- **Causes across subjects** (foundation): each subject keeps its own record of causes; no record is shared.
- **Previews** (foundation): running a change ahead and comparing is each subject's own.

## In the system

Layer 0, beside [mlibs](https://github.com/meng-engine/mlibs): under every engine, knowing none; used by mrender, hanim, omui, meng, Meng Studio, oweb and gongfu. Apache-2.0.
