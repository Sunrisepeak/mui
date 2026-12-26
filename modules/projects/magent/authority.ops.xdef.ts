// The authority's operations (meng.agent.remote, the plan's MK4; the design 2026-12-21 §4.8): the subject `authority`
// of a workspace's authority — who is here, invitations, revocations and the workspace's policy. The four that change
// who may do what (`authority.invite`, `authority.revoke`, `authority.policy.set`, `authority.handoff`) run for the policy's owner, for the
// authority's host and for a participant whose grant names them; each is a fact, signed when a participant asked it.
// ops-gen makes the table (src/remote/catalog.cppm) and the listings. Effects are openas's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "authority",
  module: "meng.agent.remote",
  namespace: "meng::agent::remote::catalog",
  doc: "A workspace's authority: the one server its participants' sessions reach over a Noise channel. It admits a participant by its Ed25519 identity — a key it knows, or an invitation it signed — and serves each signed request at its owner's safe point, recorded under the participant's actor with the signature. Invitations, revocations and the policy are its operations.",
  generated: "src/remote",
  operations: [
    {
      name: "authority.who", effect: "read", summary: "The authority's identity and where it listens, the policy's owner, who is connected (actor, key, invitation), the asker itself, and what it decided about keys (`trust@1`)", result: "json",
      examples: [{ op: "authority.who" }],
    },
    {
      name: "authority.invite", effect: "reversible", summary: "An invitation: a grant the authority signs, for one key or for whoever holds the one-time code it answers once. A participant's invitation grants no more than its own grant does", result: "json",
      params: [
        { name: "grant", type: "string", doc: "openas's grant: `agent:ada=reversible@design.*#poster/sky|until=2026-12-31T00:00:00Z|runs=50`" },
        { name: "to", type: "string", doc: "the key it is for (64 hex digits); none: for whoever holds the code", optional: true },
      ],
      undo: "authority.revoke of the answer's invitation number",
      examples: [{ op: "authority.invite", grant: "agent:ada=reversible@design.*" }],
      next: [{ why: "who is here and what was decided", request: { op: "authority.who" } }],
    },
    {
      name: "authority.revoke", effect: "reversible", summary: "Revoke a key or an invitation at once: the sessions it admitted are closed, its grant taken back, and it is refused from then on", result: "json",
      params: [
        { name: "key", type: "string", doc: "a participant's identity (64 hex digits)", optional: true },
        { name: "invitation", type: "string", doc: "an invitation's number", optional: true },
      ],
      undo: "a new invitation for the key (authority.invite with `to`)",
      examples: [{ op: "authority.revoke", invitation: "6f1c…" }],
      next: [{ why: "who is still here", request: { op: "authority.who" } }],
    },
    {
      name: "authority.policy", effect: "read", summary: "The workspace's policy: its levels (`policy@1`) and its owner", result: "json",
      examples: [{ op: "authority.policy" }],
    },
    {
      name: "authority.policy.set", effect: "reversible", summary: "Set the workspace's policy (`policy@1`): the level for every agent, one per agent, the merges asked first", result: "json",
      params: [{ name: "policy", type: "json", doc: "{\"$format\":\"policy@1\",\"policy\":{\"level\":\"edit\",…}}, as authority.policy answers it" }],
      undo: "the answer's `undo`: authority.policy.set with the policy before",
      examples: [{ op: "authority.policy.set", policy: { $format: "policy@1", policy: { level: "propose" } } }],
      next: [{ why: "the policy as it is now", request: { op: "authority.policy" } }],
    },
    {
      name: "authority.handoff", effect: "irreversible", summary: "Hand the workspace to another authority: the owner's signature of the move, this authority's with the book's head; every participant's session closed saying where it went, every later join sent there",
      params: [
        { name: "to", type: "string", doc: "the new authority's identity (64 hex digits)" },
        { name: "at", type: "string", doc: "where it listens, `host:port`" },
        { name: "signature", type: "string", doc: "the owner's signature of Handoff::owner_text (128 hex digits); none: the owner is this authority's own identity", optional: true },
      ],
      result: "json",
      undo: "none: the new authority hands it back the same way",
      examples: [{ op: "authority.handoff", to: "9d1e…", at: "192.0.2.7:7300", signature: "4be0…" }],
    },
  ],
  tasks: [
    {
      name: "invite-a-participant",
      summary: "Invite an agent to the workspace with what it may do, see who joined, and revoke it",
      doc: "authority.invite answers the invitation (`invitation@1`) and, when it names no key, its code once: hand both to the participant, who joins with them (RemoteSession::join). Revoking closes its sessions at once.",
      steps: [{ op: "authority.invite", grant: "agent:ada=reversible@design.*" }, { op: "authority.who" }],
    },
  ],
});
