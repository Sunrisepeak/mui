// Remote sessions (the plan's MK3 and MK4; the design 2026-12-21 §4.8): a participant reaches an authority's subjects
// over a WebSocket whose messages are a Noise XX channel keyed by the parties' Ed25519 identities. A participant is
// admitted by a key the authority knows or by an invitation the authority signed (for one key, or for whoever holds its
// one-time code, bound to the first key that uses it); the admission decides its actor and its layer. Every request
// is signed over the handshake's hash, a rising number and the line, and its facts keep the signature, which an audit
// verifies from the book alone. Forged, ended, used and revoked invitations, requests sent again or altered, and
// revoked keys are refused with the way out; a revocation closes the revoked session at once. The authority's own
// operations (invite, revoke, set the policy) are the owner's, the host's, and a participant's whose grant names them.
import std;
import openas;
import meng.agent;
import meng.agent.control;
import meng.agent.remote;
import mlibs.crypto;
import mlibs.json;
import mlibs.hash;
import mcpplibs.os;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace control = meng::agent::control;
namespace remote = meng::agent::remote;
namespace crypto = mlibs::crypto;

namespace {

// A listening socket on the loopback. A page has none (its sockets are a WebSocket proxy's), and
// node gives one only with its `ws` package: there the cases that listen are skipped, never passed.
const capability loopback_listening{
    "loopback listening", {.test = [] { return mcpplibs::os::net::loopback_listener::listen(0).has_value(); }}};

// A tally: `tally.add` adds to it (reversible), `tally.read` reads it, `tally.wipe` begins it again (irreversible).
class Tally final : public agent::Subject {
public:
    std::string_view name() const noexcept override { return "tally"; }
    std::string_view interface_name() const noexcept override { return "example.tally@1"; }
    agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override {
        static constexpr std::array<control::Parameter, 1> parameters{{{"by", "integer", "how much", true}}};
        static constexpr std::array<control::CatalogEntry, 3> all{{
            {{"tally.add", openas::Effect::reversible, false}, "Add to the tally", parameters, "json", control::Cost::instant, "tally.add of the opposite", false, false, false},
            {{"tally.read", openas::Effect::read, false}, "The tally", {}, "json", control::Cost::instant, "", false, false, false},
            {{"tally.wipe", openas::Effect::irreversible, false}, "The tally begun again", {}, "json", control::Cost::instant, "", false, false, false},
        }};
        return all;
    }
    control::Guide guide() const noexcept override { return {"A tally.", {}}; }
    std::uint64_t state_hash() const override { return static_cast<std::uint64_t>(count) + 1; }
    void operate(std::string_view operation, const agent::Request& request, agent::Answer& answer) override {
        if (operation == "tally.add") {
            count += request["by"].integer().value_or(1);
            answer.changed("", "count", "set", std::to_string(count));
        }
        if (operation == "tally.wipe") {
            count = 0;
            answer.changed("", "count", "set", "0");
        }
        answer.data(std::format(R"({{"count":{}}})", count));
    }
    std::int64_t count = 0;
};

// A network between two machines, emulated: what passes through waits `delay` each way, and `cut` drops every
// connection through it at once (a cable pulled), after which new ones go through again.
class Link {
public:
    Link(mcpplibs::os::net::endpoint to, std::chrono::milliseconds delay) : to_(to), delay_(delay) {
        auto listening = mcpplibs::os::net::listen({mcpplibs::os::net::address::loopback_v4(), 0});
        expect(fatal(listening.has_value()));
        listener_ = std::move(*listening);
        at_ = *mcpplibs::os::net::local(listener_);
        accepting_ = std::jthread([this](std::stop_token stop) {
            while (!stop.stop_requested()) {
                auto accepted = listener_.accept_for(std::chrono::milliseconds(20));
                if (!accepted || !*accepted) continue;
                auto far = mcpplibs::os::net::connect(to_);
                if (!far) continue;
                auto pair = std::make_shared<Pair>();
                pair->near = std::move(**accepted);
                pair->far = std::move(*far);
                pair->up = std::jthread([this, pair] { pump(pair->near, pair->far, pair->cut); });
                pair->down = std::jthread([this, pair] { pump(pair->far, pair->near, pair->cut); });
                std::scoped_lock lock(mutex_);
                pairs_.push_back(pair);
            }
        });
    }
    ~Link() {
        accepting_.request_stop();
        accepting_.join();
        cut();
    }
    [[nodiscard]] mcpplibs::os::net::endpoint at() const { return at_; }
    void cut() {
        std::vector<std::shared_ptr<Pair>> pairs;
        {
            std::scoped_lock lock(mutex_);
            pairs.swap(pairs_);
        }
        for (const auto& pair : pairs) {
            pair->cut = true;
            pair->near.shutdown();
            pair->far.shutdown();
            if (pair->up.joinable()) pair->up.join();
            if (pair->down.joinable()) pair->down.join();
        }
    }
private:
    struct Pair {
        mcpplibs::os::ipc::connection near, far;
        std::jthread up, down;
        std::atomic<bool> cut{false};
    };
    void pump(mcpplibs::os::ipc::connection& from, mcpplibs::os::ipc::connection& to, const std::atomic<bool>& cut) const {
        while (!cut) {
            auto got = from.read_for(std::chrono::milliseconds(5));
            if (!got) break;
            if (!*got) continue;
            if ((*got)->empty()) break;
            std::this_thread::sleep_for(delay_);
            if (cut || !to.write(**got)) break;
        }
        to.shutdown_write();
    }
    mcpplibs::os::net::endpoint to_, at_{};
    std::chrono::milliseconds delay_;
    mcpplibs::os::ipc::listener listener_;
    std::jthread accepting_;
    std::mutex mutex_;
    std::vector<std::shared_ptr<Pair>> pairs_;
};

// What a request was answered with.
struct Said {
    std::vector<std::string> records;
    [[nodiscard]] bool done() const { return !records.empty() && records.back().contains("\"exitCode\":0"); }
    // What it was answered with (its `data`).
    [[nodiscard]] std::optional<mlibs::json::Document> data() const {
        for (const std::string& record : records)
            if (const auto read = mlibs::json::Document::parse(record, "record"); read && read->root()["kind"].text() == "data")
                if (auto held = mlibs::json::Document::parse(read->root()["data"].dump(), "data")) return std::move(*held);
        return std::nullopt;
    }
    [[nodiscard]] std::string all() const {
        std::string out;
        for (const std::string& record : records) out += record + "\n";
        return out;
    }
};

// A request sent from another thread while the owner polls, as a participant's program and the authority's run apart.
Said asked(remote::Authority& authority, const std::function<void(const agent::Reply&)>& send) {
    Said out;
    std::atomic<bool> finished{false};
    std::jthread participant([&] {
        send([&](std::string_view record) { out.records.emplace_back(record); });
        finished = true;
    });
    while (!finished) {
        authority.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return out;
}
Said asked(remote::Authority& authority, agent::Session& session, std::string_view line) {
    return asked(authority, [&](const agent::Reply& reply) { session.request(line, reply); });
}

// The owner polls until `done` holds, or a second passes.
bool polled_until(remote::Authority& authority, const std::function<bool()>& done) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    while (!done() && std::chrono::steady_clock::now() < deadline) {
        authority.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return done();
}

std::chrono::sys_seconds at(std::string_view text) { return *openas::parse_time(text); }

// What `work` gives, done on another thread while the owner polls (a participant's call that waits for answers).
template <class Work>
auto while_polled(remote::Authority& authority, Work work) {
    std::optional<std::invoke_result_t<Work>> out;
    std::atomic<bool> finished{false};
    {
        std::jthread participant([&] {
            out.emplace(work());
            finished = true;
        });
        while (!finished) {
            authority.poll();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    return std::move(*out);
}

// An authority over a tally and a book, with an identity made from `seed` (the same identity across its restarts).
std::unique_ptr<remote::Authority> authority_of(Tally& tally, std::shared_ptr<agent::Facts> facts, std::span<const std::uint8_t> seed, const crypto::PublicKey& ada) {
    auto started = remote::Authority::start({&tally}, {.identity = *crypto::SigningKey::from_seed(seed),
                                                       .owner = {},
                                                       .at = {mcpplibs::os::net::address::loopback_v4(), 0},
                                                       .target = "/agent",
                                                       .address = {},
                                                       .admit = [ada](const crypto::PublicKey& identity) -> std::expected<remote::Participant, std::string> {
                                                           if (identity != ada) return std::unexpected(std::string("an unknown key"));
                                                           return remote::Participant{.actor = {openas::Kind::agent, "ada", {}}, .restrictions = {}};
                                                       },
                                                       .trust = {},
                                                       .access = {},
                                                       .facts = std::move(facts),
                                                       .changes = {},
                                                       .claims = {},
                                                       .approvals = {},
                                                       .levels = {},
                                                       .clock = {},
                                                       .wait = std::chrono::milliseconds(5000)});
    expect(fatal(started.has_value())) << (started ? "" : started.error());
    return std::move(*started);
}

// A yard of two seats at the pace lockstep (D-395): each step mixes in the actions given for it, in the order of the
// seats; the owner's loop steps it when every seated participant has acted.
class Yard final : public agent::Subject {
public:
    std::string_view name() const noexcept override { return "yard"; }
    std::string_view interface_name() const noexcept override { return "example.yard@1"; }
    agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override {
        static constexpr std::array<control::Parameter, 2> parameters{{{"seat", "string", "the seat it acts from", false}, {"move", "integer", "how far", false}}};
        static constexpr std::array<control::CatalogEntry, 1> all{
            {{{"yard.act", openas::Effect::reversible, false}, "Act from a seat", parameters, "json", control::Cost::instant, "", false, false, false}}};
        return all;
    }
    control::Guide guide() const noexcept override { return {"A yard of seats.", {}}; }
    std::vector<agent::SeatInfo> seats() const override { return {{"runner", "player", "human", {"*"}}, {"guard", "senses", "human", {"agent:*"}}}; }
    void seated(std::string_view at, std::string_view actor, bool sitting) override {
        sitting ? gate.sat(at) : gate.stood(at);
        told.push_back(std::format("{} {} {}", sitting ? "sat" : "stood", at, actor.substr(0, actor.find(';'))));
    }
    std::uint64_t state_hash() const override { return value; }
    void operate(std::string_view, const agent::Request& request, agent::Answer& answer) override {
        const std::string seat(request["seat"].text().value_or(""));
        const auto at = gate.act(seat, step, step);
        if (!at) return answer.fail(openas::error_code::refused, at.error(), openas::exit_code::failed);
        inputs.record({*at, seat, openas::format(request.actor), std::to_string(request["move"].integer().value_or(0))});
        answer.data(std::format(R"({{"effective":{}}})", *at));
    }
    // The owner's loop: a step when the pace allows.
    bool tick() {
        if (!gate.ready(step)) return false;
        for (const agent::Input& input : inputs.at(step)) value = mlibs::hash::fnv1a(std::format("{} {} {}", value, input.seat, input.action));
        gate.stepped(step++);
        return true;
    }
    agent::Gate gate{agent::Pace::lockstep};
    agent::Inputs inputs;
    std::uint64_t value = 0, step = 0;
    std::vector<std::string> told;
};

std::vector<std::string> lines_of(const std::filesystem::path& file) {
    std::vector<std::string> lines;
    std::ifstream in(file, std::ios::binary);
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    return lines;
}

struct World {
    Tally tally;
    std::shared_ptr<control::Access> access = std::make_shared<control::Access>(control::policy_of(control::Level::edit, std::vector<std::string>{}));
    std::shared_ptr<agent::Facts> facts = std::make_shared<agent::Facts>();
    std::shared_ptr<control::Levels> levels = std::make_shared<control::Levels>();
    std::shared_ptr<agent::Changes> changes = std::make_shared<agent::Changes>();
    crypto::SigningKey ada = crypto::SigningKey::generate();
    crypto::SigningKey owner = crypto::SigningKey::generate();
    std::shared_ptr<agent::Approvals> approvals;
    std::unique_ptr<remote::Authority> authority;
    explicit World(control::Restrictions restrictions = {}, std::shared_ptr<agent::Approvals> keeps = {}) : approvals(std::move(keeps)) {
        auto started = remote::Authority::start({&tally}, {.identity = crypto::SigningKey::generate(),
                                                           .owner = owner.public_key(),
                                                           .at = {mcpplibs::os::net::address::loopback_v4(), 0},
                                                           .target = "/agent",
                                                           .address = {},
                                                           .admit = [this, restrictions](const crypto::PublicKey& identity) -> std::expected<remote::Participant, std::string> {
                                                               if (identity != ada.public_key()) return std::unexpected(std::string("an unknown key"));
                                                               return remote::Participant{.actor = {openas::Kind::agent, "ada", {}}, .restrictions = restrictions};
                                                           },
                                                           .trust = {},
                                                           .access = access,
                                                           .facts = facts,
                                                           .changes = changes,
                                                           .claims = {},
                                                           .approvals = approvals,
                                                           .levels = levels,
                                                           .clock = {},
                                                           .wait = std::chrono::milliseconds(5000)});
        expect(fatal(started.has_value())) << (started ? "" : started.error());
        authority = std::move(*started);
    }
    // The authority's host: a local session with its subjects and the authority's own.
    [[nodiscard]] std::unique_ptr<agent::SubjectSession> host() {
        return std::make_unique<agent::SubjectSession>(std::vector<agent::Subject*>{&tally, &authority->subject()},
                                                       agent::SessionOptions{.access = access, .actor = {openas::Kind::person, "host", {}}, .facts = facts, .levels = levels});
    }
    [[nodiscard]] std::unique_ptr<remote::RemoteSession> connected(const crypto::SigningKey& identity, std::optional<mcpplibs::os::net::endpoint> through = std::nullopt) {
        auto session = remote::RemoteSession::connect(through.value_or(authority->local()), "/agent", identity, authority->public_key());
        expect(fatal(session.has_value())) << (session ? "" : session.error());
        return std::move(*session);
    }
    [[nodiscard]] remote::Invited invited(std::string_view grant, std::optional<crypto::PublicKey> to = std::nullopt) {
        auto made = authority->invite(*openas::parse_grant(grant), to);
        expect(fatal(made.has_value())) << (made ? "" : made.error());
        return std::move(*made);
    }
};

Said local(agent::Session& session, std::string_view line) {
    Said out;
    session.request(line, [&](std::string_view record) { out.records.emplace_back(record); });
    return out;
}

// The last fact of an operation.
std::optional<agent::Fact> last_fact(const agent::Facts& facts, std::string_view operation) {
    const auto all = facts.read({.limit = 256});
    for (auto fact = all.rbegin(); fact != all.rend(); ++fact)
        if (fact->operation == operation) return *fact;
    return std::nullopt;
}

}  // namespace

static UTest cases{"agent.remote", loopback_listening, [] {
    "two participants over an emulated network edit at once; each has every change pushed in order, the last one included"_test = [] {
        World world;
        Link link(world.authority->local(), std::chrono::milliseconds(15));
        auto ada = world.connected(world.ada, link.at());
        auto owner = world.connected(world.owner, link.at());
        std::atomic<int> subscribed{0}, finished{0};
        std::atomic<std::uint64_t> target{0};
        struct Seen {
            std::vector<std::int64_t> values;
            std::size_t coalesced = 0;
            bool ok = true;
        };
        Seen seen_by_ada, seen_by_owner;
        const auto participant = [&](remote::RemoteSession& session, Seen& seen) {
            const auto keep = [&](const remote::Pushed& pushed) {
                seen.coalesced += pushed.coalesced;
                for (const std::string& change : pushed.changes)
                    if (auto parsed = mlibs::json::Document::parse(change, "change")) seen.values.push_back(std::stoll(parsed->root()["value"].text().value_or(parsed->root()["value"].dump())));
            };
            seen.ok = session.subscribe().has_value();
            ++subscribed;
            while (subscribed < 2) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            for (int count = 0; count < 10; ++count) {
                Said said;
                session.request(R"({"op":"tally.add"})", [&](std::string_view record) { said.records.emplace_back(record); });
                seen.ok = seen.ok && said.done();
                session.poll(keep);
            }
            ++finished;
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while ((target == 0 || session.cursor() < target) && std::chrono::steady_clock::now() < deadline) {
                session.poll(keep);
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
        };
        {
            std::jthread first([&] { participant(*ada, seen_by_ada); }), second([&] { participant(*owner, seen_by_owner); });
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
            while (std::chrono::steady_clock::now() < deadline && !(finished == 2 && ada->cursor() >= target && owner->cursor() >= target && target > 0)) {
                world.authority->poll();
                if (finished == 2 && target == 0) target = world.changes->last();
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
        }
        expect(world.tally.count == 20);
        for (const Seen* seen : {&seen_by_ada, &seen_by_owner}) {
            expect(seen->ok) << "every request answered done";
            expect(!seen->values.empty() && seen->values.back() == 20) << "the last value pushed";
            expect(std::ranges::is_sorted(seen->values)) << "in the order published";
            expect(seen->values.size() + seen->coalesced == 20u) << seen->values.size() << " pushed, " << seen->coalesced << " folded";
        }
        expect(ada->round_trip().has_value() || world.authority->connected() == 2u);
    };

    "the owner hands the workspace on: sessions close saying where, joins follow the handoff, a kept head checks through it, a fork does not"_test = [] {
        const auto directory = std::filesystem::temp_directory_path() / "openmui-tests" / "agent-remote";
        const auto book = directory / "handoff.jsonl";
        std::filesystem::create_directories(directory);
        std::filesystem::remove(book);
        World world;
        world.authority = authority_of(world.tally, agent::Facts::kept_in(book), crypto::SigningKey::generate().seed().view(), world.ada.public_key());
        // The old one's owner is its own identity here (authority_of names none): its host hands it on.
        auto ada = world.connected(world.ada);
        const crypto::SigningKey bea = crypto::SigningKey::generate();
        const remote::Invited invited = world.invited("agent:bea=reversible@tally.*");
        auto bea_session = remote::RemoteSession::join(invited.invitation, bea, invited.code);
        expect(fatal(bea_session.has_value())) << (bea_session ? "" : bea_session.error());
        expect(asked(*world.authority, *ada, R"({"op":"tally.add"})").done());
        auto checked_first = while_polled(*world.authority, [&] { return ada->check(); });
        expect(fatal(checked_first.has_value())) << (checked_first ? "" : checked_first.error());
        const std::optional<remote::SignedHead> kept = *checked_first;
        // Where the new one will listen, and its key.
        std::uint16_t port = 0;
        {
            auto probe = mcpplibs::os::net::listen({mcpplibs::os::net::address::loopback_v4(), 0});
            port = mcpplibs::os::net::local(*probe)->port;
        }
        const crypto::SigningKey next_identity = crypto::SigningKey::generate();
        const std::string there = std::format("127.0.0.1:{}", port);
        const crypto::Signature forged_owner = bea.sign("handoff-owner@1");
        expect(!world.authority->hand_off(next_identity.public_key(), there, forged_owner).has_value()) << "not the owner's signature";
        auto handed = world.authority->hand_off(next_identity.public_key(), there);
        expect(fatal(handed.has_value())) << (handed ? "" : handed.error());
        expect(remote::verify(*handed).has_value() && remote::read_handoff(handed->json())->json() == handed->json());
        expect(polled_until(*world.authority, [&] { return world.authority->connected() == 0u; })) << "every session closed";
        Said closed;
        ada->request(R"({"op":"tally.read"})", [&](std::string_view record) { closed.records.emplace_back(record); });
        expect(!closed.done() && closed.all().contains("moved to " + there)) << closed.all();
        // The new authority: the old one's book and trust, and the handoff.
        auto next = remote::Authority::start({&world.tally}, {.identity = *crypto::SigningKey::from_seed(next_identity.seed().view()),
                                                              .owner = {},
                                                              .at = *mcpplibs::os::net::endpoint::parse(there),
                                                              .target = "/agent",
                                                              .address = {},
                                                              .admit = [&](const crypto::PublicKey& identity) -> std::expected<remote::Participant, std::string> {
                                                                  if (identity != world.ada.public_key()) return std::unexpected(std::string("an unknown key"));
                                                                  return remote::Participant{.actor = {openas::Kind::agent, "ada", {}}, .restrictions = {}};
                                                              },
                                                              .trust = world.authority->trust(),
                                                              .handoff = *handed,
                                                              .access = {},
                                                              .facts = agent::Facts::kept_in(book),
                                                              .changes = {},
                                                              .claims = {},
                                                              .approvals = {},
                                                              .levels = {},
                                                              .clock = {},
                                                              .wait = std::chrono::milliseconds(5000)});
        expect(fatal(next.has_value())) << (next ? "" : next.error());
        // Joins at the old address follow the handoff: a key it knows, and an invitation of the old one.
        auto followed = remote::RemoteSession::connect(world.authority->local(), "/agent", world.ada, world.authority->public_key());
        expect(fatal(followed.has_value())) << (followed ? "" : followed.error());
        expect(asked(**next, **followed, R"({"op":"tally.add"})").done());
        auto checked = while_polled(**next, [&] { return (*followed)->check(kept); });
        expect(checked.has_value() && checked->authority == next_identity.public_key()) << (checked ? "" : checked.error());
        auto bea_again = remote::RemoteSession::join(invited.invitation, bea);
        expect(bea_again.has_value()) << (bea_again ? "" : bea_again.error());
        // A fork: the same book, another key, no handoff.
        auto fork = authority_of(world.tally, agent::Facts::kept_in(book), crypto::SigningKey::generate().seed().view(), world.ada.public_key());
        auto at_fork = remote::RemoteSession::connect(fork->local(), "/agent", world.ada, fork->public_key());
        expect(fatal(at_fork.has_value()));
        auto forked = while_polled(*fork, [&] { return (*at_fork)->check(kept); });
        expect(!forked.has_value() && forked.error().contains("fork")) << (forked ? "it followed" : forked.error());
    };

    "a participant that does not read is pushed less: what changed meanwhile arrives folded to its last value"_test = [] {
        World world;
        auto ada = world.connected(world.ada);
        auto owner = world.connected(world.owner);
        auto subscribed = while_polled(*world.authority, [&] { return ada->subscribe(); });
        expect(fatal(subscribed.has_value())) << (subscribed ? "" : subscribed.error());
        for (int count = 0; count < 10; ++count) expect(asked(*world.authority, *owner, R"({"op":"tally.add"})").done());
        std::vector<remote::Pushed> pushes;
        while_polled(*world.authority, [&] {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
            while (ada->cursor() < world.changes->last() && std::chrono::steady_clock::now() < deadline) {
                ada->poll([&](const remote::Pushed& pushed) { pushes.push_back(pushed); });
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            return 0;
        });
        expect(fatal(eq(pushes.size(), std::size_t{2}))) << "one pushed at once, one when it was taken";
        expect(pushes[0].changes.size() == 1u && pushes[1].changes.size() == 1u && pushes[1].coalesced == 8u);
        expect(pushes[1].changes[0].contains(R"("value":"10")") || pushes[1].changes[0].contains(R"("value":10)")) << pushes[1].changes[0];
        expect(ada->cursor() == world.changes->last());
    };

    "a lost connection is resumed from its cursor: what changed meanwhile arrives, and nothing from before it"_test = [] {
        World world;
        Link link(world.authority->local(), std::chrono::milliseconds(5));
        auto owner = world.connected(world.owner);
        auto first = world.connected(world.ada, link.at());
        expect(while_polled(*world.authority, [&] { return first->subscribe(); }).has_value());
        for (int count = 0; count < 3; ++count) expect(asked(*world.authority, *owner, R"({"op":"tally.add"})").done());
        while_polled(*world.authority, [&] {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
            while (first->cursor() < world.changes->last() && std::chrono::steady_clock::now() < deadline) {
                first->poll({});
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            return 0;
        });
        const std::uint64_t kept = first->cursor();
        expect(kept == world.changes->last());
        link.cut();
        const Said lost = asked(*world.authority, *first, R"({"op":"tally.read"})");
        expect(!lost.done() && lost.all().contains("unavailable")) << lost.all();
        for (int count = 0; count < 2; ++count) expect(asked(*world.authority, *owner, R"({"op":"tally.add","by":10})").done());
        auto second = world.connected(world.ada, link.at());
        auto resumed = while_polled(*world.authority, [&] { return second->subscribe(kept); });
        expect(resumed.has_value() && *resumed == kept);
        std::vector<remote::Pushed> pushes;
        while_polled(*world.authority, [&] {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
            while (second->cursor() < world.changes->last() && std::chrono::steady_clock::now() < deadline) {
                second->poll([&](const remote::Pushed& pushed) { pushes.push_back(pushed); });
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            return 0;
        });
        std::size_t changes = 0, folded = 0;
        for (const remote::Pushed& pushed : pushes) {
            changes += pushed.changes.size();
            folded += pushed.coalesced;
            expect(!pushed.lost);
        }
        expect(changes + folded == 2u && second->cursor() == world.changes->last()) << changes << " + " << folded;
        expect(world.tally.count == 23);
    };

    "a participant keeps the head the authority signed: an honest restart follows from it; a history rewritten since is found"_test = [] {
        Tally tally;
        const auto directory = std::filesystem::temp_directory_path() / "openmui-tests" / "agent-remote";
        const auto book = directory / "facts.jsonl", rewritten_book = directory / "rewritten.jsonl";
        std::filesystem::create_directories(directory);
        std::filesystem::remove(book);
        std::filesystem::remove(rewritten_book);
        const crypto::SigningKey authority_identity = crypto::SigningKey::generate();
        const auto seed = authority_identity.seed();
        const crypto::SigningKey ada = crypto::SigningKey::generate();
        std::optional<remote::SignedHead> kept;
        {
            auto authority = authority_of(tally, agent::Facts::kept_in(book), seed.view(), ada.public_key());
            auto session = remote::RemoteSession::connect(authority->local(), "/agent", ada, authority->public_key());
            expect(fatal(session.has_value())) << (session ? "" : session.error());
            for (int count = 0; count < 3; ++count) expect(asked(*authority, **session, R"({"op":"tally.add"})").done());
            auto checked = while_polled(*authority, [&] { return (*session)->check(); });
            expect(fatal(checked.has_value())) << (checked ? "" : checked.error());
            expect(checked->head.count >= 3u && checked->authority == authority->public_key() && (*session)->head().has_value());
            expect(checked->head == authority->head().head);
            kept = *checked;
        }
        {
            // The same book again: the head it signs now follows from the one kept.
            auto authority = authority_of(tally, agent::Facts::kept_in(book), seed.view(), ada.public_key());
            auto session = remote::RemoteSession::connect(authority->local(), "/agent", ada, authority->public_key());
            expect(fatal(session.has_value())) << (session ? "" : session.error());
            expect(asked(*authority, **session, R"({"op":"tally.add"})").done());
            auto checked = while_polled(*authority, [&] { return (*session)->check(kept); });
            expect(checked.has_value() && checked->head.count > kept->head.count) << (checked ? "" : checked.error());
        }
        {
            // The book rewritten by its authority: the first fact changed and every link made again. The book alone
            // verifies; the head the participant kept does not follow.
            std::ofstream out(rewritten_book, std::ios::binary);
            mlibs::hash::Digest previous{};
            std::uint64_t index = 0;
            for (std::string line : lines_of(book)) {
                std::string entry = line.substr(0, line.find(",\"link\":\"")) + "}";
                if (index == 0) entry.replace(entry.find("agent"), 5, "other");
                previous = mlibs::hash::link_hash(previous, index++, mlibs::hash::sha256(entry));
                out << entry.substr(0, entry.size() - 1) << ",\"link\":\"" << mlibs::hash::hex(previous) << "\"}\n";
            }
        }
        auto rewritten = agent::Facts::kept_in(rewritten_book);
        expect(rewritten->verify().has_value()) << "a chain made again is a chain";
        auto authority = authority_of(tally, rewritten, seed.view(), ada.public_key());
        auto session = remote::RemoteSession::connect(authority->local(), "/agent", ada, authority->public_key());
        expect(fatal(session.has_value())) << (session ? "" : session.error());
        auto checked = while_polled(*authority, [&] { return (*session)->check(kept); });
        expect(!checked.has_value() && checked.error().contains("rewritten")) << (checked ? "it followed" : checked.error());
        // A head signed by another key is no head of this authority.
        remote::SignedHead forged = *kept;
        forged.head.count += 1;
        expect(!crypto::verify(forged.authority, forged.signed_text(), forged.signature).has_value());
        const auto read = remote::read_head(kept->json());
        expect(read.has_value() && read->json() == kept->json());
    };

    "a participant admitted by its key asks and changes; the fact names its actor and keeps its verified signature"_test = [] {
        World world;
        auto session = world.connected(world.ada);
        expect((session->binding().size() == 32u)) << "the handshake's hash binds the channel";
        expect(openas::short_form(session->actor()) == "agent:ada");
        const Said who = asked(*world.authority, *session, R"({"op":"subjects"})");
        expect(who.done() && who.all().contains("\"tally\"") && who.all().contains("\"authority\"")) << who.all();
        const Said added = asked(*world.authority, *session, R"({ "op" : "tally.add", "by" : 3 })");
        expect(added.done() && added.all().contains("\"count\":3")) << added.all();
        expect(world.tally.count == 3);
        const auto fact = last_fact(*world.facts, "tally.add");
        expect(fatal(fact.has_value()));
        expect(openas::short_form(fact->actor) == "agent:ada") << "the participant's actor, not what a line claims";
        expect(fact->request == R"({"op":"tally.add","by":3})") << "the line as JSON writes it: what was signed";
        const auto signer = remote::verify(*fact);
        expect(signer.has_value() && *signer == world.ada.public_key()) << (signer ? "another key" : signer.error());
        // The book's line read back verifies the same: an audit needs the book alone.
        const auto line = agent::json_of(*fact);
        expect(line.contains("\"seal\":{\"by\":")) << line;
        agent::Fact altered = *fact;
        altered.request = R"({"op":"tally.add","by":30})";
        expect(!remote::verify(altered).has_value()) << "a kept request altered after it was signed";
        expect(world.authority->connected() == 1u);
        const auto joined = last_fact(*world.facts, "join");
        expect(joined.has_value() && joined->outcome == "done" && joined->text.contains("agent:ada joined"));
    };

    "through a relay (CO1): the same requests answered, the relay carrying ciphertext alone — no request, no answer in clear"_test = [] {
        World world;
        std::vector<std::string> carried;
        std::mutex guard;
        auto relay = remote::Relay::start({.at = {mcpplibs::os::net::address::loopback_v4(), 0}, .to = world.authority->local(), .target = "/agent",
                                           .seen = [&](std::string_view message) {
                                               std::scoped_lock lock(guard);
                                               carried.emplace_back(message);
                                           },
                                           .wait = std::chrono::milliseconds(5000)});
        expect(fatal(relay.has_value())) << (relay ? "" : relay.error());
        auto session = world.connected(world.ada, (*relay)->local());
        expect(openas::short_form(session->actor()) == "agent:ada") << "the authority's key checked through the relay";
        const Said added = asked(*world.authority, *session, R"({"op":"tally.add","by":41})");
        expect(added.done() && added.all().contains("\"count\":41") && world.tally.count == 41) << added.all();
        expect((*relay)->carried() >= 4u && (*relay)->connected() == 1u);
        std::scoped_lock lock(guard);
        for (const std::string& message : carried)
            expect(!message.contains("tally.add") && !message.contains("\"count\"") && !message.contains("agent:ada")) << "a message in clear";
    };

    "joined and asked without waiting: several requests on their way at once, each answered to its own; a message longer than one of the channel's is whole both ways"_test = [] {
        World world;
        auto joining = remote::Joining::connect(std::format("ws://{}/agent", world.authority->local().to_string()), world.ada, world.authority->public_key());
        expect(fatal(joining.has_value())) << (joining ? "" : joining.error());
        std::unique_ptr<remote::RemoteSession> session;
        std::string why;
        expect(fatal(polled_until(*world.authority, [&] {
            if (session) return true;
            auto made = joining->poll();
            if (!made) why = made.error();
            else if (*made) session = std::move(*made);
            return session || !why.empty();
        }) && why.empty())) << why;
        expect(!joining->poll().has_value()) << "given once";
        session->live();
        std::map<int, Said> answers;
        for (int index = 0; index < 3; ++index)
            session->request(R"({"re":"mine","op":"tally.add","by":2})", [&answers, index](std::string_view record) { answers[index].records.emplace_back(record); });
        expect(answers.empty()) << "nothing waited for";
        const auto answered = [&](int index) { return answers.contains(index) && !answers[index].records.empty() && answers[index].records.back().contains("\"kind\":\"result\""); };
        expect(polled_until(*world.authority, [&] {
            session->poll();
            return answered(0) && answered(1) && answered(2);
        }));
        for (const auto& [index, said] : answers) expect(said.all().contains(std::format("\"count\":{}", 2 * (index + 1)))) << said.all();
        // 300 KB asked, and in the book's answer.
        const std::string note(300000, 'n');
        session->request(std::format(R"({{"op":"tally.note","text":"{}"}})", note), [&](std::string_view record) { answers[3].records.emplace_back(record); });
        session->request(R"({"op":"log","limit":2})", [&](std::string_view record) { answers[4].records.emplace_back(record); });
        expect(polled_until(*world.authority, [&] {
            session->poll();
            return answered(3) && answered(4);
        }));
        expect(answers[4].all().contains(note)) << answers[4].all().size();
        expect(session->lost().empty());
        // The authority gone: whoever waits is told, once.
        session->request(R"({"op":"tally.read"})", [&](std::string_view record) { answers[5].records.emplace_back(record); });
        world.authority.reset();
        for (int turn = 0; turn < 2000 && session->lost().empty(); ++turn) {
            session->poll();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        expect(!session->lost().empty() && answers[5].all().contains("unavailable") && answers[5].records.size() == 2u) << answers[5].all();
    };

    "an invitation as the link a page is opened by: its route read back whole; another route is none, a broken one is said"_test = [] {
        World world;
        auto invited = world.authority->invite(*openas::parse_grant("person:ben=reversible@*"));
        expect(fatal(invited.has_value()));
        const std::string route = remote::join_route(invited->invitation, invited->code);
        expect(std::ranges::all_of(route, [](char letter) { return std::isalnum(static_cast<unsigned char>(letter)) || letter == '-' || letter == '_' || letter == ':'; })) << route;
        const auto read = remote::read_join_route(route);
        expect(fatal(read.has_value() && read->has_value()));
        expect((*read)->invitation.json() == invited->invitation.json() && (*read)->code == invited->code);
        expect(remote::read_join_route("en/start").has_value() && !remote::read_join_route("en/start")->has_value());
        expect(!remote::read_join_route("join:nothing").has_value());
    };

    "another key where the authority's was expected ends the connection; a key not admitted is refused with why"_test = [] {
        World world;
        const crypto::SigningKey stranger = crypto::SigningKey::generate();
        auto wrong_authority = remote::RemoteSession::connect(world.authority->local(), "/agent", world.ada, stranger.public_key());
        expect(!wrong_authority && wrong_authority.error().contains("not the authority's expected")) << (wrong_authority ? "connected" : wrong_authority.error());
        auto refused = remote::RemoteSession::connect(world.authority->local(), "/agent", stranger, world.authority->public_key());
        expect(!refused && refused.error().contains("an unknown key")) << (refused ? "connected" : refused.error());
        expect(world.tally.count == 0);
        world.authority->poll();
        const auto fact = last_fact(*world.facts, "join");
        expect(fact.has_value() && fact->outcome == "refused") << "a refusal is on record";
    };

    "the layer the key brings narrows the participant: reading alone, a change refused with its basis"_test = [] {
        World world(control::restrictions_of(control::Level::observe, std::vector<std::string>{}));
        auto session = world.connected(world.ada);
        expect(asked(*world.authority, *session, R"({"op":"tally.read"})").done());
        const Said refused = asked(*world.authority, *session, R"({"op":"tally.add","by":1})");
        expect(!refused.done() && refused.all().contains("refused")) << refused.all();
        expect(world.tally.count == 0);
    };

    "a lost authority ends a request with `unavailable`, never a wait without end"_test = [] {
        World world;
        auto session = world.connected(world.ada);
        world.authority->close();
        Said lost;
        session->request(R"({"op":"tally.read"})", [&](std::string_view record) { lost.records.emplace_back(record); });
        expect(!lost.done() && lost.all().contains("unavailable")) << lost.all();
    };

    "an invitation with a code admits its holder as the grant's actor, binds the code to that key, and refuses another"_test = [] {
        World world;
        const remote::Invited invited = world.invited("agent:bea=reversible@tally.*");
        expect(!invited.code.empty() && !invited.invitation.to.has_value());
        // Its JSON is the same invitation, the same bytes.
        const auto read = remote::read_invitation(invited.invitation.json());
        expect(fatal(read.has_value())) << (read ? "" : read.error());
        expect(read->json() == invited.invitation.json());
        const crypto::SigningKey bea = crypto::SigningKey::generate();
        auto without = remote::RemoteSession::join(invited.invitation, bea);
        expect(!without && without.error().contains("join with the code")) << (without ? "joined" : without.error());
        auto wrong = remote::RemoteSession::join(invited.invitation, bea, "0000-0000-0000-0000");
        expect(!wrong && wrong.error().contains("not the invitation's")) << (wrong ? "joined" : wrong.error());
        auto session = remote::RemoteSession::join(invited.invitation, bea, invited.code);
        expect(fatal(session.has_value())) << (session ? "" : session.error());
        expect(openas::short_form((*session)->actor()) == "agent:bea");
        expect(asked(*world.authority, **session, R"({"op":"tally.add","by":2})").done());
        expect(world.tally.count == 2);
        // Outside its grant: refused.
        const Said outside = asked(*world.authority, **session, R"({"op":"authority.who"})");
        expect(!outside.done() && outside.all().contains("refused")) << outside.all();
        // The code is bound: another key with it is refused; the same key joins again without it.
        const crypto::SigningKey cy = crypto::SigningKey::generate();
        auto used = remote::RemoteSession::join(invited.invitation, cy, invited.code);
        expect(!used && used.error().contains("used by another key")) << (used ? "joined" : used.error());
        auto again = remote::RemoteSession::join(invited.invitation, bea);
        expect(again.has_value()) << (again ? "" : again.error());
        const remote::Trust trust = world.authority->trust();
        expect(trust.bound.size() == 1u && trust.bound.begin()->second == bea.public_key());
        const auto kept = remote::read_trust(trust.json());
        expect(kept.has_value() && kept->json() == trust.json()) << (kept ? kept->json() : kept.error());
    };

    "a forged, altered, ended or misdirected invitation is refused; the authority's key unlike the invitation's fails the handshake"_test = [] {
        World world;
        const crypto::SigningKey bea = crypto::SigningKey::generate();
        // Altered after it was signed: a wider effect.
        remote::Invited invited = world.invited("agent:bea=reversible@tally.*", bea.public_key());
        remote::Invitation altered = invited.invitation;
        altered.grant.effect = openas::Effect::irreversible;
        auto forged = remote::RemoteSession::join(altered, bea);
        expect(!forged && forged.error().contains("not this authority's")) << (forged ? "joined" : forged.error());
        // Signed by another key that claims to be the authority: the handshake shows the real one.
        const crypto::SigningKey stranger = crypto::SigningKey::generate();
        remote::Invitation impostor = invited.invitation;
        impostor.authority = stranger.public_key();
        impostor.signature = stranger.sign(impostor.signed_text());
        auto handshake = remote::RemoteSession::join(impostor, bea);
        expect(!handshake && handshake.error().contains("not the authority's expected")) << (handshake ? "joined" : handshake.error());
        // To another workspace of the same authority's key: read, and altered to say this one.
        remote::Invitation elsewhere = invited.invitation;
        elsewhere.workspace = std::string(32, 'a');
        const auto other = remote::RemoteSession::join(elsewhere, bea);
        expect(!other && other.error().contains("not this authority's")) << (other ? "joined" : other.error());
        const auto read = remote::read_invitation(invited.invitation.json());
        expect(read.has_value() && read->workspace == world.authority->trust().workspace && read->copy_name() == invited.invitation.copy_name()) << invited.invitation.json();
        elsewhere.workspace = "../..";
        expect(!remote::read_invitation(elsewhere.json())) << "a name of a directory is a number, never a path";
        // For another key.
        auto misdirected = remote::RemoteSession::join(invited.invitation, world.ada);
        expect(!misdirected && misdirected.error().contains("is for the key")) << (misdirected ? "joined" : misdirected.error());
        // Ended: its end passed on the access's clock.
        const remote::Invited ending = world.invited("agent:bea=reversible@tally.*|until=2026-12-31T00:00:00Z", bea.public_key());
        world.access->set_clock([] { return at("2027-01-01T00:00:00Z"); });
        auto ended = remote::RemoteSession::join(ending.invitation, bea);
        expect(!ended && ended.error().contains("ended at 2026-12-31")) << (ended ? "joined" : ended.error());
        world.access->set_clock([] { return at("2026-12-30T00:00:00Z"); });
        auto in_time = remote::RemoteSession::join(ending.invitation, bea);
        expect(fatal(in_time.has_value())) << (in_time ? "" : in_time.error());
        expect(asked(*world.authority, **in_time, R"({"op":"tally.add"})").done());
        // A request decided after the end is refused by the layer its grant made.
        world.access->set_clock([] { return at("2027-01-01T00:00:00Z"); });
        const Said late = asked(*world.authority, **in_time, R"({"op":"tally.add"})");
        expect(!late.done() && late.all().contains("refused")) << late.all();
        expect(world.tally.count == 1);
    };

    "a request sent again, or altered after it was signed, is refused and on record; the next one runs"_test = [] {
        World world;
        auto session = world.connected(world.ada);
        const remote::Sealed first = session->seal(R"({"op":"tally.add","by":1})");
        expect(asked(*world.authority, [&](const agent::Reply& reply) { session->send(first, reply); }).done());
        const Said again = asked(*world.authority, [&](const agent::Reply& reply) { session->send(first, reply); });
        expect(!again.done() && again.all().contains("answered already") && again.all().contains("authority.who")) << again.all();
        remote::Sealed altered = session->seal(R"({"op":"tally.add","by":1})");
        altered.line = R"({"op":"tally.add","by":100})";
        const Said forged = asked(*world.authority, [&](const agent::Reply& reply) { session->send(altered, reply); });
        expect(!forged.done() && forged.all().contains("signature is not agent:ada's")) << forged.all();
        expect(world.tally.count == 1);
        const auto refused = world.facts->read({.since = 0, .subject = {}, .failed = true, .limit = 10, .actor = {}});
        expect(std::ranges::count_if(refused, [](const agent::Fact& fact) { return fact.operation == "tally.add" && fact.outcome == "refused"; }) == 2);
        expect(asked(*world.authority, *session, R"({"op":"tally.add","by":1})").done());
        expect(world.tally.count == 2);
    };

    "a revocation closes the session at once, takes its grant back and refuses the key from then on"_test = [] {
        World world;
        const crypto::SigningKey bea = crypto::SigningKey::generate();
        const remote::Invited invited = world.invited("agent:bea=reversible@tally.*");
        auto session = remote::RemoteSession::join(invited.invitation, bea, invited.code);
        expect(fatal(session.has_value())) << (session ? "" : session.error());
        expect(asked(*world.authority, **session, R"({"op":"tally.add"})").done());
        auto host = world.host();
        const Said who = local(*host, R"({"op":"authority.who"})");
        expect(who.done() && who.all().contains("agent:bea")) << who.all();
        const Said revoked = local(*host, std::format(R"({{"op":"authority.revoke","key":"{}"}})", bea.public_key().hex()));
        expect(revoked.done() && revoked.all().contains("\"closed\":1")) << revoked.all();
        expect(polled_until(*world.authority, [&] { return world.authority->connected() == 0u; })) << "the revoked session closed";
        Said after;
        (*session)->request(R"({"op":"tally.add"})", [&](std::string_view record) { after.records.emplace_back(record); });
        expect(!after.done() && after.all().contains("revoked") && after.all().contains("new invitation")) << after.all();
        auto rejoined = remote::RemoteSession::join(invited.invitation, bea);
        expect(!rejoined && rejoined.error().contains("was revoked")) << (rejoined ? "joined" : rejoined.error());
        expect(world.tally.count == 1);
        expect(std::ranges::none_of(world.access->given(), [](const control::Given& given) { return given.grant.actor.name == "bea"; })) << "its grant taken back";
        const auto fact = last_fact(*world.facts, "authority.revoke");
        expect(fact.has_value() && fact->outcome == "done" && openas::short_form(fact->actor) == "person:host");
    };

    "the owner's operations: the owner sets the policy (a signed fact) and invites; a participant invites within its own grant alone"_test = [] {
        World world;
        auto owner = world.connected(world.owner);
        expect(openas::short_form(owner->actor()) == "person:owner");
        const Said set = asked(*world.authority, *owner, R"({"op":"authority.policy.set","policy":{"$format":"policy@1","policy":{"level":"observe"}}})");
        expect(set.done() && set.all().contains("\"undo\"")) << set.all();
        const auto fact = last_fact(*world.facts, "authority.policy.set");
        expect(fatal(fact.has_value()));
        const auto signer = remote::verify(*fact);
        expect(signer.has_value() && *signer == world.owner.public_key()) << (signer ? "another key" : signer.error());
        // The policy holds for agents now: ada reads, and its change is refused.
        auto ada = world.connected(world.ada);
        const Said refused = asked(*world.authority, *ada, R"({"op":"tally.add"})");
        expect(!refused.done()) << refused.all();
        // Ada is no owner and no grant names the owner's operations: refused.
        const Said not_hers = asked(*world.authority, *ada, R"({"op":"authority.policy.set","policy":{"$format":"policy@1","policy":{"level":"open"}}})");
        expect(!not_hers.done() && not_hers.all().contains("refused")) << not_hers.all();
        expect(asked(*world.authority, *owner, R"({"op":"authority.policy.set","policy":{"$format":"policy@1","policy":{"level":"edit"}}})").done());
        // A participant whose grant names `authority.invite` invites within that grant, never wider.
        const crypto::SigningKey bea = crypto::SigningKey::generate();
        const remote::Invited invited = world.invited("agent:bea=reversible@tally.*,authority.invite", bea.public_key());
        auto session = remote::RemoteSession::join(invited.invitation, bea);
        expect(fatal(session.has_value())) << (session ? "" : session.error());
        const Said narrower = asked(*world.authority, **session, R"({"op":"authority.invite","grant":"agent:cy=read@tally.*"})");
        expect(narrower.done() && narrower.all().contains("\"code\"")) << narrower.all();
        const Said wider = asked(*world.authority, **session, R"({"op":"authority.invite","grant":"agent:cy=irreversible@tally.*"})");
        expect(!wider.done() && wider.all().contains("no more than its inviter's grant")) << wider.all();
        // A wildcard grant does not reach them.
        const crypto::SigningKey dee = crypto::SigningKey::generate();
        auto wildcard = remote::RemoteSession::join(world.invited("agent:dee=reversible", dee.public_key()).invitation, dee);
        expect(fatal(wildcard.has_value())) << (wildcard ? "" : wildcard.error());
        const Said by_wildcard = asked(*world.authority, **wildcard, R"({"op":"authority.invite","grant":"agent:eve=read"})");
        expect(!by_wildcard.done() && by_wildcard.all().contains("refused")) << by_wildcard.all();
        expect(asked(*world.authority, **wildcard, R"({"op":"tally.add"})").done());
    };

    "a person who joined is not the one whose program this is: an approval, a standing yes and what is theirs to decide stay theirs"_test = [] {
        World world({}, std::make_shared<agent::Approvals>());
        const crypto::SigningKey ben = crypto::SigningKey::generate();
        auto session = remote::RemoteSession::join(world.invited("person:ben=external@*", ben.public_key()).invitation, ben);
        expect(fatal(session.has_value())) << (session ? "" : session.error());
        const std::uint64_t waits = world.approvals->ask({.id = 0, .subject = "tally", .operation = "tally.wipe", .request = "{}", .actor = {openas::Kind::agent, "helper", {}},
                                                          .effect = openas::Effect::irreversible, .basis = {}, .state = {}, .scope = {}, .by = {}, .through = {}, .via = {}, .about = {}});
        for (const char* scope : {"once", "always"}) {
            const Said answered = asked(*world.authority, **session, std::format(R"({{"op":"approve","approval":{},"answer":"yes","scope":"{}"}})", waits, scope));
            expect(!answered.done() && answered.all().contains("refused")) << answered.all();
        }
        expect(world.approvals->find(waits)->state == agent::Approval::State::waiting);
        // A yes to one is not a yes to another of the same name that somebody else brought.
        (void)world.approvals->answer(waits, true, "always", "person:host");
        expect(world.approvals->admits({}, "agent:helper", "tally.wipe").has_value());
        expect(!world.approvals->admits({}, "agent:helper;via=agent:bea", "tally.wipe").has_value());
        // What asks for the owner first is not let by the asker's own "yes".
        for (const bool joined : {false, true}) {
            Tally tally;
            const auto access = std::make_shared<control::Access>(control::policy_of(control::Level::open, std::vector<std::string>{}));
            agent::SubjectSession session({&tally}, agent::SessionOptions{.access = access, .actor = {openas::Kind::person, "ben", {}}, .proven = true, .joined = joined});
            const Said itself = local(session, R"({"op":"tally.wipe","answer":"yes"})");
            const Said before = local(session, R"({"op":"tally.wipe"})");
            if (joined) expect(!itself.done() && itself.all().contains("owner")) << itself.all();
            else expect(itself.done() || before.done()) << itself.all();
        }
    };

    "whom a participant brings acts for it, within what it has: no person, no counted runs, no owner's operation by a wildcard, no revoked key; taken back with it"_test = [] {
        World world;
        const crypto::SigningKey bea = crypto::SigningKey::generate(), cy = crypto::SigningKey::generate(), dee = crypto::SigningKey::generate();
        const remote::Invited beas = world.invited("agent:bea=reversible@tally.*,!tally.wipe,authority.invite,authority.who", bea.public_key());
        auto session = remote::RemoteSession::join(beas.invitation, bea);
        expect(fatal(session.has_value())) << (session ? "" : session.error());
        const auto invite = [&](std::string_view grant, const crypto::PublicKey& to) {
            return asked(*world.authority, **session, std::format(R"({{"op":"authority.invite","grant":"{}","to":"{}"}})", grant, to.hex()));
        };
        expect(!invite("person:cy=read@tally.*", cy.public_key()).done());
        expect(!invite("agent:cy=reversible@authority.revoke", cy.public_key()).done());
        const Said brought = invite("agent:cy=reversible@tally.*,authority.invite", cy.public_key());
        expect(fatal(brought.done())) << brought.all();
        const auto read = brought.data();
        const auto invitation = remote::read_invitation(read->root()["invitation"].dump());
        expect(fatal(invitation.has_value())) << (invitation ? "" : invitation.error());
        expect(openas::format(invitation->grant.actor) == "agent:cy;via=agent:bea") << openas::format(invitation->grant.actor);
        expect(std::ranges::contains(invitation->grant.scope, std::string("!tally.wipe"))) << "what hers leaves out, this leaves out";
        auto cys = remote::RemoteSession::join(*invitation, cy);
        expect(fatal(cys.has_value())) << (cys ? "" : cys.error());
        expect(asked(*world.authority, **cys, R"({"op":"tally.add"})").done());
        // And whom that one brings.
        const Said further = asked(*world.authority, **cys, std::format(R"({{"op":"authority.invite","grant":"agent:dee=read@tally.*","to":"{}"}})", dee.public_key().hex()));
        expect(fatal(further.done())) << further.all();
        const auto third = remote::read_invitation(further.data()->root()["invitation"].dump());
        expect(fatal(third.has_value()));
        auto dees = remote::RemoteSession::join(*third, dee);
        expect(fatal(dees.has_value())) << (dees ? "" : dees.error());
        const auto kept = remote::read_trust(world.authority->trust().json());
        expect(kept.has_value() && kept->invited_by.size() == 2u && kept->json() == world.authority->trust().json());
        // The first taken back: all three are.
        auto host = world.host();
        const Said revoked = local(*host, std::format(R"({{"op":"authority.revoke","invitation":"{}"}})", beas.invitation.number));
        expect(revoked.done() && revoked.all().contains("\"closed\":3")) << revoked.all();
        expect(polled_until(*world.authority, [&] { return world.authority->connected() == 0u; }));
        expect(world.access->given().empty());
        expect(!remote::RemoteSession::join(*third, dee).has_value());
        // A key revoked is the owner's to admit again.
        expect(local(*host, std::format(R"({{"op":"authority.revoke","key":"{}"}})", dee.public_key().hex())).done());
        const crypto::SigningKey eve = crypto::SigningKey::generate();
        auto eves = remote::RemoteSession::join(world.invited("agent:eve=reversible@tally.*,authority.invite", eve.public_key()).invitation, eve);
        expect(fatal(eves.has_value()));
        const Said again = asked(*world.authority, **eves, std::format(R"({{"op":"authority.invite","grant":"agent:dee=read@tally.*","to":"{}"}})", dee.public_key().hex()));
        expect(!again.done() && again.all().contains("was revoked")) << again.all();
        // Runs counted are not shared out.
        const crypto::SigningKey fay = crypto::SigningKey::generate();
        auto fays = remote::RemoteSession::join(world.invited("agent:fay=reversible@tally.*,authority.invite|runs=4", fay.public_key()).invitation, fay);
        expect(fatal(fays.has_value()));
        expect(!asked(*world.authority, **fays, R"({"op":"authority.invite","grant":"agent:gus=read@tally.*|runs=2"})").done());
    };

    "a budget of runs is one for the invitation, however often it is joined; a grant that ends closes what it let in"_test = [] {
        World world;
        const crypto::SigningKey bea = crypto::SigningKey::generate();
        const remote::Invited invited = world.invited("agent:bea=reversible@tally.*|runs=2", bea.public_key());
        std::size_t ran = 0;
        for (int joined = 0; joined < 3; ++joined) {
            auto session = remote::RemoteSession::join(invited.invitation, bea);
            expect(fatal(session.has_value())) << (session ? "" : session.error());
            ran += asked(*world.authority, **session, R"({"op":"tally.add"})").done() ? 1 : 0;
        }
        expect(eq(ran, std::size_t{2}));
        const auto soon = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()) + std::chrono::seconds(2);
        const crypto::SigningKey cy = crypto::SigningKey::generate();
        auto until = remote::RemoteSession::join(world.invited(std::format("agent:cy=read@tally.*|until={}", openas::format_time(soon)), cy.public_key()).invitation, cy);
        expect(fatal(until.has_value())) << (until ? "" : until.error());
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(6);
        while (world.authority->connected() > 0u && std::chrono::steady_clock::now() < deadline) {
            until.value()->poll({});
            world.authority->poll();
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        expect(world.authority->connected() == 0u);
    };

    "a participant over the network is seated and plays as one here: the same seats, the same pace, the same bits"_test = [] {
        // Over the network: the guard's sitter a remote agent, the runner's a person at the authority's host.
        Yard yard;
        double now = 0;
        auto claims = std::make_shared<agent::Claims>();
        const crypto::SigningKey ada = crypto::SigningKey::generate();
        auto started = remote::Authority::start({&yard}, {.identity = crypto::SigningKey::generate(),
                                                          .owner = {},
                                                          .at = {mcpplibs::os::net::address::loopback_v4(), 0},
                                                          .target = "/agent",
                                                          .address = {},
                                                          .admit = [&ada](const crypto::PublicKey& identity) -> std::expected<remote::Participant, std::string> {
                                                              if (identity != ada.public_key()) return std::unexpected(std::string("an unknown key"));
                                                              return remote::Participant{.actor = {openas::Kind::agent, "ada", {}}, .restrictions = {}};
                                                          },
                                                          .trust = {},
                                                          .access = {},
                                                          .facts = {},
                                                          .changes = {},
                                                          .claims = claims,
                                                          .approvals = {},
                                                          .levels = {},
                                                          .clock = [&] { return now; },
                                                          .wait = std::chrono::milliseconds(5000)});
        expect(fatal(started.has_value())) << (started ? "" : started.error());
        auto& authority = **started;
        Link link(authority.local(), std::chrono::milliseconds(10));
        auto far = remote::RemoteSession::connect(link.at(), "/agent", ada, authority.public_key());
        expect(fatal(far.has_value())) << (far ? "" : far.error());
        agent::SubjectSession host({&yard}, {.actor = {openas::Kind::person, "host", {}}, .claims = claims, .clock = [&] { return now; }});
        expect(asked(authority, **far, R"({"op":"sit","subject":"yard","at":"guard"})").done());
        expect(local(host, R"({"op":"sit","subject":"yard","at":"runner"})").done());
        const Said taken = asked(authority, **far, R"({"op":"sit","subject":"yard","at":"runner"})");
        expect(!taken.done() && taken.all().contains("person:host")) << taken.all();
        for (int turn = 0; turn < 4; ++turn) {
            expect(!yard.tick()) << "lockstep: the game waits for both";
            expect(local(host, std::format(R"({{"op":"yard.act","seat":"runner","move":{}}})", turn + 1)).done());
            expect(!yard.tick()) << "and for the remote one";
            expect(asked(authority, **far, std::format(R"({{"op":"yard.act","seat":"guard","move":{}}})", -turn)).done());
            expect(yard.tick());
        }
        // Here: the same requests from two local sessions, the same actors.
        Yard here;
        auto book = std::make_shared<agent::Claims>();
        agent::SubjectSession person({&here}, {.actor = {openas::Kind::person, "host", {}}, .claims = book, .clock = [&] { return now; }});
        agent::SubjectSession agent_here({&here}, {.actor = {openas::Kind::agent, "ada", {}}, .claims = book, .clock = [&] { return now; }});
        (void)local(agent_here, R"({"op":"sit","subject":"yard","at":"guard"})"), (void)local(person, R"({"op":"sit","subject":"yard","at":"runner"})");
        for (int turn = 0; turn < 4; ++turn) {
            (void)local(person, std::format(R"({{"op":"yard.act","seat":"runner","move":{}}})", turn + 1));
            (void)local(agent_here, std::format(R"({{"op":"yard.act","seat":"guard","move":{}}})", -turn));
            (void)here.tick();
        }
        expect(yard.value == here.value && yard.step == 4u) << "remote or here, the same bits";
        expect(yard.inputs.at(0)[1].actor.starts_with("agent:ada")) << yard.inputs.at(0)[1].actor;
        // The connection lost: the guard's lease ends where it was not renewed, and the game is told at its safe point.
        (*far).reset();
        now += 20;
        expect(local(host, R"({"op":"sit","subject":"yard","at":"runner"})").done()) << "the person here renews the runner's";
        now += 15;
        (void)local(host, R"({"op":"seats","subject":"yard"})");
        expect(std::ranges::contains(yard.told, std::string("stood guard agent:ada"))) << "a seat whose sitter is gone is let go";
        expect(local(host, R"({"op":"yard.act","seat":"runner","move":9})").done() && yard.tick()) << "and no longer waited for";
    };
}};
