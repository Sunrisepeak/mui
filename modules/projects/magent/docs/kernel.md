# The kernel in depth

The agent kernel (D-173): what [openas](https://github.com/openlifa/openas)'s model needs inside a process, for any subject — an interface, a world, an animation stage, a renderer's frame. It is below every engine, so a simulation, a renderer or a game with no interface is found, observed and operated the way an application with one is. It knows neither the interface nor a game; authority (policy, sessions, `decide`) is [meng.agent.control](../modules/control)'s.

Six things every engine gives an agent from its data model on — state, observation, control, time, causes, identity and authority — reach the agent through here. What is here today:

| Part | |
|---|---|
| `:endpoint` | Where agents find a program and talk to it: a local connection named after the program (a Unix socket, a named pipe), a descriptor beside it (`<name>.endpoint.xdef.json`: its application, the interface its sessions speak), optionally this machine's loopback behind a secret (a device's endpoint, forwarded). Lines in, lines out; one `Session` a connection, made by the owner; served by `pump()` at the owner's safe point — a frame's boundary, a step's |
| `:envelope` | A request and its answer as records (openas §6): one JSON object a line with its `op`, a `re` echoed in every record, a person's `answer`; `data`, `notice`, `error` records and last a `result` with the exit code. The framing is the same for every subject |
| `:subject` | What an agent finds, observes and operates: a `Subject` says its name, the interface its operations speak, what it can do — observation (and within a budget), control, time, causes, the source of what it puts out, preview, history — and what it cannot, its catalog (`meng.agent.control`'s entries, from `<product>.ops.xdef.ts`), its state's hash. `SubjectSession` is a connection's conversation with a process's subjects, disclosed in tiers — `subjects` (who is here), `describe` a `subject` (what it is, the tasks to begin with — each step a request to send as it is — and names with a line each), an `operation` (one whole, with examples) or with `"detail":"full"` (the catalog's listing) — covers the catalogs a program carries of subjects it reaches elsewhere (`SessionOptions::carried`, a `CatalogSubject` each: a running application's `ui`, reached through `omui agent`) — listed apart, described and found with the command that reaches each (`through`), a request of theirs answered with that command and run nowhere — and decides every operation first (`meng.agent.control`): what a person must agree to ends in `needs-answer` until the request carries the answer, what is refused does not run. A request reaches its subject with who asks (`Request::actor`), as the session knows them, never as the line claims |
| `:history` | A subject's history as a design has one (D-151, D-160's L0 and L1; here for every domain): `History` — states as commits, each every source's text, on branches, with tags and pictures, in a directory its owner names, addressed by content (`objects/`, `commits/<id>.json`, `refs/heads`, `refs/tags`, `HEAD`); `merge_text`, three texts by whole lines; `Sources` — what is designed, to its history: the texts now, a way to put others in (with why: an edit, a switch, an undo), the state's hash; and `HistoryOperations` — `history`, `commit`, `branch`, `switch`, `revert`, `diff`, `merge`, `tag` over any `Sources`, answered as JSON, with the subject's own names in what an answer advises. Sources may come and go (a material a file): a merge keeps what each side added and what one side removed, and a commit can be answered by the sources it changed (`by_change`). One implementation: an interface's `design.history.*` verbs ([mstudio.designer](../../mstudio/designer)) are an adapter over it, and so are the material lab's `lab.*` ([meng.matter.lab](../../meng/kernel/matter/lab)). `Workspace` holds several domains' `Sources` as one (D-204's composition): each mounted under a name, its paths under it (`ui/main.ts`, `animation/rise.animation.xdef.json`); it is `Sources` itself, so one history commits, branches and goes back across every domain, and a refusal in one domain puts the others back as they were |
| `:design` | A designed subject's facets (`meng.agent.design@1`, D-338, D-343): what a generic editor, an agent or a test reads of any domain's design without knowing the domain. `Design` gives, of the six facets it says it has (`Facets`: sources, operations, structure, properties, preview, time), a tree of addressed nodes (`children`) and its kinds with the requests that insert, remove and move them, each node's typed properties (`DesignProperty`: a value as JSON, a unit, bounds, and `write`, the request of the subject's own catalog that sets it with `{"$value":{}}` where the value goes), its time (`DesignTime`: length, rate, markers, spans), a moment as a picture (`Picture`: a format and bytes, so the kernel knows no renderer) and what drew a pixel of it (`at`). `DesignSubject` is a `Subject` that is a `Design` (`Subject::design()`); `SubjectSession` answers `tree`, `props`, `time`, `preview` and `at` for it, each decided as a reading, with depth, filters, limits and cursors so that an agent reads what it needs. The facets only read: there is one write path, the catalog's operations (`fill` puts a value in a written request) |
| `:replay` | How a subject was designed, as data a release plays (G8, D-253; `replay@1`, this package's kind): a branch's steps oldest first, each every source's text then, its caption, who made it and its time on screen; `write_replay` keeps each text once by content (the same replay, the same bytes), `read_replay` names the first mistake at its line and JSON pointer. An interface's designer writes it (`design.history.export`, [mstudio.designer](../../mstudio/designer)); the application plays it in place (`generate.replay`, [omui.sdk](../../omui/sdk)) |
| `:facts` | What was asked of a process's subjects, as facts (D-186): `Fact` (a number, the subject, the operation, its effect, the actor, how it ended, the error's text, the request), `Facts` — a book of the latest, numbered from 1, each written to the log with its number as it is recorded; `line_of`, `json_of`: a fact as a line and as what `log` answers |
| `:claims` | Who holds which part of a subject while working on it (D-160's L4): `Claims`, a book of leases. A part is a path of words (`main/settings/notifications`, `materials/wood`) — itself, one property of it, or it and everything inside it; claims stand together unless they meet; the same actor asking again renews; a lease ends at its time. The clock is the owner's (passed in), and so is what a claim keeps others from doing: the interface's runtime refuses an agent's change to a part another holds and never holds a person ([omui.view](../../omui/view)) |

The contract on one page — where, a request and its answer, the session's own requests, a subject, what is held — is [CONTRACT.md](../CONTRACT.md), held to the code by `meng.agent.cts`'s `contract_test`. The contract every subject is held to — the eight native properties and the norms over them (D-186), as cases — is [cts](../modules/cts) (`meng.agent.cts`): each subject's package runs it in its own tests.

The design service (`:design`) arrived with its consumers: the suite's sample (`Poster`, what Meng Studio's generic editors are developed against), hanim's animation documents and the interface's view documents (the design 2026-12-20, §24).

