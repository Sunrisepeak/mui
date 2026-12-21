// Remote sessions (the plan's MK3, step 1; the design 2026-12-21 §4.8): a participant reaches an authority's subjects
// over a WebSocket whose messages are a Noise XX channel. The participant is admitted by its key, and the key decides the
// actor the participant's requests are recorded as and the layer the participant works under. A key the authority does
// not admit is refused when the handshake ends. A participant that meets another key where it expected the authority's
// ends the connection. Requests are served at the owner's safe point (`poll`), through the same books a local session
// uses.
import std;
import openas;
import meng.agent;
import meng.agent.control;
import meng.agent.remote;
import mlibs.json;
import mcpplibs.os;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace control = meng::agent::control;
namespace remote = meng::agent::remote;
namespace noise = mlibs::crypto::noise;

namespace {

// A tally: `tally.add` adds to it (reversible), `tally.read` reads it.
class Tally final : public agent::Subject {
public:
    std::string_view name() const noexcept override { return "tally"; }
    std::string_view interface_name() const noexcept override { return "example.tally@1"; }
    agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override {
        static constexpr std::array<control::Parameter, 1> parameters{{{"by", "integer", "how much", true}}};
        static constexpr std::array<control::CatalogEntry, 2> all{{
            {{"tally.add", openas::Effect::reversible, false}, "Add to the tally", parameters, "json", control::Cost::instant, "tally.add of the opposite", false, false, false},
            {{"tally.read", openas::Effect::read, false}, "The tally", {}, "json", control::Cost::instant, "", false, false, false},
        }};
        return all;
    }
    control::Guide guide() const noexcept override { return {"A tally.", {}}; }
    std::uint64_t state_hash() const override { return static_cast<std::uint64_t>(count) + 1; }
    void operate(std::string_view operation, const agent::Request& request, agent::Answer& answer) override {
        if (operation == "tally.add") count += request["by"].integer().value_or(1);
        answer.data(std::format(R"({{"count":{}}})", count));
    }
    std::int64_t count = 0;
};

// A request sent from another thread while the owner polls, as a participant's program and the authority's run apart.
struct Said {
    std::vector<std::string> records;
    [[nodiscard]] bool done() const { return !records.empty() && records.back().contains("\"exitCode\":0"); }
    [[nodiscard]] std::string all() const {
        std::string out;
        for (const std::string& record : records) out += record + "\n";
        return out;
    }
};
Said asked(remote::Authority& authority, agent::Session& session, std::string_view line) {
    Said out;
    std::atomic<bool> finished{false};
    std::jthread participant([&] {
        session.request(line, [&](std::string_view record) { out.records.emplace_back(record); });
        finished = true;
    });
    while (!finished) {
        authority.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return out;
}

struct World {
    Tally tally;
    std::shared_ptr<control::Access> access = std::make_shared<control::Access>(control::policy_of(control::Level::edit, std::vector<std::string>{}));
    std::shared_ptr<agent::Facts> facts = std::make_shared<agent::Facts>();
    noise::StaticKey ada_key = noise::StaticKey::generate();
    std::unique_ptr<remote::Authority> authority;
    explicit World(control::Restrictions restrictions = {}) {
        auto started = remote::Authority::start({&tally}, {.key = noise::StaticKey::generate(),
                                                           .at = {mcpplibs::os::net::address::loopback_v4(), 0},
                                                           .target = "/agent",
                                                           .admit = [this, restrictions](const noise::Key& peer) -> std::expected<remote::Participant, std::string> {
                                                               if (peer != ada_key.public_key()) return std::unexpected(std::string("an unknown key"));
                                                               return remote::Participant{.actor = {openas::Kind::agent, "ada", {}}, .restrictions = restrictions};
                                                           },
                                                           .access = access,
                                                           .facts = facts,
                                                           .changes = {},
                                                           .claims = {},
                                                           .approvals = {},
                                                           .levels = {},
                                                           .clock = {},
                                                           .wait = std::chrono::milliseconds(5000)});
        expect(fatal(started.has_value())) << (started ? "" : started.error());
        authority = std::move(*started);
    }
};

}  // namespace

static UTest cases{"agent.remote", [] {
    "a participant admitted by its key asks and changes; the fact names its actor, served at the owner's safe point"_test = [] {
        World world;
        auto session = remote::RemoteSession::connect(world.authority->local(), "/agent", world.ada_key, world.authority->public_key());
        expect(fatal(session.has_value())) << (session ? "" : session.error());
        expect((*session)->binding().size() == 32u) << "the handshake's hash binds the channel";
        const Said who = asked(*world.authority, **session, R"({"op":"subjects"})");
        expect(who.done() && who.all().contains("\"tally\"")) << who.all();
        const Said added = asked(*world.authority, **session, R"({"op":"tally.add","by":3})");
        expect(added.done() && added.all().contains("\"count\":3")) << added.all();
        expect(world.tally.count == 3);
        const auto facts = world.facts->read({.limit = 5});
        expect(!facts.empty() && openas::short_form(facts.back().actor) == "agent:ada") << "the participant's actor, not what a line claims";
        expect(world.authority->connected() == 1u);
    };

    "another key where the authority's was expected ends the connection; a key not admitted is refused with why"_test = [] {
        World world;
        const noise::StaticKey stranger = noise::StaticKey::generate();
        auto wrong_authority = remote::RemoteSession::connect(world.authority->local(), "/agent", world.ada_key, stranger.public_key());
        expect(!wrong_authority && wrong_authority.error().contains("not the authority's expected")) << (wrong_authority ? "connected" : wrong_authority.error());
        auto refused = remote::RemoteSession::connect(world.authority->local(), "/agent", stranger, world.authority->public_key());
        expect(!refused && refused.error().contains("an unknown key")) << (refused ? "connected" : refused.error());
        expect(world.tally.count == 0);
    };

    "the layer the key brings narrows the participant: reading alone, a change refused with its basis"_test = [] {
        World world(control::restrictions_of(control::Level::observe, std::vector<std::string>{}));
        auto session = remote::RemoteSession::connect(world.authority->local(), "/agent", world.ada_key, world.authority->public_key());
        expect(fatal(session.has_value())) << (session ? "" : session.error());
        expect(asked(*world.authority, **session, R"({"op":"tally.read"})").done());
        const Said refused = asked(*world.authority, **session, R"({"op":"tally.add","by":1})");
        expect(!refused.done() && refused.all().contains("refused")) << refused.all();
        expect(world.tally.count == 0);
    };

    "a lost authority ends a request with `unavailable`, never a wait without end"_test = [] {
        World world;
        auto session = remote::RemoteSession::connect(world.authority->local(), "/agent", world.ada_key, world.authority->public_key());
        expect(fatal(session.has_value()));
        world.authority->close();
        Said lost;
        (*session)->request(R"({"op":"tally.read"})", [&](std::string_view record) { lost.records.emplace_back(record); });
        expect(!lost.done() && lost.all().contains("unavailable")) << lost.all();
    };
}};
