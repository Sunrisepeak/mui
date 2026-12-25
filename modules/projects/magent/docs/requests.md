# Requests

The wire form (records, exit codes, error codes, the session's own requests) is [CONTRACT.md](../CONTRACT.md). This page is the kernel's side of it.

## Endpoint

A program is found at a local connection named after it (a Unix socket, a named pipe), with a descriptor `<name>.endpoint.xdef.json` beside it: its application and the interface its sessions speak. It can also listen on the machine's loopback behind a secret, for a device's forwarded endpoint. One `Session` is made a connection.

```cpp
agent::Endpoint endpoint({.name = "sandbox", .app = "org.example.sandbox", .interface_name = "example.world@1",
                          .session = [&] { return std::make_unique<WorldSession>(world); }});
endpoint.start();
while (running) {
    world.step();        // the owner's work
    endpoint.pump();     // requests, at a step's boundary: the state may be touched here
}
```

Connections are read on background threads. `pump` serves what has arrived on the thread that calls it. With `EndpointOptions::per_connection` a pump serves at most that many requests of each connection, in order, so no agent starves another.

The lines are the session's. `SubjectSession` speaks the kernel's envelope for any subjects; an interface may speak its own tree protocol through a session of its own.

## Subjects and sessions

A `Subject` says its name, the interface its operations speak, what it can do, its catalog and its state's hash. A `SubjectSession` is a connection's conversation with a process's subjects.

```cpp
class World final : public agent::Subject { /* name, interface, capabilities, operations, state_hash, operate */ };
World world;
agent::Endpoint endpoint({.name = "sandbox", .session = [&] { return std::make_unique<agent::SubjectSession>(std::vector<agent::Subject*>{&world}, options); }});
// {"op":"subjects"}   {"op":"describe","subject":"world"}   {"op":"world.observe","re":1}
```

- **Disclosed in tiers**: `subjects` (who is here), `describe` a subject (what it is, its tasks, a line an operation), `describe` an operation (whole, with examples), `"detail":"full"` (the catalog's listing).
- **Carried catalogs** (`SessionOptions::carried`): subjects a program reaches elsewhere are listed apart, with the command that reaches each; a request of theirs is answered with that command and runs nowhere.
- **Waking** (`SessionOptions::wake`): for an operation no subject has, a host may activate what declares it, and the operation is looked for again.
- **Delegated operations** carry the session's decision of each effect they run (`Request::may_run`).
- **Who asks** is the request's `actor`, else the session's own; the rules are in the contract, section 3.

## Guidance

- `subjects`, then `describe`: the tasks are requests to send as they are. They are the catalog's data (`doc`, `tasks`, `examples`).
- `find` answers operations, tasks and the content a subject names (`Subject::terms()`) that have the words. Words match as written, lowercased and without endings; a word in a name weighs most. Nothing found is answered with where to look.
- An argument `{"$last": "/json/pointer"}` takes a value from the conversation's latest answer.
- A success carries `next` from the catalog: the reading that shows what was done.
- Every error carries `next`: a wrong name leads to the nearest names; a missing argument to the operation whole with an example; a question to the same request with the answer; a refusal to what else the subject can do.

## Facts

Every operation that changes something and every failed request is one numbered fact: who, of which subject, the request, how it ended and why, and the decision's basis where an access decides. The result carries the number; the log line and the trace instant are readings of the same record. `log` answers the records; reading another actor's is itself a fact. A subject with a record of its own says where a change is in it (`Subject::recorded_at()`).

A session has its own book unless the host gives several the same one (`SessionOptions::facts`); `Facts::kept_in` keeps a book in a file across runs.

The book is a hash chain. `chain` answers its head, the links from a place, and with `verify` whether every line matches its link and the head: a line altered, moved, removed or added is found at its place. `verify_book` checks a file against a head kept elsewhere; `Facts::copy_to` writes that file. A chain alone can be remade whole by its writer; a head signed and kept by another party finds that ([remote.md](remote.md)).

## Command line and MCP

The feature `host` adds two entries to the same session, with the command tree made from the catalogs by `mcpplibs.cmdline`.

```cpp
agent::SubjectSession session({&world});
return agent::command_line(session, arguments, std::cout, std::cerr);   // tool world.act --at '[3,4]'
return agent::serve_mcp(session, std::cin, std::cout, {.name = "world"}); // tool mcp
```

- An operation's dotted name is its path in the tree. `counter.add --by 2`, `counter.add by=2` and `--request '{…}'` are the same request.
- The records are printed a line each; the exit code is the result's.
- `serve_mcp` answers JSON-RPC a line at a time: `tools/list` is the session's requests and every operation with the catalog's schemas; `tools/call` sends the same request.
- `--help`, `--version`, `--agent-skill-doc` and `--agent-skill-check` belong to the tree.

A program without the feature links no command-line library.

## Recorded sessions

The feature `session` (module `meng.agent.session`) keeps sessions as data: a header and timestamped entries, a JSON object a line (`<name>.session.xdef.jsonl`), ordered by time, sought by binary search, sliced, merged, read back byte for byte. What an entry means is its kind's business.

```cpp
import meng.agent.session;

meng::agent::session::Session s;
s.header.app = "org.example.notes";
s.add(0.5, "act", R"({"node":"main/save","action":"activate"})");
s.save("bug.session.xdef.jsonl");
```
