# Authority

Package `meng.agent.control` (`import meng.agent.control;`, namespace `meng::agent::control`) decides every request. It depends on openas, the logging and tracing libraries and `mlibs.json`. It has no transport, renderer, interface values or global instance.

## Deciding

An `Access` holds the policy. A host opens a `Session` for each trusted connection; request data never creates one. `decide` answers `run`, `ask` or `refuse` for an operation's name, its effect, the actor, the session and the place reached. `decide_with_basis` also returns why: the layer that left the operation out, the grant that covers it, or the effect under the cap and the mode.

```cpp
import std;
import meng.agent.control;

auto access = std::make_shared<meng::agent::control::Access>(
    meng::agent::control::policy_for_profile("dev"));
auto session = access->open_session(); // trusted host, never request JSON
auto decision = access->decide("animation.seek", openas::Effect::reversible,
    false, {openas::Kind::agent, "reviewer", {}}, session.get(), "animation.seek");
// Invoke the domain's own operation only when decision == openas::Decision::run.
```

- Only the profile `dev` selects development. A bound development session is preauthorised, still intersected with the developer's, the user's and the session's restrictions and with what the host can do. Release and unknown profiles use the two-user policy.
- A remote claim never establishes physical presence, and a delegation string never stands for a session handle.
- Operation lists take exact names, `prefix.*`, `*.suffix` and `*`; a pattern after `!` takes operations out; a list of exclusions alone admits everything else; a present empty list denies all. `covers` and `lets_in` export the language.
- Revoking a session refuses even reads. `revoke_all` withdraws explicit and development grants and keeps what the remaining cap allows. A session of one `Access` is not valid for another.

## Levels (`policy@1`)

| Level | Allows | Expressed as |
|---|---|---|
| `observe` | reading | a cap of `read` |
| `propose` | reversible changes in its own branches; a merge into the main line waits for a person | a cap of `reversible`, merges asked (`Restrictions::asks`) |
| `edit` | reversible changes on the main line; irreversible and external ones are asked | `dual-user` |
| `open` | every declared capability; asking is the agent's judgement | `development` |

`restrictions_of(level, merges)` gives a level as a layer, `policy_of` as a host's policy. `read_levels` and `write_levels` read and write `{"$format":"policy@1","policy":{"level":…,"agents":{…},"merges":[…]}}`, one level for every agent and one per agent.

**Trust** (`policy@1`'s `trust`, off unless a person turns it on): `{"floor":"propose","promote":20,"undone":3}`. An agent's level in a subject is then the one its record there earns, between `floor` and the level set for it: kept batches count one each, `promote` of them a level; a batch taken back costs `undone`; a refused request costs a level.

## Grants and layers

A grant holds at its places, before its end on the access's clock (`set_clock`) and within its budget. `give` numbers each, `given` lists them with their use, `revoke(number)` takes one back, `spend` counts a request against the grant it ran within and against its layers' budgets. A layer narrows by `places`, `until` and `budgets` (so many requests of some operations). `restrictions_of(grant)` makes a grant a session's layer.

The session tells the access the place a request reaches, `<subject>/<address>`. Under places, `changes` and `log` leave out others' records outside them and say how many.

## Approvals

With a book of approvals (`SessionOptions::approvals`), a request decided `ask` is queued and answered `needs-answer`; the agent goes on. A person answers with `approve`: once, for the session, always, or no. An actor holding an approval for that operation at that place may answer once, never its own request.

## Roles (`role@1`)

A role states what a participant is for, its level, the subjects it works with and those whose changes it reviews. A session with a role asks its subjects alone, works at that level at most, answers `role`, and lists its review duties as `changes` with `duties`.

## Calls and scopes

`Invocation` holds authority metadata, not payloads. `bind_invocation` with an `InvocationContext` and `InvocationScope` keep nested local callbacks under the originating remote authority. `OperationScope(context, access, call, {name, effect, person})` is the admission boundary of a native adapter: it binds the call, decides before the work and lives as long as the dependent output; `execute()` is true only for an admitted call that is not a preview. Contexts are single-threaded; a deferred task copies its call, re-enters a scope and decides again.

## A host's duties

1. Bind its own `Access`, profile and limits; create sessions outside payload parsing.
2. Bind and check the same call before a query, a change and a visual output; handle `ask` and `refuse`.
3. Keep undo, cancel and dry run in the domain; recheck authority in workers.
4. Revoke sessions on disconnect; observe the `agent` log category and `control` trace spans.

The package does not persist grants, cancel asynchronous work or provide a transport.

## Catalogs

A catalog (`<product>.ops.xdef.ts`, `defineOps`) is the one source of a subject's operations. `mlibs.ops`, a build-time generator, writes from it the C++ rows of `CatalogEntry` a subject serves, the tool listing and the reference; `ops-gen FILE [--out DIR] [--check]` is its program.
