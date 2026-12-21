# meng.agent.control

Independent authorization and call authority for UI and standalone engines.
Import `meng.agent.control`; use `meng::agent::control`. The only runtime dependencies are
openas 0.2, the existing independent logging and tracing libraries, and mlibs.json
(the snapshot of `policy@1`). There is
no UI/spec Value, renderer, network transport, model or global Access instance.

The implementation is extracted from `omui.core`: policy intersections,
session issuance/revocation, grant epochs and nested call binding have one owner.
UI `AgentAccess`/`AgentSession` remain compatibility adapters and serialize UI
values there. This independent package lets a hanim-only consumer opt into the
same controls without importing UI. Policy/session/context stay together in
this package; individual operations do not each become a package.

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

Only exact profile `dev` selects development automatically. A trusted bound
development session gets preauthorization, still intersected with developer,
user and session restrictions and the host's actual capabilities. Release and
unknown profiles use dual-user policy. Remote claims never establish physical
presence, and a delegation string cannot substitute for a session handle.

`Policy` and `Restrictions` use openas effect caps. Operation lists accept exact
names, `prefix.*`, `*.suffix` and `*`; the same patterns after `!` take operations
out again, and a list of exclusions alone admits everything else. A present empty
list denies all. The pattern language is exported (`covers`, `lets_in`) and is the
one other lists of operations use (Meng Studio's plugin activation events). The host supplies the
operation name to `decide`, including read/capture/export requests. If omitted,
it falls back to the verb name instead of bypassing operation restrictions. `PolicyState`
and its borrowed `OperationPolicy` expose the same filter to adapters.
Define whether these names are transport operations (the existing UI protocol)
or domain operations (the hanim CLI consumer); do not mix taxonomies. A domain
provider checks the operation currently entered, including nested callbacks;
`Invocation::operation` retains the initiating context and is not a substitute
for identifying that current domain operation.

`Invocation` contains authority metadata, not domain payloads/results. Bind it
with `bind_invocation` and an instance-owned `InvocationContext`; `InvocationScope`
keeps nested local callbacks under the originating remote authority. The generic
context/binder also accepts the UI's existing Invocation/Actor representation.
Contexts are single-threaded. Copy a call for a deferred task, re-enter a scope
on its destination, and recheck current policy before each operation. A decision
is a synchronous admission result, not a perpetual grant or cancellation token.

Revoking a session invalidates even reads; `revoke_all` withdraws explicit and
development grants while preserving operations allowed by the remaining cap.
Changing an Access instance does not make an old session valid for the new one.
`Session::attribute` and `created_for_development` are attribution/metadata only;
they do not bypass a live decision. Native hosts decide when to issue a new
session; do not automatically replace a revoked session on a failed request.

## Levels (`policy@1`)

The four levels of what agents may do (the design 2026-12-20 §13.4, D-344) are
presets of the mechanisms above and add no decision rule. `omui.config.ts`'s
`agent` and Meng Studio use the same names.

| Level | What it allows | Expressed as |
|---|---|---|
| `observe` | reading alone | a cap of `read` |
| `propose` | any reversible change in its own branches and stand-ins; a merge into the main line waits for a person's approval | a cap of `reversible`; the merges (`*.history.merge` by default) asked first (`Restrictions::asks`: decided `ask`, queued where the session keeps a book of approvals, run where a grant covers it) |
| `edit` | reversible changes on the main line; irreversible and external ones are asked first | `dual-user` |
| `open` | every declared capability; asking first is the agent's judgement | `development` (D-155, D-345) |

`restrictions_of(level, merges)` gives a level as one layer (a session's or an
agent's), which narrows what is above it; `policy_of(level, merges)` gives a host's
policy. The kind `policy@1` belongs to this package: `read_levels` and
`write_levels` read and write `{"$format":"policy@1","policy":{"level":…,"agents":{…},"merges":[…]}}`,
one level for every agent and one per agent named as openas writes an actor.
**Trust** (`policy@1`'s `trust`, the world plan's WO14) is optional and off
unless a person turns it on: `{"floor":"propose","promote":20,"undone":3}`. On,
an agent's level in a subject is the one its record there earns
(`earned(trust, ceiling, record)`), between `floor` and the level set for it,
which stays the ceiling: each batch of its changes a person looked at (`review`)
and kept counts one, `promote` of them a level; each batch taken back costs
`undone`; each request of its a person refused costs a whole level. The kernel
reads the record from the session's books of changes and approvals and says it
in the decision's basis (`the level its record in `pad` earns, edit (4 kept, 1
taken back, 0 refused; at most open)`). A level of `open` narrows nothing.
`Access::decide_with_basis` returns the decision together with its basis: the
layer that left the operation out, the grant that covers it, or the effect under
the cap and the mode. The kernel stores the basis with each fact.

A decision takes the place a request reaches (openas §5.6), and the access reads
its own clock (`set_clock`). Grants (openas 0.2.3–0.2.6) hold at their places,
before their end and within their budget. `give` numbers each grant, `given`
lists them with their use, and `revoke(number)` takes one back. `spend` counts a
request against the grant it ran within and against its layers' budgets.
`approval_for` names the approval by which an approver answers another's
question, and `spend(answered)` counts the answer against that approval. A
layer narrows by `places`, `until` and `budgets` (`Budget`: so many requests of
some operations). `restrictions_of(grant)` makes a grant a session's layer, so
the session is refused whatever the grant does not cover.

Minimal Agent SOP for a host:

1. Bind its own Access, profile and developer/user limits; create the trusted
   session outside payload parsing. Discover domain operations from their owner.
2. Bind and check the same call before query, mutation and visual output. Handle
   `run`/`ask`/`refuse` explicitly; supply structured domain errors and revisions.
3. Keep domain undo/cancel/dry-run semantics in that domain. Carry authority to
   workers, recheck at execution, and stop a refused continuation.
4. Capture actual renderer output with time/version/region provenance. The
   [independent hanim CLI](../../../../../tools/ci/hanim-play-consumer) exercises real
   playback, 61-frame forward/reverse review and refusal without a display server.
5. Revoke sessions on host disconnect/explicit revocation, observe `agent` logs
   and `control` trace spans. Logging callbacks run outside the policy mutex.

Tests: `mcpp test -p meng.agent.control --locked`. UI compatibility checks live in
`omui.core`, `omui.agent` and Inspector. This library does not yet provide
a universal provider registry, resource filters, expiry, persistence, async task
cancellation, transport, IR editing or AI decisions. Domain APIs and existing
openas adapters remain responsible for those capabilities.

`OperationScope(context, host_access, call, {name, effect, person})` is the
shared cold admission boundary for native domain adapters. It owns the bound
Invocation and enters the context before deciding, then retains the scope for
its lexical lifetime. `decision()` preserves run/ask/refuse; `execute()` is true
only for admitted non-preview calls. Keep the scope alive through dependent
rendering/output callbacks. Missing host Access refuses remote calls even if
the request carries an Access pointer; empty operation names are refused.
It neither executes domain work nor installs an endpoint or session.

Nested previews propagate for both local and remote calls. The generic binder
keeps compatibility with authority records that have no `dry_run` field;
preview propagation applies when that field exists. Nested local callbacks
still inherit a remote parent's actor/session, while the provider checks the
operation currently entered. Queries obey the same permission boundary as
writes. Scope lifetime is synchronous, not a perpetual grant or asynchronous
cancellation promise. The optional `hanim.control` adapter and its independent
capture consumer now use this implementation.

## Operation catalogs: [gen](../../../../base/ops)

`mlibs.ops` (a package of its own: a build-time generator a runtime does not carry) reads an operation catalog (`<product>.ops.xdef.ts`, `defineOps`) and writes the C++ partition of `CatalogEntry` rows a subject serves, the tools' listing (`<product>.ops.json`) and the reference (`<product>.ops.md`). `ops-gen FILE [--out DIR] [--check]` is its program. It belongs to the tool kernel (D-205): a project below omui makes its catalog without omui. It evaluates the catalog through mlibs.xdef.tool (preview), with the define modules its workspace's registry gives.
