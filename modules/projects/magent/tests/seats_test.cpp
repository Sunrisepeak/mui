// Seats, a world's pace and its inputs by step (meng.agent:claims, :pace; D-395, the world plan §4.2): a seat is a
// claim of its own kind — the whole part, one sitter, kept while renewed, never meeting an edit; a subject offers its
// seats and the kernel seats participants by them (`seats`, `sit`, `leave`), each seat open to whom the game says;
// live, lockstep and turns decide when the world steps; the inputs by step play the world again without its sitters.
import std;
import openas;
import meng.agent;
import meng.agent.control;
import mlibs.json;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace control = meng::agent::control;

namespace {

// A world of one number: each step mixes in the actions given for it, in the order they came.
struct Tally {
    std::uint64_t value = 1469;
    std::uint64_t step = 0;
    void take(std::uint64_t at, std::span<const agent::Input> inputs) {
        for (const agent::Input& input : inputs) value = value * 31 + std::hash<std::string>{}(input.seat + input.action);
        value ^= at;
        step = at + 1;
    }
};

// An arena: a guard any agent may play, two players' slots (one for anyone, one for people), at a pace.
class Arena final : public agent::Subject {
public:
    explicit Arena(agent::Pace pace) : gate(pace) {}
    std::string_view name() const noexcept override { return "arena"; }
    std::string_view interface_name() const noexcept override { return "example.arena@1"; }
    agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override {
        static constexpr std::array<control::Parameter, 3> parameters{
            {{"seat", "string", "the seat it acts from", false}, {"step", "integer", "the step asked", true}, {"action", "json", "what it does", false}}};
        static constexpr std::array<control::CatalogEntry, 1> all{
            {{{"arena.act", openas::Effect::reversible, false}, "Act from a seat", parameters, "json", control::Cost::instant, "", false, false, false}}};
        return all;
    }
    control::Guide guide() const noexcept override { return {"An arena of seats.", {}}; }
    std::vector<agent::SeatInfo> seats() const override {
        return {{"guard", "senses", "fair", {"agent:*"}}, {"p1", "player", "human", {"*"}}, {"p2", "player", "human", {"person:*"}}};
    }
    void seated(std::string_view at, std::string_view actor, bool sitting) override {
        sitting ? gate.sat(at) : gate.stood(at);
        told.push_back(std::format("{} {} {}", sitting ? "sat" : "stood", at, actor.substr(0, actor.find(';'))));
    }
    void operate(std::string_view, const agent::Request& request, agent::Answer& answer) override {
        const std::string seat = request["seat"].text().value_or("");
        const auto at = gate.act(seat, static_cast<std::uint64_t>(request["step"].integer().value_or(0)), world.step);
        if (!at) return answer.fail(openas::error_code::refused, at.error(), openas::exit_code::failed);
        inputs.record({*at, seat, "", request["action"].dump()});
        answer.data(std::format(R"({{"effective":{}}})", *at));
    }
    // The owner's loop: a step when the pace allows.
    bool tick() {
        if (!gate.ready(world.step)) return false;
        const auto given = inputs.at(world.step);
        world.take(world.step, given);
        gate.stepped(world.step - 1);
        return true;
    }
    agent::Gate gate;
    agent::Inputs inputs;
    Tally world;
    std::vector<std::string> told;
};

struct Said {
    bool done = false;
    std::string data, code, text;
};
Said ask(agent::Session& session, std::string_view line) {
    Said out;
    session.request(line, [&](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        const auto root = parsed->root();
        if (root["kind"].text() == "data" && out.data.empty()) out.data = root["data"].dump();
        if (root["kind"].text() == "error") {
            out.code = root["code"].text().value_or("");
            out.text = root["text"].text().value_or("");
        }
        if (root["kind"].text() == "result") out.done = root["exitCode"].integer() == 0;
    });
    return out;
}

}  // namespace

