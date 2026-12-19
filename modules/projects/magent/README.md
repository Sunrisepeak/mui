# magent

The agent kernel every program of the system is a subject of: one operation catalog served as a command line, MCP and a protocol, decided by openas.

A program states what it can do once, as data. magent serves that to people and agents alike, decides each request before it runs, and answers it the same way whichever entry it came through.

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| **One catalog, three entries**: a command line, MCP and the protocol, no tool code per program | stable | [host_test](tests/host_test.cpp) |
| **Decided before it runs**: by the operation's effect, the actor and the session (openas) | stable | [policy_test](modules/control/tests/policy_test.cpp) |
| **Served at the owner's safe point**: no request touches the owner's state from another thread | stable | [endpoint_test](tests/endpoint_test.cpp) |
| **No skill needed**: `describe` and `find` answer from the catalog; every error carries its ways out | stable | [subject_test](tests/subject_test.cpp) |
| **One suite for every subject**: the eight native properties, for an interface, a world, a stage or a frame | stable | [contract_test](modules/cts/tests/contract_test.cpp) |

## Start

```toml
[dependencies]
meng.agent = { git = "https://github.com/meng-engine/magent", rev = "…" }  # import meng.agent;
```

A subject, `Counter`, asked over the protocol and from a command line:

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

magent is the surface itself: a program's subjects (`meng::agent::Subject`) are found, described and operated through its endpoint, and the kernel's own requests (`subjects`, `describe`, `find`, `log`) answer for every subject alike. Contract: [CONTRACT.md](CONTRACT.md). In depth: [docs/kernel.md](docs/kernel.md).

## Packages

| Package | Label | What it is |
|---|---|---|
| `meng.agent` | stable | The kernel: endpoints, the envelope, sessions, subjects, history, replay; the command line and MCP |
| [meng.agent.control](modules/control) | stable | Operations, catalogs, openas policy: what a subject's owner needs without the kernel |
| [meng.agent.cts](modules/cts) | stable | The agent contract's suite |
| [magent-devtools](tools/devtools) | stable | This repository's checks |

A catalog is data (`<product>.ops.xdef.ts`); mlibs' `ops-gen` turns it into a subject's table.

## Status

Stable. Next, in [STATUS.md](STATUS.md): the catalog format and the subject contract proposed to openas, an example, a benchmark.

### Known limitations

- **Causes across subjects** (foundation): each subject keeps its own record of causes; a record they share is owed.
- **Previews and transactions** (foundation): a subject's own today (omui's interface); the kernel's form waits for a second consumer.

## In the system

Layer 0, beside [mlibs](https://github.com/meng-engine/mlibs): under every engine, knowing none of them. Used by mrender, hanim, omui, meng, Meng Studio, oweb and gongfu.

## Licence

Apache-2.0.
