// A game's seats (D-395; the world plan §4.2): a player's slot and a character's are seated the same way, through the
// kernel's `seats`, `sit` and `leave`; each acts from its own seat, sees what its seat shows (a person's view, or the
// senses of the one it drives), at the game's pace — live, lockstep (the game waits for every seated participant),
// turns — and every action is kept by the step it takes effect at, with who gave it.
import std;
import openas;
import meng.agent;
import mlibs.json;
import mlibs.hash;
import meng.input;
import meng.runtime;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace runtime = meng::runtime;

namespace {

constexpr meng::PlayTier prompt{.name = "prompt", .reaction_steps = 0, .actions_per_second = 0, .full_view = false};

// A yard on a line: a runner a person plays, a guard any agent may play; the guard catches the runner by standing on it.
struct Yard {
    struct State {
        std::int64_t frame = 0;
        std::int32_t runner = 0, guard = 10, caught = 0;
    };
    struct Input {
        meng::Actions runner{}, guard{};
    };
    static constexpr std::int32_t steps_per_second = 60;
    static constexpr std::array<runtime::SeatSpec, 2> seats{{{.at = "runner", .view = "player", .tier = prompt, .who = {"*"}},
                                                             {.at = "guard", .view = "senses", .tier = prompt, .who = {"agent:*"}}}};
    static void step(State& state, const Input& input) {
        ++state.frame;
        state.runner += input.runner.axis(0) > 0.5 ? 1 : (input.runner.axis(0) < -0.5 ? -1 : 0);
        state.guard += input.guard.axis(0) > 0.5 ? 1 : (input.guard.axis(0) < -0.5 ? -1 : 0);
        if (state.runner == state.guard) ++state.caught;
    }
    static std::uint64_t checksum(const State& state) noexcept {
        const std::array<std::uint64_t, 4> parts{static_cast<std::uint64_t>(state.frame), static_cast<std::uint32_t>(state.runner),
                                                 static_cast<std::uint32_t>(state.guard), static_cast<std::uint32_t>(state.caught)};
        return mlibs::hash::fnv1a(std::as_bytes(std::span(parts)));
    }
    static std::string observe(const State& state, bool) { return std::format(R"({{"runner":{},"guard":{},"caught":{}}})", state.runner, state.guard, state.caught); }
    // The guard perceives only how far the runner is, and which way.
    static std::string sense(const State& state, std::size_t) { return std::format(R"({{"runner_ahead":{}}})", state.runner - state.guard); }
    static void play(Input& input, const meng::Actions& actions) { input.runner = actions; }
    static void play(Input& input, std::size_t seat, const meng::Actions& actions) { (seat == 0 ? input.runner : input.guard) = actions; }
    static bool over(const State& state) noexcept { return state.caught > 0; }
};
static_assert(runtime::SaysSeats<Yard> && runtime::Senses<Yard>);
using Game = runtime::Runtime<Yard>;

struct Said {
    bool done = false;
    std::string code, text;
    std::shared_ptr<mlibs::json::Document> data = std::make_shared<mlibs::json::Document>(*mlibs::json::Document::parse("{}", "none"));
    [[nodiscard]] mlibs::json::Node operator[](std::string_view key) const { return data->root()[key]; }
};
Said ask(agent::SubjectSession& session, std::string_view line) {
    Said out;
    bool given = false;
    session.request(line, [&](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        const auto root = parsed->root();
        if (root["kind"].text() == "data" && !given) {
            auto data = mlibs::json::Document::parse(root["data"].dump(), "data");
            if (data) out.data = std::make_shared<mlibs::json::Document>(std::move(*data)), given = true;
        }
        if (root["kind"].text() == "error") out.code = root["code"].text().value_or(""), out.text = root["text"].text().value_or("");
        if (root["kind"].text() == "result") out.done = root["exitCode"].integer() == 0;
    });
    return out;
}

// A person and an agent at one game, sharing the book of claims.
struct Table {
    explicit Table(runtime::Options options) : game(Yard::State{}, std::move(options)) {}
    Game game;
    double now = 0;
    std::shared_ptr<agent::Claims> claims = std::make_shared<agent::Claims>();
    agent::SubjectSession person{{&game}, {.actor = openas::Actor{openas::Kind::person, "ana", {}}, .claims = claims, .clock = [this] { return now; }}};
    agent::SubjectSession npc{{&game}, {.actor = openas::Actor{openas::Kind::agent, "npc", {}}, .claims = claims, .clock = [this] { return now; }}};
};

}  // namespace

