// meng.agent.remote (the feature `remote`; the plan's MK3 and MK4, the design 2026-12-21 §4.8) — a session with a
// workspace's authority over the network. The authority is the server: a WebSocket (mlibs.http) whose binary messages
// are a Noise channel (`Noise_XX_25519_ChaChaPoly_SHA256`, mlibs.crypto.noise). Every party's identity is an Ed25519
// key (mlibs.crypto) and its channel key is the one that identity converts to, so the key that signs is the party of
// the channel and neither secrecy nor authenticity rests on certificates.
//
// Who may join. The authority admits a participant by its identity: a key it knows (`admit`), or an invitation — a
// grant the authority signed, with its key and where it listens, for one key or for whoever holds its one-time code
// (bound to the first key that uses it). The admission decides the actor the participant's requests are decided and
// recorded as, and the layer its session works under (`control::restrictions_of` of the grant). A key not admitted, a
// forged, ended, withdrawn or used invitation, and a revoked key are refused when the handshake ends, with the way
// out. A participant that finds another key where it expected the authority's ends the connection.
//
// What a participant asks. Each request is signed over the handshake's hash, a number that rises by one in the
// session and the request's SHA-256, so a request sent again, or in another session, is refused; the authority serves
// it at its owner's safe point (`Authority::poll`) through the participant's session, and the facts it makes keep the
// signature (`Fact::seal`), which `verify` checks from the book alone.
//
// The book of facts. It is a hash chain (`chain`); the authority signs its head, and a participant keeps the head it
// last checked and checks the next against it (`RemoteSession::check`): a history the authority rewrote is found.
//
// The workspace's owner. The policy's owner is a key (the one that made the workspace; the authority's own by
// default). The authority's own operations — `authority.invite`, `authority.revoke`, `authority.policy.set` — run for
// the owner, for the authority's host, and for a participant whose grant names them; a revocation closes the revoked
// participant's sessions at once. Each is a fact, signed when a participant asked it.
//
//     auto authority = remote::Authority::start({&world}, {.identity = std::move(mine), .access = access});
//     auto invited = (*authority)->invite(*openas::parse_grant("agent:ada=reversible@design.*"));
//     auto session = remote::RemoteSession::join(invited->invitation, ada_identity, invited->code);
//     (*session)->request(R"({"op":"subjects"})", print);     // answered once the owner polls
export module meng.agent.remote;

import std;
export import meng.agent;
export import meng.agent.control;
export import mlibs.crypto;
export import mlibs.hash;
export import :catalog;
import mcpplibs.os;
import mlibs.http;

export namespace meng::agent::remote {

// Who a peer is: the actor its requests are decided and recorded as, and the layer its session works under (none:
// the access's policy alone).
struct Participant {
    openas::Actor actor{openas::Kind::agent, {}, {}};
    control::Restrictions restrictions;
};

// A grant the authority signed (`invitation@1`): what it lets — its actor, operations, places, end and budget — the
// authority's identity and where it listens, and for whom: one key, or whoever holds its one-time code.
struct Invitation {
    std::string number;                            // 16 random bytes as hex: what a revocation and a code's binding name
    mlibs::crypto::PublicKey authority;            // what a joiner checks the authority's handshake against
    std::string workspace;                         // which of the authority's: one key may share several, and this admits to this one
    std::string at;                                // `host:port`, or an address: `wss://studio.example/agent`
    std::string target = "/agent";                 // (with `host:port`)
    openas::Grant grant;
    std::optional<mlibs::crypto::PublicKey> to;    // for this key alone
    std::string code;                              // the code's SHA-256 (hex): for whoever holds it, until it is used
    mlibs::crypto::Signature signature;            // the authority's, over `signed_text`

