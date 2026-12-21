// meng.agent.remote (the feature `remote`; the plan's MK3, the design 2026-12-21 §4.8) — a session with a workspace's
// authority over the network. The authority is the server: a WebSocket (mlibs.http) whose binary messages are a
// Noise channel (`Noise_XX_25519_ChaChaPoly_SHA256`, mlibs.crypto.noise). The two parties authenticate each other by
// their static keys, so neither the channel's secrecy nor its authenticity rests on certificates. The authority admits
// a peer by its key: the key says who the participant is (an actor) and under which layer its session works (an
// invitation's grant, `control::restrictions_of`). A participant whose key is not admitted is refused when the
// handshake ends. A participant that finds another key where it expected the authority's ends the connection.
//
// What a participant asks is a request as a local session takes it. The authority serves it at its owner's safe
// point (`Authority::poll`) through the participant's session — decided, recorded under the participant's actor, its
// changes in the books every session shares — and sends the answer's records back over the channel.
//
//     auto authority = remote::Authority::start({&world}, {.key = authority_key, .admit = admit, .access = access});
//     auto session = remote::RemoteSession::connect((*authority)->local(), "/agent", my_key, authority_key.public_key());
//     (*session)->request(R"({"op":"subjects"})", print);     // answered once the owner polls
export module meng.agent.remote;

import std;
export import meng.agent;
export import meng.agent.control;
export import mlibs.crypto.noise;
import mcpplibs.os;

export namespace meng::agent::remote {

// Who a peer is, by its key: the actor its requests are decided and recorded as, and the layer its session works
// under (none: the access's policy alone).
struct Participant {
    openas::Actor actor{openas::Kind::agent, {}, {}};
    control::Restrictions restrictions;
};

struct AuthorityOptions {
    // The authority's static key: what a participant checks it is talking to.
    mlibs::crypto::noise::StaticKey key = mlibs::crypto::noise::StaticKey::generate();
    // Where it listens: the loopback by default; `any_v4` for other machines. Port 0: the system's choice.
    mcpplibs::os::net::endpoint at{mcpplibs::os::net::address::loopback_v4(), 0};
    std::string target = "/agent";
    // Who a peer's key is. None: refused when the handshake ends, with why (the connection closed 1008).
    std::function<std::expected<Participant, std::string>(const mlibs::crypto::noise::Key& peer)> admit;
    // The access every request is decided by and the books it shares with the owner's local sessions.
    std::shared_ptr<control::Access> access;
    std::shared_ptr<Facts> facts;
    std::shared_ptr<Changes> changes;
    std::shared_ptr<Claims> claims;
    std::shared_ptr<Approvals> approvals;
    std::shared_ptr<control::Levels> levels;
    std::function<double()> clock;
    // How long a handshake may take before the connection is given up.
    std::chrono::milliseconds wait{5000};
};

class Authority {
public:
    [[nodiscard]] static std::expected<std::unique_ptr<Authority>, std::string> start(std::vector<Subject*> subjects, AuthorityOptions options);
    ~Authority();
    Authority(const Authority&) = delete;
    Authority& operator=(const Authority&) = delete;

    // Where it listens (the port the system chose).
    [[nodiscard]] mcpplibs::os::net::endpoint local() const;
    // The authority's public key: what a participant expects.
    [[nodiscard]] const mlibs::crypto::noise::Key& public_key() const noexcept;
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

// A session with an authority over the network, the same as a local one: what `request` sends is answered by the
// authority's subjects (when its owner polls), as the participant this key is. `request` waits for the answer's result.
class RemoteSession final : public Session {
public:
    // The channel made: the WebSocket at `at` and `target`, then the handshake as the initiator. Error: no connection,
    // another key where `authority` was expected, or the authority refused this key (its reason).
    [[nodiscard]] static std::expected<std::unique_ptr<RemoteSession>, std::string>
    connect(mcpplibs::os::net::endpoint at, std::string_view target, const mlibs::crypto::noise::StaticKey& key, const mlibs::crypto::noise::Key& authority,
            std::chrono::milliseconds patience = std::chrono::milliseconds(5000));
    ~RemoteSession() override;
    // One request; each record of its answer given to `reply` as it arrives, the result last. A connection lost ends it
    // with an error record (`unavailable`) and a result of exit code 1.
    void request(std::string_view line, const Reply& reply) override;
    // The handshake's hash: the same on both sides, what a signature binds a request to (MK4).
    [[nodiscard]] const std::vector<std::uint8_t>& binding() const noexcept;

    struct State;
    explicit RemoteSession(std::unique_ptr<State> state);
private:
    std::unique_ptr<State> state_;
};

}  // namespace meng::agent::remote