Next, each when its second consumer is there (the plan's §3.2): previews and transactions, a record of causes shared between subjects (each keeps its own today: the interface's journal, a field of matter's record), real-time sessions, presence, background tasks. History and claims came down from the interface's designer when the first design adapter that is not an interface needed them: the material lab ([meng.matter.lab](../../meng/kernel/matter/lab)) is their second consumer — the same `History`, `HistoryOperations` and `Claims`, over materials' rows where the designer has an interface's scripts.

```cpp
import meng.agent;
namespace agent = meng::agent;

class WorldSession final : public agent::Session {
    void request(std::string_view line, const agent::Reply& reply) override { reply(answer(world_, line)); }
};

agent::Endpoint endpoint({.name = "sandbox", .app = "org.example.sandbox", .interface_name = "example.world@1",
                          .session = [&] { return std::make_unique<WorldSession>(world); }});
endpoint.start();
while (running) {
    world.step();        // the owner's work
    endpoint.pump();     // requests, at a step's boundary: the state may be touched here
}
```

- **No request reaches the owner's state from another thread.** Connections are read on background threads; `pump` serves what arrived, on the thread that calls it. A request never enters a loop over cells, pixels or samples.
- **A session is a connection's conversation**: its `request` answers by lines (now or later, at a safe point), its `poll` runs once a pump (a condition waited for, a person's answer).
- **The lines are the session's.** `SubjectSession` speaks the envelope above for any subjects; omui's interface speaks `openmui.tree@0.1` through a session of its own (`omui.agent`), unchanged.
- **An agent needs no skill to begin (D-186).** `subjects`, then `describe`: the answer says what the subject is and gives the tasks to begin with, each step a request to send as it is; an operation described whole shows examples. These are the catalog's own data (`doc`, `tasks`, `examples` in `<product>.ops.xdef.ts`), not a second text.
- **What is here is found by intent**: `{"op":"find","q":"set something on fire"}` answers the operations, tasks and what the subjects' content names (`Subject::terms()`: a world's materials and laws) that have the words, the best first, each with a line and requests to send as they are. Words are matched as written — lowercase, without endings, a catalog's `keywords` beside its summaries; a word in a name weighs most, a word few things have more than one many have, and what has more of the words comes first. No model, nothing learnt: whole numbers, the same answer on every machine. Nothing found is answered with where to look.
- **A request takes a value from the answer before it**: an argument written `{"$last":"/playbacks/0/playback"}` is that place (a JSON pointer) in the data the conversation's latest answer gave — a handle listed, an id found — put in before the request is decided. A task is then a line of requests sent as they are, each using what the one before answered.
- **A change says what to send next**: an operation's `next` in its catalog — the reading that shows what it did — is given with a result that is a success (`{"kind":"result","exitCode":0,"next":[{why, request}]}`, the same field an error's ways out are), whoever writes the result. `subjects` names the session's own requests (`session`: describe a subject, describe an operation, `find`), so that answer alone is enough to go on.
- **What was asked is a fact on record** (`:facts`): every operation that changes something and every request of a subject that failed is one record with a number — who asked, of which subject, what (the request itself), how it ended and why. Its result carries the number (`"fact":7`), the line `mlibs.log` keeps is a reading of the same record (category `agent.<subject>`, the same number in `LoggedRecord::fact`), so is the instant a trace being taken has (`args.fact`), and `{"op":"log"}` answers the records themselves — all, those `since` a number, a `subject`'s, those that `failed`. A subject that keeps a record of its own says where a change is in it (`Subject::recorded_at()`: a frame, a commit, a journal's id), kept with the fact as `at` — the fact and what `explain` answers are found from each other. Where the session's access decides, the fact keeps the decision's basis (`basis`, from `Access::decide_with_basis`): the layer that left the operation out, the grant that covered it, or the effect under the cap and the mode. `log` filters by `actor`, and an agent that reads facts of other actors leaves a fact of that reading (D-148, D-346). A session keeps a book of its own unless its host gives several the same one (`SessionOptions::facts`); a book kept in a file (`Facts::kept_in`) is the same one across the runs of a program that answers a request a run.
- **Every error carries its ways out**: `next`, a list of `{"why", "request"}`. A name that is no operation's leads to the nearest names, each described; a request without what its catalog says it needs is answered before the subject, with the operation whole and an example; what a person is asked about leads to the same request with the answer; what is refused leads to what else the subject can do; a subject's own failure that names no way out (`Answer::fail` with none) carries the operation's.
- **Nothing reaches a subject undecided.** With an `Access`, each operation is decided by its declared effect, the actor and the session before `operate` is called; a refusal is an answer, never a silent skip.