    // What the authority signs: every member above but the signature, a line each, in that order.
    [[nodiscard]] std::string signed_text() const;
    // `{"$format":"invitation@1","invitation":{…}}`: the same invitation, the same bytes.
    [[nodiscard]] std::string json() const;
    // A name for a participant's own copy of what it admits to: the same for every invitation to that workspace, another
    // for each other one, of this authority or of any.
    [[nodiscard]] std::string copy_name() const;
};
// An invitation from its JSON, or what is wrong with it. Its signature is checked where it is used.
[[nodiscard]] std::expected<Invitation, std::string> read_invitation(std::string_view json);
// An invitation and its code as the route of a page that follows a project (`join:<invitation>:<code>`, one word of it,
// its parts letters, digits, '-' and '_'): after the page's address and `#/`, a link a person opens. It stays in the
// browser: what follows a `#` is sent to no server.
[[nodiscard]] std::string join_route(const Invitation& invitation, std::string_view code);
struct JoinRoute {
    Invitation invitation;
    std::string code;
};
// One read back: none, the route is another; an error, it is one and does not read.
[[nodiscard]] std::expected<std::optional<JoinRoute>, std::string> read_join_route(std::string_view route);

// What an authority has decided about keys, which its host keeps across runs (`trust@1`): the key each invitation's
// code was bound to, the keys revoked, the invitations withdrawn — and which workspace it is, a number made when it is
// first shared (none yet: the authority makes it as it starts), which goes with it to another authority.
struct Trust {
    std::string workspace;
    std::map<std::string, mlibs::crypto::PublicKey, std::less<>> bound;
    std::vector<mlibs::crypto::PublicKey> revoked;
    std::vector<std::string> withdrawn;
    // Of an invitation a participant made: the one who made it, and the invitation they had joined on ("": a key the
    // authority knows). Taken back with theirs.
    struct Inviter {
        std::string by, invitation;  // `by` as openas writes an actor
        mlibs::crypto::PublicKey key;
    };
    std::map<std::string, Inviter, std::less<>> invited_by;
    [[nodiscard]] std::string json() const;
};
[[nodiscard]] std::expected<Trust, std::string> read_trust(std::string_view json);

// The key a fact's seal names, when its signature is that key's over the request the fact keeps; why not otherwise
// (no seal, a request rewritten after it was signed, a signature that does not verify).
[[nodiscard]] std::expected<mlibs::crypto::PublicKey, std::string> verify(const Fact& fact);

// A head of the authority's book of facts (its hash chain: how many, the last link's hash), signed by the authority:
// what a participant keeps, and checks when it comes back, so a history rewritten since is found.
struct SignedHead {
    mlibs::hash::Head head;
    mlibs::crypto::PublicKey authority;
    mlibs::crypto::Signature signature;
    // What is signed: `facts-head@1`, the count and the hash, a line each.
    [[nodiscard]] std::string signed_text() const;
    // `{"count","hash","authority","signature"}`: what `chain` answers as `signed`, and what a participant keeps.
    [[nodiscard]] std::string json() const;
};
[[nodiscard]] std::expected<SignedHead, std::string> read_head(std::string_view json);

// The authority handed to another (`handoff@1`; the design 2026-12-21 §4.8): the workspace's authority moves from
// one key to another, at an address, with the book's head then. The policy's owner signs the move (`owner_text`), and
// the authority it leaves signs the whole with the head, so a participant that kept a head of the old one checks the
// new one against it. An authority started without such a record is a fork, never the workspace's.
struct Handoff {
    mlibs::crypto::PublicKey from, to;
    std::string at;  // where the new one listens, `host:port`
    std::string target = "/agent";
    mlibs::crypto::PublicKey owner;
    mlibs::hash::Head head;
    mlibs::crypto::Signature by_owner, by_from;
    // What the owner signs: `handoff-owner@1`, from, to, address, target and owner, a line each.
    [[nodiscard]] std::string owner_text() const;
    // What the authority it leaves signs: `handoff@1`, the same, and the head's count and hash.
    [[nodiscard]] std::string signed_text() const;
    [[nodiscard]] std::string json() const;
};
[[nodiscard]] std::expected<Handoff, std::string> read_handoff(std::string_view json);
// Whether both its signatures are what they say.
[[nodiscard]] std::expected<void, std::string> verify(const Handoff& handoff);

struct AuthorityOptions {
    // The authority's identity: what invitations are signed with and what a participant checks it is talking to.
    mlibs::crypto::SigningKey identity = mlibs::crypto::SigningKey::generate();
    // The workspace policy's owner (the key that made the workspace). None: the authority's identity.
    std::optional<mlibs::crypto::PublicKey> owner;
    // Where it listens: the loopback by default; `any_v4` for other machines. Port 0: the system's choice.
    mcpplibs::os::net::endpoint at{mcpplibs::os::net::address::loopback_v4(), 0};
    std::string target = "/agent";
    // Where participants reach it, as its invitations say (`host:port`, or an address: `wss://studio.example/agent`):
    // none, where it listens — give the address others reach when it listens on `any_v4`, behind a translation, or behind
    // what serves it under TLS (a page over https reaches `wss://` alone).
    std::string address;
    // Its connections under TLS (mlibs.http.tls's server): what they carry is the same channel, encrypted end to end
    // already; a page over https asks for it. None: plain.
    decltype(mlibs::http::ServerOptions::secure) secure;
    // Who a key it knows is (asked on a connection's thread). None, or an error: only invitations admit.
    std::function<std::expected<Participant, std::string>(const mlibs::crypto::PublicKey& identity)> admit;
    // What it decided before (its host's record of the last run, or of the authority it takes over from).
    Trust trust;
    // The handoff that makes it the workspace's authority (the old one's trust and its book go with it): checked at
    // start, its invitations taken as its own. None: an authority of its own.
    std::optional<Handoff> handoff;
    // The access every request is decided by and the books it shares with the owner's local sessions.
    std::shared_ptr<control::Access> access;
    std::shared_ptr<Facts> facts;
    std::shared_ptr<Changes> changes;
    std::shared_ptr<Claims> claims;
    std::shared_ptr<Approvals> approvals;
    std::shared_ptr<control::Levels> levels;
    std::function<double()> clock;
    // Where the participants are (meng.agent:presence), the owner's book: a remote one points and selects in it.
    std::shared_ptr<Presence> presence;
    // What each participant did (meng.agent:acts), the owner's book.
    std::shared_ptr<Acts> acts;
    // How long a handshake may take before the connection is given up.
    std::chrono::milliseconds wait{5000};
};

// An invitation made, with its code when it is for whoever holds one (shown here once; the authority keeps its hash).
struct Invited {
    Invitation invitation;
    std::string code;
};

class Authority {
public:
    [[nodiscard]] static std::expected<std::unique_ptr<Authority>, std::string> start(std::vector<Subject*> subjects, AuthorityOptions options);
    ~Authority();
    Authority(const Authority&) = delete;
    Authority& operator=(const Authority&) = delete;

