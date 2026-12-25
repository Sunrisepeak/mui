# The remote authority

The feature `remote` (`meng.agent.remote`) lets a participant reach a workspace's authority over a network, with the same requests, decisions and books as a local session.

## Channel and identity

The authority listens on a WebSocket whose binary messages are a Noise channel, `Noise_XX_25519_ChaChaPoly_SHA256` (mlibs.crypto). A party's identity is an Ed25519 key; its channel key is the Curve25519 key it converts to. A message of up to 64 MiB is sealed in pieces. The participant checks the authority's key as soon as the handshake shows it; the authority checks the participant's identity against the channel key.

The authority admits a key it knows, the policy owner's key, or an invitation.

## Invitations and signed requests

An invitation (`invitation@1`) is a grant the authority signs: actor, operations, places, end and budget, the authority's identity and address, the workspace, and the invitee (a key, or whoever holds a one-time code). The grant becomes the session's layer, once per invitation; when it ends, the connection does. Joining does not make the participant the program's owner.

Every request is signed over the handshake hash, a rising number and the hash of its line. A repeated number or a bad signature is refused and recorded. A fact keeps the request's seal, so `remote::verify(fact)` checks it from the book alone.

## The authority's subject

`authority` (`meng.agent.authority@1`, [authority.ops.xdef.ts](../authority.ops.xdef.ts)) lists who is here, invites, revokes and reads or sets the workspace's `policy@1`. `invite`, `revoke` and `policy.set` run for the owner, the authority's host and a participant whose grant names them; a wildcard does not cover them, and an invitation grants no more than its maker's own. A revocation closes the revoked sessions at once.

## Subscriptions and offline work

`RemoteSession::subscribe(since, subject, at)` has the authority push changes after a cursor, bounded by the participant's places. One push is in flight a link, and repeated sets of a property are folded, so a slow link gets fewer and later pushes; answers are never folded. After a lost connection the participant subscribes again from `cursor()`.

Offline, a participant edits its own copy of the sources. Back online, `offer` commits those texts as the branch `offline/<actor>/<name>` at the commit they were made from; the domain's `merge` takes them in.

## Trust in the authority

- The authority signs the head of its fact book (`facts-head@1`). `RemoteSession::check(kept)` verifies the signature and that the links from a head kept before follow, so a cut or rewritten history is found.
- `handoff@1` moves a workspace to another authority: the new key, address, the owner and the book's head, signed by the authority that leaves. A participant follows a handoff that verifies. An authority started from the same book without one is a fork, and `check` says so.
- `Relay` forwards the channel's messages without a key to it, for a participant that cannot reach the authority.

## Not blocking

`Joining` moves a connection on at each `poll`; `RemoteSession::live` makes requests return at once, answers given at later polls. The WebSocket is opened by address: `ws://`, or `wss://` in a page or through an opener given. TLS does not identify the authority; the channel inside does. `join_route` writes an invitation and code as a page's route (`#/join:…`), which a browser does not send to a server.
