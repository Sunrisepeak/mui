# magent

The agent kernel every program of the system is a subject of: one operation catalog served as a command line, MCP and a protocol, decided by openas.

No picture: a kernel and its suite, nothing drawn.

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| One operation through three entries: the same request over the protocol, from a command line and from an MCP client is decided, run, recorded and answered alike; no tool code is written per program | stable | [host_test](tests/host_test.cpp) |
| No request reaches the owner's state from another thread: connections are read in the background and served at the owner's safe point (`pump`) | stable | [endpoint_test](tests/endpoint_test.cpp), [session_test](tests/session_test.cpp) |
| An agent needs no skill to begin: `subjects`, `describe` and `find` answer from the catalogs' own data, and every error carries its ways out | stable | [subject_test](tests/subject_test.cpp) |
| Nothing reaches a subject undecided: each operation is decided by its declared effect, the actor and the session (openas) before it runs | stable | [policy_test](modules/control/tests/policy_test.cpp), [context_test](modules/control/tests/context_test.cpp) |
| The eight native properties are cases any subject runs, the same suite for an interface, a world, an animation stage and a renderer's frame | stable | [contract_test](modules/cts/tests/contract_test.cpp), [cts_test](modules/cts/tests/cts_test.cpp) |

## Start

```toml
[dependencies]
meng.agent = { git = "https://github.com/meng-engine/magent", rev = "…" }  # the commit the train names; `import meng.agent;`
```

A subject (`Counter`, a count with `counter.read` and `counter.add` in its catalog) asked over the protocol and from a command line:

<!-- code: tests/host_test.cpp#readme -->
```cpp
Counter counter;
agent::SubjectSession session({&counter});
// The protocol itself.
const agent::Answered over_protocol = agent::answer_to(session, R"({"op":"counter.add","by":2})");
expect(over_protocol.finished && eq(over_protocol.exit_code, 0) && over_protocol.records.front().contains(R"("count":2)"));
// A command line.
std::ostringstream out, errors;
const std::array arguments{std::string_view("counter.add"), std::string_view("--by"), std::string_view("2")};
expect(eq(agent::command_line(session, arguments, out, errors), 0)) << errors.str();
expect(out.str().contains(R"("count":4)") && out.str().contains(R"("kind":"result")")) << out.str();
```

## Agent surface

magent is the surface itself: a program's subjects (`meng::agent::Subject`) are found, described and operated through its endpoint, and a program with a catalog gets its command line and its MCP tools from it (`:host`). The kernel's own requests (`subjects`, `describe`, `find`, `log`) are answered for every subject alike; magent has no subject of its own. Contract: [CONTRACT.md](CONTRACT.md); in depth: [docs/kernel.md](docs/kernel.md).

## Packages

| Package | Label | What it is |
|---|---|---|
| `meng.agent` (`import meng.agent;`) | stable | The kernel: endpoints, the envelope, sessions, subjects, history, replay, facts, claims, and the tool entries (a command line, MCP); feature `session` for a session's own data |
| [meng.agent.control](modules/control) | stable | Operations and catalog entries, invocations, openas policy and authority: what a subject's owner needs without the kernel (omui's core carries it alone) |
| [meng.agent.cts](modules/cts) | stable | The agent contract's suite: the eight native properties, run by each subject's own tests |
| [devtools](tools/devtools) | stable | `magent-devtools`: this repository's checks |

The package names take the system's namespace (`meng`); the repository is magent. An operation catalog is data (`<product>.ops.xdef.ts`, the kind `ops`) that mlibs' `ops-gen` (`mlibs.ops`) turns into a subject's table; the model it speaks is [openas](https://github.com/openlifa/openas)'s.

## Status

Stable: the kernel, control and the suite. What is next is in [STATUS.md](STATUS.md): the catalog format and the subject contract proposed to openas, an example of its own, a benchmark.

### Known limitations

- **Causes across subjects** (foundation): each subject keeps its own record of causes (the interface's journal, a field of matter's record); a record shared between subjects is owed.
- **Previews and transactions** (foundation): they are a subject's own today (omui's interface); the kernel's shared form waits for a second consumer.

## In the system

Layer 0, beside mlibs: the agent kernel under every engine (D-173). Depends on [mlibs](https://github.com/meng-engine/mlibs) (utils, json) and openas; no renderer, animation, UI or game. Used by [mrender](https://github.com/meng-engine/mrender) (the frame), [hanim](https://github.com/Sunrisepeak/hanim) (the animation stage), [omui](https://github.com/meng-engine/omui), [meng](https://github.com/meng-engine/meng), [Meng Studio](https://github.com/meng-engine/mstudio), [oweb](https://github.com/meng-engine/oweb), [gongfu](https://github.com/meng-engine/gongfu) and the works.

## Licence

Apache-2.0 (`LICENSE`).