    // Where it listens (the port the system chose).
    [[nodiscard]] mcpplibs::os::net::endpoint local() const;
    // The authority's identity: what a participant expects.
    [[nodiscard]] const mlibs::crypto::PublicKey& public_key() const noexcept;
    // Its own subject, `authority` (meng.agent.authority@1): who is here, invitations, revocations and the policy, for
    // the host's local sessions too. Participants reach it already.
    [[nodiscard]] Subject& subject() noexcept;
    // An invitation for `grant`, signed: for `to`, or (none) for whoever holds the code it makes. Error: the grant
    // names no actor.
    [[nodiscard]] std::expected<Invited, std::string> invite(openas::Grant grant, std::optional<mlibs::crypto::PublicKey> to = std::nullopt);
    // What it has decided about keys now: what its host keeps.
    [[nodiscard]] Trust trust() const;
    // Its book's head now, signed (on the owner's thread).
    [[nodiscard]] SignedHead head() const;
    // The workspace handed to `to`, listening at `at` (on the owner's thread): signed with the book's head, a fact,
    // every participant's session closed saying where it went, every later join refused the same. `by_owner`: the
    // owner's signature of the move (`Handoff::owner_text`); none: the owner is this authority's own identity.
    [[nodiscard]] std::expected<Handoff, std::string> hand_off(const mlibs::crypto::PublicKey& to, std::string at, std::optional<mlibs::crypto::Signature> by_owner = std::nullopt);
    // Where it handed the workspace (none: it has not); and the handoff it took it over by (none: its own).
    [[nodiscard]] std::optional<Handoff> moved() const;
    [[nodiscard]] const std::optional<Handoff>& took_over() const noexcept;
    // The subjects it serves from now on (its own beside them): a plugin's come and go. Where they are others, each
    // participant's session begins anew over them; before `poll`, on the owner's thread.
    void serve(std::vector<Subject*> subjects);
    // What the participants asked, served at the owner's safe point through each one's session; the requests served.
    std::size_t poll();
    // Participants connected now.
    [[nodiscard]] std::size_t connected() const;
    // No more connections; those open closed.
    void close();