static UTest cases{"agent.seats", [] {
    "time the clock did not show goes off every lease, as a wait pressed in work played again does"_test = [] {
        agent::Claims claims;
        const agent::ClaimRequest ball{.part = "document/bounce/ball", .property = {}, .intent = "turning it", .seconds = 30};
        expect(claims.claim(ball, "agent:ada", 10).has_value());
        expect(!claims.claim(ball, "agent:bo", 12).has_value()) << "held, and waited for";
        // Twenty seconds of the work in one of the clock: it holds to 21 of the clock, not to 40.
        claims.passed(19);
        expect(eq(claims.held(20.9).size(), std::size_t{1}) && eq(claims.waiting(20.9).size(), std::size_t{1}));
        expect(claims.held(21.1).empty() && claims.claim(ball, "agent:bo", 21.1).has_value());
        // Slowed, the clock shows more than went by: as much longer.
        claims.passed(-10);
        expect(eq(claims.held(60).size(), std::size_t{1}) && claims.held(61.2).empty());
    };

    "a seat is a claim of its own: the whole part, one sitter, kept while renewed; it never meets an edit"_test = [] {
        agent::Claims claims;
        const agent::ClaimRequest seat{.part = "world/guard", .seconds = 10, .kind = agent::ClaimKind::seat};
        expect(claims.claim(seat, "agent:a", 0).has_value());
        expect(!claims.claim({.part = "world/guard", .property = "hp", .seconds = 10, .kind = agent::ClaimKind::seat}, "agent:b", 1).has_value())
            << "a seat is the whole part";
        expect(claims.claim({.part = "world/guard", .seconds = 10}, "agent:b", 1).has_value()) << "an edit of the guard's design stands beside";
        expect(!claims.over("world/guard", "agent:c", 2).value_or(agent::Claim{}).actor.contains("agent:a")) << "a seat holds no write";
        for (double now = 5; now < 60; now += 5) {
            expect(!claims.claim({.part = "world/guard", .seconds = 10, .kind = agent::ClaimKind::seat}, "agent:b", now).has_value());
            expect(claims.claim(seat, "agent:a", now).has_value()) << "renewed past the limit while another waits";
        }
        expect(claims.seated("world/guard", 60).value_or(agent::Claim{}).actor == "agent:a" && claims.seats_of("agent:a", 60).size() == 1);
        expect(!claims.release("world/guard", "", "agent:a")) << "release lets go of edits only";
        expect(claims.leave("world/guard", "agent:a") && !claims.seated("world/guard", 61).has_value());
    };

    "the pace: live never waits, lockstep waits for every seat, turns for the seat whose turn it is"_test = [] {
        agent::Gate live(agent::Pace::live);
        live.sat("a");
        expect(live.ready(0) && live.act("a", 7, 3).value_or(0) == 7 && live.act("a", 1, 3).value_or(0) == 3) << "late: the next step";
        expect(!live.act("b", 0, 0).has_value()) << "a seat not sat in";
        agent::Gate lock(agent::Pace::lockstep);
        expect(lock.ready(0)) << "no one seated: the world runs by its behaviours";
        lock.sat("a"), lock.sat("b");
        expect(!lock.ready(0));
        expect(lock.act("a", 9, 0).value_or(9) == 0 && !lock.ready(0));
        expect(lock.act("b", 0, 0).has_value() && lock.ready(0));
        lock.stepped(0);
        expect(!lock.ready(1));
        lock.stood("b");
        expect(lock.act("a", 1, 1).has_value() && lock.ready(1)) << "one who left is not waited for";
        agent::Gate turns(agent::Pace::turns);
        turns.sat("a"), turns.sat("b");
        expect(turns.turn(0) == std::optional<std::string>("a") && turns.turn(1) == std::optional<std::string>("b"));
        expect(!turns.act("b", 0, 0).has_value() && !turns.ready(0)) << "not b's turn";
        expect(turns.act("a", 0, 0).has_value() && turns.ready(0));
        expect(agent::pace_named("lockstep") == agent::Pace::lockstep && agent::name_of(agent::Pace::turns) == "turns" && !agent::pace_named("fast"));
    };

    "a subject's seats: listed, sat in by whom the game opens them to, one sitter each, left"_test = [] {
        Arena arena(agent::Pace::live);
        auto claims = std::make_shared<agent::Claims>();
        double clock = 100;
        const auto with = [&](openas::Kind kind, std::string name) {
            return agent::SessionOptions{.actor = {kind, std::move(name), {}}, .claims = claims, .clock = [&] { return clock; }};
        };
        agent::SubjectSession ada({&arena}, with(openas::Kind::agent, "ada"));
        agent::SubjectSession bo({&arena}, with(openas::Kind::agent, "bo"));
        agent::SubjectSession pat({&arena}, with(openas::Kind::person, "pat"));
        const Said listed = ask(ada, R"({"op":"seats","subject":"arena"})");
        expect(listed.done && listed.data.contains(R"("at":"guard","view":"senses","tier":"fair","who":["agent:*"],"sitter":null)")) << listed.data;
        const Said sat = ask(ada, R"({"op":"sit","subject":"arena","at":"guard"})");
        expect(sat.done && sat.data.contains(R"("seat":"guard","view":"senses")")) << sat.text;
        const Said taken = ask(bo, R"({"op":"sit","subject":"arena","at":"guard"})");
        expect(!taken.done && taken.code == "refused" && taken.text.contains("taken by agent:ada")) << taken.text;
        const Said not_for_people = ask(pat, R"({"op":"sit","subject":"arena","at":"guard"})");
        expect(!not_for_people.done && not_for_people.text.contains("not for person:pat")) << not_for_people.text;
        expect(!ask(bo, R"({"op":"sit","subject":"arena","at":"p2"})").done) << "p2 is for people";
        expect(ask(pat, R"({"op":"sit","subject":"arena","at":"p2"})").done && ask(bo, R"({"op":"sit","subject":"arena","at":"p1"})").done);
        const Said nowhere = ask(bo, R"({"op":"sit","subject":"arena","at":"p9"})");
        expect(!nowhere.done && nowhere.code == "not-found" && nowhere.text.contains("offers no seat at `p9`"));
        expect(ask(ada, R"({"op":"sit","subject":"arena","at":"guard"})").done) << "sitting again renews";
        expect(ask(ada, R"({"op":"leave","subject":"arena","at":"guard"})").data == R"({"left":true})");
        expect(ask(bo, R"({"op":"sit","subject":"arena","at":"guard"})").done) << "free again";
        clock += 31;  // pat's lease ends without a word
        expect(ask(bo, R"({"op":"sit","subject":"arena","at":"guard"})").done && ask(bo, R"({"op":"sit","subject":"arena","at":"p1"})").done);
        pat.poll();
        expect(arena.told == std::vector<std::string>{"sat guard agent:ada", "sat p2 person:pat", "sat p1 agent:bo", "stood guard agent:ada", "sat guard agent:bo",
                                                      "stood p2 person:pat", "stood p1 agent:bo", "stood guard agent:bo", "sat guard agent:bo", "sat p1 agent:bo"})
            << arena.told.size() << " — the ended seats told before anyone sits again";
        expect(arena.gate.occupied().size() == 2) << "the gate no longer waits for p2";
    };

    "lockstep through the protocol; the inputs by step play the world again bit for bit, no sitter there"_test = [] {
        Arena arena(agent::Pace::lockstep);
        auto claims = std::make_shared<agent::Claims>();
        const auto with = [&](std::string name) { return agent::SessionOptions{.actor = {openas::Kind::agent, std::move(name), {}}, .claims = claims}; };
        agent::SubjectSession ada({&arena}, with("ada"));
        agent::SubjectSession bo({&arena}, with("bo"));
        expect(fatal(ask(ada, R"({"op":"sit","subject":"arena","at":"guard"})").done && ask(bo, R"({"op":"sit","subject":"arena","at":"p1"})").done));
        for (int round = 0; round < 20; ++round) {
            expect(!arena.tick()) << "waits for both";
            expect(ask(ada, std::format(R"({{"op":"arena.act","seat":"guard","action":{}}})", round)).done);
            expect(!arena.tick()) << "still waits for p1";
            expect(ask(bo, std::format(R"({{"op":"arena.act","seat":"p1","action":"move {}"}})", round * 3)).done);
            expect(arena.tick());
        }
        expect(arena.world.step == 20 && arena.inputs.all().size() == 40);
        Tally again;
        for (std::uint64_t step = 0; step < 20; ++step) again.take(step, arena.inputs.at(step));
        expect(again.value == arena.world.value) << "the same inputs by step, the same world";
        arena.inputs.cut_after(9);
        expect(arena.inputs.all().size() == 20 && arena.inputs.at(10).empty());
    };
}};
