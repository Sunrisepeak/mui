// Governing agents in the kernel (the design 2026-12-20 §13.2–§13.6; the plan's K3, S6): a request that asks a person
// waits as an approval without blocking the agent and runs once a person grants it (once, or from now on); an
// agent's own level narrows what it may do; a transaction is one edit, dropped whole when discarded or when a person
// takes one of its places over; a person marks what agents changed as reviewed.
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

// Cells of text, each set reversibly; `cells.shred` is irreversible and `cells.mail` external.
class Cells final : public agent::Subject {
public:
    std::string_view name() const noexcept override { return "cells"; }
    std::string_view interface_name() const noexcept override { return "example.cells@1"; }
    agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override {
        static constexpr std::array<control::Parameter, 2> parameters{{{"cell", "string", "the cell", true}, {"value", "json", "its text", true}}};
        static constexpr std::array<control::CatalogEntry, 3> all{{
            {{"cells.set", openas::Effect::reversible, false}, "Set a cell", parameters, "json", control::Cost::instant, "cells.set with the value before", false, false, false},
            {{"cells.shred", openas::Effect::irreversible, false}, "Shred every cell", {}, "json", control::Cost::instant, "none", false, false, false},
            {{"cells.mail", openas::Effect::external, false}, "Mail the cells", {}, "json", control::Cost::instant, "none", false, false, false},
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
        answer.data("{}");
    }
    std::map<std::string, std::string> cells;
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

// One workspace: the cells, an access at a level, the books every session shares.
struct Place {
    Cells cells;
    std::shared_ptr<control::Access> access;
    std::shared_ptr<agent::Approvals> approvals = std::make_shared<agent::Approvals>();
    std::shared_ptr<control::Levels> levels = std::make_shared<control::Levels>();
    std::shared_ptr<agent::Changes> changes = std::make_shared<agent::Changes>();
    explicit Place(control::Level level) : access(std::make_shared<control::Access>(control::policy_of(level, std::vector<std::string>{}))) { levels->level = level; }
    agent::SubjectSession session(openas::Actor actor) {
        return agent::SubjectSession({&cells}, {.access = access, .actor = std::move(actor), .changes = changes, .approvals = approvals, .levels = levels});
    }
};

const openas::Actor helper{openas::Kind::agent, "helper", {}}, ana{openas::Kind::person, "ana", {}};

}  // namespace

static UTest cases{"agent.governance", [] {
    "what asks a person waits as an approval; the agent goes on; a person's yes lets it run, once or from now on"_test = [] {
        Place place(control::Level::edit);
        auto agent_session = place.session(helper);
        auto person = place.session(ana);
        const Said asked = ask(agent_session, R"({"op":"cells.shred"})");
        expect(asked.code == "needs-answer" && asked.data.contains("\"pending\":1")) << asked.text;
        expect(ask(agent_session, R"({"op":"cells.set","cell":"a","value":"x"})").done) << "the agent goes on meanwhile";
        expect(ask(agent_session, R"({"op":"approvals","waiting":true})").data.contains("\"operation\":\"cells.shred\""));
        expect(ask(agent_session, R"({"op":"approve","approval":1,"answer":"yes"})").code == "refused") << "only a person answers";
        expect(ask(person, R"({"op":"approve","approval":1,"answer":"yes","scope":"once"})").done);
        expect(ask(agent_session, R"({"op":"cells.shred","approval":1})").done && place.cells.cells.empty());
        expect(ask(agent_session, R"({"op":"cells.shred","approval":1})").code == "needs-answer") << "once: used up";
        // From now on: the same operation runs unasked, until stop.
        const Said mail = ask(agent_session, R"({"op":"cells.mail"})");
        auto pending = mlibs::json::Document::parse(mail.data, "pending");
        expect(fatal(pending.has_value()));
        const auto number = pending->root()["pending"].integer().value_or(0);
        expect(ask(person, std::format(R"({{"op":"approve","approval":{},"answer":"yes","scope":"always"}})", number)).done);
        expect(ask(agent_session, R"({"op":"cells.mail"})").done) << "standing";
        place.approvals->stop("person:ana");
        expect(ask(agent_session, R"({"op":"cells.mail"})").code == "needs-answer") << "stopped: asked again";
    };

    "an agent's own level narrows what the access allows, and the fact says so"_test = [] {
        Place place(control::Level::edit);
        auto facts = std::make_shared<agent::Facts>();
        place.levels->agents["agent:helper"] = control::Level::observe;
        agent::SubjectSession agent_session({&place.cells}, {.access = place.access, .actor = helper, .facts = facts, .changes = place.changes, .levels = place.levels});
        const Said refused = ask(agent_session, R"({"op":"cells.set","cell":"a","value":"x"})");
        expect(refused.code == "refused" && refused.text.contains("own level observe")) << refused.text;
        const auto kept = facts->read({.limit = 10});
        expect(!kept.empty() && kept.back().basis.contains("own level observe"));
        agent::SubjectSession other({&place.cells}, {.access = place.access, .actor = {openas::Kind::agent, "other", {}}, .changes = place.changes, .levels = place.levels});
        expect(ask(other, R"({"op":"cells.set","cell":"a","value":"x"})").done) << "the level for all";
    };

    "a transaction is one edit: committed as one batch, discarded leaving nothing, dropped whole when a person takes it over"_test = [] {
        Place place(control::Level::open);
        auto agent_session = place.session(helper);
        auto person = place.session(ana);
        expect(ask(agent_session, R"({"op":"begin"})").done);
        expect(ask(agent_session, R"({"op":"cells.set","cell":"a","value":"1"})").done && ask(agent_session, R"({"op":"cells.set","cell":"b","value":"2"})").done);
        expect(ask(agent_session, R"({"op":"begin"})").code == "refused") << "one at a time";
        expect(ask(agent_session, R"({"op":"changes","since":0})").data.contains("\"changes\":[]")) << "held back until committed";
        expect(ask(agent_session, R"({"op":"commit"})").data.contains("\"committed\":2"));
        auto read = mlibs::json::Document::parse(ask(person, R"({"op":"changes","since":0})").data, "changes");
        expect(read && read->root()["changes"].size() == 2 && read->root()["changes"][0]["batch"].integer() == read->root()["changes"][1]["batch"].integer());
        expect(ask(agent_session, R"({"op":"undo"})").done && !place.cells.cells.contains("x") && place.cells.cells["a"] == "\"\"" && place.cells.cells["b"] == "\"\"")
            << "one undo takes the whole transaction back";
        // Discarded: nothing of it is left.
        expect(ask(agent_session, R"({"op":"begin"})").done && ask(agent_session, R"({"op":"cells.set","cell":"c","value":"3"})").done);
        expect(ask(agent_session, R"({"op":"discard"})").done && place.cells.cells["c"] == "\"\"");
        // Taken over: the person writes one of its places; at its next request the agent learns, the rest taken back.
        expect(ask(agent_session, R"({"op":"begin"})").done);
        expect(ask(agent_session, R"({"op":"cells.set","cell":"d","value":"agent"})").done && ask(agent_session, R"({"op":"cells.set","cell":"e","value":"agent"})").done);
        expect(ask(person, R"({"op":"cells.set","cell":"d","value":"ana"})").done);
        const Said told = ask(agent_session, R"({"op":"cells.set","cell":"f","value":"agent"})");
        expect(told.code == "refused" && told.text.contains("taken over by person:ana")) << told.text;
        expect(place.cells.cells["d"] == "\"ana\"" && place.cells.cells["e"] == "\"\"" && !place.cells.cells.contains("f")) << "the person's stays; the agent's rest is gone";
    };

    "a person marks what agents changed as reviewed, by batch or under an address"_test = [] {
        Place place(control::Level::open);
        auto agent_session = place.session(helper);
        auto person = place.session(ana);
        expect(ask(agent_session, R"({"op":"cells.set","cell":"a/x","value":"1"})").done && ask(agent_session, R"({"op":"cells.set","cell":"b","value":"2"})").done);
        expect(ask(agent_session, R"({"op":"changes","since":0})").data.contains("\"reviewed\":false"));
        expect(ask(agent_session, R"({"op":"review","at":"a"})").code == "refused") << "a person's to do";
        expect(ask(person, R"({"op":"review","subject":"cells","at":"a"})").data.contains("\"reviewed\":1"));
        auto read = mlibs::json::Document::parse(ask(person, R"({"op":"changes","since":0})").data, "changes");
        expect(read && read->root()["changes"][0]["reviewed"].boolean() == true && read->root()["changes"][1]["reviewed"].boolean() == false);
    };
}};