    struct State;
    explicit Authority(std::unique_ptr<State> state);
private:
    std::unique_ptr<State> state_;
};

// Changes the authority pushed to a participant that subscribed (`{"op":"subscribe"}`; with `sources`, a subject's name,
// and `known`, the hashes of its texts the participant has: each push carries the texts that differ, so that a copy
// follows in one passage of the network; with `ahead`, that many pushes may be on their way at once, one when it does
// not say): a `changes` answer's (each change as JSON), the
// cursor after them, whether some were no longer kept (read the tree again), and how many sets a later one folded.
struct Pushed {
    std::vector<std::string> changes;
    // The texts these changes left, where the subscription asked for a subject's `sources`: those that differ from what
    // this participant was told last, and those gone — a `sources` answer's, JSON ("" none).
    std::string sources;
    std::uint64_t cursor = 0;
    bool lost = false;
    std::size_t coalesced = 0;
};

// A request as a participant signs it: its number in the session, its line (as JSON writes it), the signature over
// the handshake's hash, the number and the line's SHA-256.
struct Sealed {
    std::uint64_t seq = 0;
    std::string line;
    mlibs::crypto::Signature signature;
};

// What opens the WebSocket at an address: none, `mlibs::http::Link::open` (`ws://`; in a page `wss://` too). On a system
// one under TLS is mlibs.http.tls's `open`: its certificate need not be checked, since the authority's key is.
using Opens = std::function<std::expected<mlibs::http::Link, std::string>(std::string_view address)>;

// A session with an authority over the network, the same as a local one: what `request` sends is answered by the
// authority's subjects (when its owner polls), as the participant this identity is. `request` waits for the result.
class Joining;
class RemoteSession final : public Session {
public:
    // The channel made: the WebSocket at `at` and `target`, then the handshake as the initiator, then the authority's
    // admission. Error: no connection, another key where `authority` was expected, or the authority refused this
    // identity (its reason and the way out). An authority that handed the workspace on is followed, once, to where
    // its handoff says, when the handoff verifies and comes from the authority expected.
    [[nodiscard]] static std::expected<std::unique_ptr<RemoteSession>, std::string>
    connect(mcpplibs::os::net::endpoint at, std::string_view target, const mlibs::crypto::SigningKey& identity, const mlibs::crypto::PublicKey& authority,
            std::chrono::milliseconds patience = std::chrono::milliseconds(5000));
    // The same on an invitation: where it says, to the authority it names, shown in the handshake with `code` when it
    // is for whoever holds one.
    [[nodiscard]] static std::expected<std::unique_ptr<RemoteSession>, std::string>
    join(const Invitation& invitation, const mlibs::crypto::SigningKey& identity, std::string_view code = {},
         std::chrono::milliseconds patience = std::chrono::milliseconds(5000), Opens opens = {});
    ~RemoteSession() override;
    // One request, signed; each record of its answer given to `reply` as it arrives, the result last. A connection
    // lost ends it with an error record (`unavailable`) and a result of exit code 1.
    void request(std::string_view line, const Reply& reply) override;
    // From now on a request is sent and returned from, its answer given at a later `poll`, several on their way at once:
    // what a window asks, which waits for no one. (`check`, `subscribe` and `send` still wait.)
    void live() noexcept;
    // Live: what has arrived read and given to those who asked, without waiting.
    void poll() override;
    // Why there is no session any more ("" there is): the connection lost, or the authority ended it.
    [[nodiscard]] const std::string& lost() const noexcept;
    // L3: the next request signed, without sending it; and a signed request sent as it is.
    [[nodiscard]] Sealed seal(std::string_view line);
    void send(const Sealed& sealed, const Reply& reply);
    // The handshake's hash: the same on both sides, what every signature binds a request to.
    [[nodiscard]] const std::vector<std::uint8_t>& binding() const noexcept;
    // The actor the authority admitted this identity as.
    [[nodiscard]] const openas::Actor& actor() const noexcept;
    // The authority's head now, checked: signed by the authority, and — given one this participant kept — no shorter
    // and following from it link by link. The head (kept as `head()`), or how the history differs from the one kept.
    [[nodiscard]] std::expected<SignedHead, std::string> check(const std::optional<SignedHead>& kept = std::nullopt);
    // The head last checked.
    [[nodiscard]] const std::optional<SignedHead>& head() const noexcept;
    // The changes published from now on (or after `since`: a cursor kept from a session before, to resume from),
    // of a subject and under an address if given, pushed as the authority's owner publishes them. Error: not taken.
    std::expected<std::uint64_t, std::string> subscribe(std::optional<std::uint64_t> since = std::nullopt, std::string_view subject = {}, std::string_view at = {});
    // What the authority sent while nothing was asked, without waiting: each push given to `pushed` in order, each
    // ping answered. How many pushes.
    std::size_t poll(const std::function<void(const Pushed&)>& pushed);
    // The cursor of the last change given by `poll`: where a session after a lost connection resumes.
    [[nodiscard]] std::uint64_t cursor() const noexcept;
    // The link's round trip as the authority last measured it, in milliseconds; none before the second ping.
    [[nodiscard]] std::optional<double> round_trip() const noexcept;

