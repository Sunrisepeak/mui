// What an operation asks for its asker (Request::delegate, AGENTS §2.5): decided as theirs and no further than the one
// asking declared, on record through it, and one change with the operation that asked.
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

std::string code_of(agent::Session& session, std::string_view line) {
    std::string code;
    session.request(line, [&](std::string_view record) {
        const auto parsed = mlibs::json::Document::parse(record, "record");
        if (parsed && parsed->root()["kind"].text() == "error") code = parsed->root()["code"].text().value_or("");
    });
    return code;
}

// `cells.set` writes one and can be taken back, `cells.shred` cannot. `gate.run` sends its `send` for whoever asked it,
// declaring no more than a reversible effect.
class Gate final : public agent::Subject {
public:
    std::string_view name() const noexcept override { return "cells"; }
    std::string_view interface_name() const noexcept override { return "example.cells@1"; }
    agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override {
        static constexpr std::array<control::Parameter, 2> set{{{"cell", "string", "the cell", true}, {"value", "json", "its text", true}}};
        static constexpr std::array<control::Parameter, 1> sent{{{"send", "json", "the requests", true}}};
        static constexpr std::array<control::CatalogEntry, 4> all{{
            {{"cells.set", openas::Effect::reversible, false}, "Set a cell", set, "json", control::Cost::instant, "cells.set with the value before", false, false, false},
            {{"cells.shred", openas::Effect::irreversible, false}, "Shred every cell", {}, "json", control::Cost::instant, "none", false, false, false},
            {{"gate.run", openas::Effect::reversible, false}, "Send requests for the asker", sent, "json", control::Cost::instant, "theirs", false, false, false},
            {{"gate.look", openas::Effect::read, false}, "The same, itself only reading", sent, "json", control::Cost::instant, "theirs", false, false, false},
        }};
        return all;
    }
    control::Guide guide() const noexcept override { return {"Cells.", {}}; }
    std::uint64_t state_hash() const override { return std::hash<std::string>{}(std::format("{}", cells)); }
    void operate(std::string_view operation, const agent::Request& request, agent::Answer& answer) override {
        if (operation == "cells.set") {
            const std::string cell = request["cell"].text().value_or("");
            const std::string before = cells.contains(cell) ? cells[cell] : std::string("\"\"");
            cells[cell] = request["value"].dump();
            answer.changed(cell, "value", "set", cells[cell]);
            answer.undo(std::format(R"({{"op":"cells.set","cell":{},"value":{}}})", agent::json_text(cell), before));
        }
        if (operation == "cells.shred") cells.clear();
        if (operation.starts_with("gate.")) {
            const std::shared_ptr<agent::Session> theirs = request.delegate({.by = "program:gate", .most = openas::Effect::reversible});
            std::string codes;
            for (const auto& line : request["send"].items()) codes += std::format("{}\"{}\"", codes.empty() ? "" : ",", code_of(*theirs, line.dump()));
            said = "[" + codes + "]";
        }
        answer.data("{}");
    }
    std::map<std::string, std::string> cells;
    std::string said;  // the codes of what `gate.run` sent last
};

openas::Actor agent_named(std::string name) { return {openas::Kind::agent, std::move(name), {}}; }
openas::Actor person(std::string name) { return {openas::Kind::person, std::move(name), {}}; }

struct Place {
    Gate cells;
    std::shared_ptr<control::Access>  access = std::make_shared<control::Access>(control::Policy{});
    std::shared_ptr<agent::Approvals> approvals = std::make_shared<agent::Approvals>();
    std::shared_ptr<control::Levels>  levels = std::make_shared<control::Levels>();
    std::shared_ptr<agent::Changes>   changes = std::make_shared<agent::Changes>();
    std::shared_ptr<agent::Facts>     facts = std::make_shared<agent::Facts>();
    agent::SubjectSession session(openas::Actor actor) {
        return agent::SubjectSession({&cells}, {.access = access, .actor = actor, .facts = facts, .changes = changes, .approvals = approvals, .levels = levels});
    }
};

constexpr std::string_view two = R"({"op":"gate.run","send":[{"op":"cells.set","cell":"a","value":"1"},{"op":"cells.set","cell":"b","value":"2"}]})";

}  // namespace

static UTest cases{"meng.agent.delegated", [] {
    "what an operation asks for its asker is theirs, on record through it, and one undo takes it back whole"_test = [] {
        Place place;
        auto ana = place.session(person("ana"));
        expect(code_of(ana, two) == "" && place.cells.said == R"(["",""])") << place.cells.said;
        expect(place.cells.cells == std::map<std::string, std::string>{{"a", "\"1\""}, {"b", "\"2\""}});
        std::size_t through = 0;
        for (const agent::Fact& fact : place.facts->read({}))
            if (fact.operation == "cells.set") through += openas::short_form(fact.actor) == "person:ana" && fact.through == "program:gate";
        expect(through == 2u) << through;
        expect(code_of(ana, R"({"op":"undo"})") == "");
        expect(place.cells.cells == std::map<std::string, std::string>{{"a", "\"\""}, {"b", "\"\""}}) << std::format("{}", place.cells.cells);
    };

    "another's later change over what it wrote for them is not taken back over"_test = [] {
        Place place;
        auto ana = place.session(person("ana"));
        auto bob = place.session(person("bob"));
        expect(code_of(ana, two) == "");
        expect(code_of(bob, R"({"op":"cells.set","cell":"b","value":"9"})") == "");
        expect(code_of(ana, R"({"op":"undo"})") == openas::error_code::refused);
        expect(place.cells.cells["b"] == "\"9\"");
    };

    "nothing above what it declared, nothing of the session's own, and nobody else's name"_test = [] {
        Place place;
        auto ana = place.session(person("ana"));
        expect(code_of(ana, R"({"op":"cells.set","cell":"a","value":"1"})") == "");
        expect(code_of(ana, R"({"op":"gate.run","send":[{"op":"cells.shred","answer":"yes"},{"op":"undo"},{"op":"approve","approval":1,"answer":"yes"},{"op":"cells.set","cell":"a","value":"2","actor":"person:bob"},{"op":"subjects"}]})") == "");
        expect(place.cells.said == R"(["refused","refused","refused","refused",""])") << place.cells.said;
        // Showing is theirs to have done for them (what they select, where they point); a transaction is not.
        expect(code_of(ana, R"({"op":"gate.run","send":[{"op":"select","subject":"cells","at":["a"]},{"op":"begin"}]})") == "");
        expect(place.cells.said == R"(["","refused"])") << place.cells.said;
        expect(place.cells.cells["a"] == "\"1\"");
    };

    "the asker's own rules hold, whoever sends it: an agent who only observes changes nothing through it"_test = [] {
        Place place;
        place.levels->agents.emplace("agent:ada", control::Level::observe);
        auto ada = place.session(agent_named("ada"));
        expect(code_of(ada, R"({"op":"gate.look","send":[{"op":"cells.set","cell":"a","value":"1"}]})") == "");
        expect(place.cells.said == std::format(R"(["{}"])", openas::error_code::refused)) << place.cells.said;
        expect(place.cells.cells.empty());
    };
}};