static UTest cases{"runtime.seats", [] {
    "a person's slot and a character's are seated the same way; each acts from its own seat and sees what it shows"_test = [] {
        Table table({.tier = prompt});
        const Said listed = ask(table.npc, R"({"op":"seats","subject":"world"})");
        expect(fatal(listed.done)) << listed.text;
        expect(listed["seats"].size() == 2u && listed["seats"][1]["view"].text() == "senses" && listed["seats"][1]["who"][0].text() == "agent:*");
        expect(ask(table.person, R"({"op":"sit","subject":"world","at":"guard"})").code == "refused") << "the guard is for agents";
        expect(ask(table.npc, R"({"op":"sit","subject":"world","at":"guard"})").done && ask(table.person, R"({"op":"sit","subject":"world","at":"runner"})").done);
        const Said state = ask(table.npc, R"({"op":"world.state"})");
        expect(state["pace"].text() == "live" && state["seats"][0]["sitter"].text().value_or("").starts_with("person:ana") &&
               state["seats"][1]["sitter"].text().value_or("").starts_with("agent:npc"))
            << state.data->root().dump();
        expect(ask(table.npc, R"({"op":"world.act","seat":"guard","axis":[-1]})").done);
        const Said taken = ask(table.npc, R"({"op":"world.act","seat":"runner","axis":[1]})");
        expect(taken.code == "refused" && taken.text.contains("person:ana")) << taken.text;
        expect(ask(table.npc, R"({"op":"world.act","axis":[1]})").code == "refused") << "the first seat, taken by another";
        expect(ask(table.person, R"({"op":"world.act","axis":[1]})").done) << "its sitter acts from the first seat naming none";
        expect(ask(table.npc, R"({"op":"world.step","steps":3})").done);
        const Said senses = ask(table.npc, R"({"op":"world.observe","seat":"guard"})");
        expect(senses["seat"].text() == "guard" && senses["view"]["runner_ahead"].integer() == 3 - 7) << senses.data->root().dump();
        expect(ask(table.person, R"({"op":"world.observe"})")["view"]["guard"].integer() == 7);
        const auto& kept = table.game.inputs().all();
        expect(kept.size() == 2u && kept[0].seat == "guard" && kept[0].actor.starts_with("agent:npc") && kept[1].seat == "runner") << kept.size();
        const Said bench = ask(table.npc, R"({"op":"world.observe","seat":"bench"})");
        expect(bench.code == "not-found" && bench.text.contains("`runner`, `guard`")) << bench.code << ": " << bench.text;
    };

    "lockstep: the game waits for every seated participant's action each step; one who left is not waited for"_test = [] {
        Table table({.tier = prompt, .pace = agent::Pace::lockstep});
        expect(ask(table.npc, R"({"op":"world.step","steps":2})")["played"].integer() == 2) << "no one seated: the game runs";
        (void)ask(table.npc, R"({"op":"sit","subject":"world","at":"guard"})");
        (void)ask(table.person, R"({"op":"sit","subject":"world","at":"runner"})");
        const Said held = ask(table.npc, R"({"op":"world.step","steps":5})");
        expect(held["played"].integer() == 0 && held["waiting"]["pace"].text() == "lockstep" && held["waiting"]["seated"].size() == 2u) << held.data->root().dump();
        (void)ask(table.npc, R"({"op":"world.act","seat":"guard","axis":[-1]})");
        expect(ask(table.npc, R"({"op":"world.step"})")["played"].integer() == 0) << "the runner has not acted";
        (void)ask(table.person, R"({"op":"world.act","seat":"runner","axis":[1]})");
        const Said one = ask(table.npc, R"({"op":"world.step","steps":5})");
        expect(one["played"].integer() == 1 && one["frame"].integer() == 3) << "a step, then it waits again";
        expect(ask(table.person, R"({"op":"leave","subject":"world","at":"runner"})").done);
        (void)ask(table.npc, R"({"op":"world.act","seat":"guard","axis":[0]})");
        expect(ask(table.npc, R"({"op":"world.step","steps":5})")["played"].integer() == 1) << "the runner who left is not waited for";
        expect(table.game.state().runner == 1) << "what the runner held was let go when it left";
    };

    "turns: the seat whose turn it is acts, the other waits for its own"_test = [] {
        Table table({.tier = prompt, .pace = agent::Pace::turns});
        (void)ask(table.person, R"({"op":"sit","subject":"world","at":"runner"})");
        (void)ask(table.npc, R"({"op":"sit","subject":"world","at":"guard"})");
        const Said early = ask(table.npc, R"({"op":"world.act","seat":"guard","axis":[-1]})");
        expect(early.code == "refused" && early.text.contains("runner")) << early.text;
        expect(ask(table.person, R"({"op":"world.act","seat":"runner","axis":[1]})").done);
        expect(ask(table.npc, R"({"op":"world.step","steps":4})")["played"].integer() == 1);
        expect(ask(table.npc, R"({"op":"world.act","seat":"guard","axis":[-1]})").done) << "the guard's turn now";
        const Said next = ask(table.npc, R"({"op":"world.step","steps":4})");
        expect(next["played"].integer() == 1 && next["waiting"]["turn"].text() == "runner") << next.data->root().dump();
    };

    "every action is kept by the step it takes effect at: played again with no one seated, the same bits"_test = [] {
        Table table({.tier = prompt, .pace = agent::Pace::lockstep, .record = true});
        (void)ask(table.npc, R"({"op":"sit","subject":"world","at":"guard"})");
        (void)ask(table.person, R"({"op":"sit","subject":"world","at":"runner"})");
        for (int turn = 0; turn < 4 && !table.game.over(); ++turn) {
            (void)ask(table.person, std::format(R"({{"op":"world.act","seat":"runner","axis":[{}]}})", turn % 2 ? -1 : 1));
            (void)ask(table.npc, R"({"op":"world.act","seat":"guard","axis":[-1]})");
            (void)ask(table.npc, R"({"op":"world.step"})");
        }
        Game again(Yard::State{}, {.tier = prompt, .seat = runtime::Seat::owner});
        for (const Yard::Input& input : table.game.recorded()) again.step(input);
        expect(again.state_hash() == table.game.state_hash() && table.game.inputs().all().size() == 8u);
        const Said back = ask(table.npc, R"({"op":"world.seek","frame":2})");
        expect(back.done && table.game.inputs().all().size() == 4u) << "what came after the frame sought is another branch's";
    };
}};