    struct State;
    explicit RemoteSession(std::unique_ptr<State> state);
private:
    std::unique_ptr<State> state_;
};

// A session with an authority being made, moved on as its messages come and never waited for: how a window joins, and a
// page, which cannot wait. `RemoteSession::connect` and `join` are this waited for.
class Joining {
public:
    [[nodiscard]] static std::expected<Joining, std::string> connect(std::string_view address, const mlibs::crypto::SigningKey& identity, const mlibs::crypto::PublicKey& authority,
                                                                     Opens opens = {});
    [[nodiscard]] static std::expected<Joining, std::string> join(const Invitation& invitation, const mlibs::crypto::SigningKey& identity, std::string_view code = {}, Opens opens = {});
    Joining(Joining&&) noexcept;
    Joining& operator=(Joining&&) noexcept;
    ~Joining();
    // The session once it is made, once (null until then). Error, for good: no connection, another key, refused.
    [[nodiscard]] std::expected<std::unique_ptr<RemoteSession>, std::string> poll();

    struct State;

private:
    explicit Joining(std::unique_ptr<State> state);
    std::unique_ptr<State> state_;
};

// A relay (the plan 2026-12-21's CO1; `mstudio relay`): where a participant that cannot reach the authority connects
// instead. It forwards each message both ways as it came, unopened: the channel is Noise from the participant to the
// authority, so the relay carries ciphertext it holds no key to — it reads no request, forges none, and is no party to
// the handshake (the authority's key is checked by the participant through it). It is run by whoever needs it; no
// service is operated for it.
struct RelayOptions {
    // Where it listens (the loopback by default; `any_v4` for other machines; port 0: the system's choice).
    mcpplibs::os::net::endpoint at{mcpplibs::os::net::address::loopback_v4(), 0};
    // The authority it carries to, and the target there.
    mcpplibs::os::net::endpoint to{mcpplibs::os::net::address::loopback_v4(), 0};
    std::string target = "/agent";
    // Each message it carried, as it carried it (none: not told): what shows that it carries ciphertext alone.
    std::function<void(std::string_view message)> seen;
    std::chrono::milliseconds wait{5000};  // to reach the authority for a participant
};

class Relay {
public:
    [[nodiscard]] static std::expected<std::unique_ptr<Relay>, std::string> start(RelayOptions options);
    ~Relay();
    Relay(const Relay&) = delete;
    Relay& operator=(const Relay&) = delete;
    // Where it listens (the port the system chose).
    [[nodiscard]] mcpplibs::os::net::endpoint local() const;
    // Messages carried so far, both ways; participants carried now.
    [[nodiscard]] std::uint64_t carried() const noexcept;
    [[nodiscard]] std::size_t connected() const noexcept;
    // No more participants; those carried now cut off.
    void close();

    struct State;
    explicit Relay(std::unique_ptr<State> state);
private:
    std::unique_ptr<State> state_;
};

}  // namespace meng::agent::remote