```cpp
class World final : public agent::Subject { /* name, interface, capabilities, operations, state_hash, operate */ };
World world;
agent::Endpoint endpoint({.name = "sandbox", .session = [&] { return std::make_unique<agent::SubjectSession>(std::vector<agent::Subject*>{&world}, options); }});
// → {"op":"subjects"}   → {"op":"describe","subject":"world"}   → {"op":"world.observe","re":1}
```

**The tool kernel's entries** (`:host`, T0, RC3.8, D-203): a session reached from a command line and from an MCP client as over the protocol, with nothing in between but framing. `request_from` makes the request a command line's arguments say (`counter.add --by 2` is `{"op":"counter.add","by":2}`, and so are `counter.add by=2`, a word without a name as the operation's next parameter, and the request typed whole; `describe <subject or operation>`, `find <words>`, `--request '{…}'` — the forms an agent that knows nothing types first, each read or refused with how to ask), `command_line` prints its records and returns the result's exit code — its command tree is `mcpplibs.cmdline`'s, made from the catalogs (D-324): an operation's dotted name is its path (`site build`, a product's own without the product), a program's own commands are mounts (`omui agent`), a carried catalog's operations are under the mount that reaches them, not in the tree, and `--help`, `--version` and `--agent-skill-doc` (an agent's sheet of the program or of one command, written from the catalogs) are the tree's — each operation declares its parameters there, and `--agent-skill-check` holds the tree and the sheets to cmdline's own `agent_skills::check`, which a program's test runs; an operation's `--help` is it described whole, as records —, and `serve_mcp` answers JSON-RPC a line at a time: `tools/list` lists the session's four and every subject's operations with the catalog's own schemas, `tools/call` sends the same request. So an operation decides, runs, is recorded and answers alike whichever way it was asked (`tests/host_test.cpp`).

```cpp
agent::SubjectSession session({&world});
return agent::command_line(session, arguments, std::cout, std::cerr);   // tool world.act --at '[3,4]'
return agent::serve_mcp(session, std::cin, std::cout, {.name = "world"}); // tool mcp
```

Its own package rather than part of `meng.agent.control`: control takes openas, logging and tracing alone and has no transport; this takes `mcpplibs.os`'s connections and `mlibs.json`, and control for its decisions.

```sh
mcpp test -p meng.agent
```

## Recorded sessions (feature `session`)

Sessions as data: a header and timestamped entries, one JSON object per line
(`<name>.session.xdef.jsonl`). Entries stay ordered by time; a session can be
sought by binary search, sliced, merged with another, written and read back
byte-identical. What an entry means is its kind's business — the runtime
records frames with input events, semantic actions with their actor and
answer, and checkpoints of the semantic tree (`omui.semantic`), and replays
them exactly in headless mode.

The feature `session` (`src/session/`, module `meng.agent.session`), independent of any interface (D-57): it adds nlohmann/json to the kernel's own dependencies and knows nothing of nodes or views.

```cpp
import meng.agent.session;

meng::agent::session::Session s;
s.header.app = "org.example.notes";
s.add(0.5, "act", R"({"node":"main/save","action":"activate"})");
s.save("bug.session.xdef.jsonl");
```
