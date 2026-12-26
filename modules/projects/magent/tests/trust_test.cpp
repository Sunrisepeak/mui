// Trust earned by a record (the world plan's WO14; meng.agent.control's Trust): off, an agent acts at the level set for
// it; on, at the level its record in a subject earns between the floor and that level — each change a person looked at
// and kept counts, a change taken back costs, a request a person refused costs a level; the ceiling stays the person's.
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

// A pad: notes written (reversible, each a change told by address, with its undo) and torn out (irreversible).
class Pad final : public agent::Subject {
public:
    std::string_view name() const noexcept override { return "pad"; }
    std::string_view interface_name() const noexcept override { return "example.pad@1"; }
    agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override {
        static constexpr std::array<control::CatalogEntry, 2> all{{
            {{"pad.note", openas::Effect::reversible, false}, "Write a note", {}, "json", control::Cost::instant, "pad.note with the text before", false, false, false},
            {{"pad.tear", openas::Effect::irreversible, false}, "Tear the notes out", {}, "json", control::Cost::instant, "none", false, false, false},
        }};
        return all;
    }
    control::Guide guide() const noexcept override { return {"A pad.", {}}; }
    std::uint64_t state_hash() const override { return std::hash<std::string>{}(text) | 1; }
    void operate(std::string_view operation, const agent::Request& request, agent::Answer& answer) override {
        if (operation == "pad.note") {
            const std::string before = text;
            text = std::string(request["text"].text().value_or(""));
            answer.changed("note", "text", "set", agent::json_text(text));
            answer.undo(std::format(R"({{"op":"pad.note","text":{}}})", agent::json_text(before)));
        } else {
            text.clear();
            ++torn;
        }
        answer.data("{}");
    }
    std::string text;
    int torn = 0;
};

// How a request ended: done, needs-answer (asked first), or refused.
std::string ended(agent::SubjectSession& session, std::string_view line, std::string* basis = nullptr) {
    std::string out = "done";
    session.request(line, [&](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        if (parsed->root()["kind"].text() == "error") {
            out = parsed->root()["code"].text().value_or("");
            if (basis) *basis = parsed->root()["text"].text().value_or("");
        }
    });
    return out;
}

struct Desk {
    Pad pad;
    std::shared_ptr<control::Levels> levels = std::make_shared<control::Levels>();
    std::shared_ptr<agent::Changes> changes = std::make_shared<agent::Changes>();
    std::shared_ptr<agent::Approvals> approvals = std::make_shared<agent::Approvals>();
    std::shared_ptr<control::Access> access = std::make_shared<control::Access>(control::policy_of(control::Level::open, std::vector<std::string>{}));
    agent::SubjectSession helper{{&pad}, {.access = access, .session = access->open_session(), .actor = {openas::Kind::agent, "helper", {}}, .changes = changes,
                                          .approvals = approvals, .levels = levels}};
    agent::SubjectSession person{{&pad}, {.actor = {openas::Kind::person, "ana", {}}, .changes = changes, .approvals = approvals}};

    Desk() {
        levels->level = control::Level::open;  // the ceiling: what the person allows any agent at most
        levels->trust = {.on = true, .floor = control::Level::propose, .promote = 2, .undone = 1};
    }
    // Two notes, looked at and kept by the person.
    void earn() {
        expect(ended(helper, R"({"op":"pad.note","text":"one"})") == "done");
        expect(ended(helper, R"({"op":"pad.note","text":"two"})") == "done");
        expect(ended(person, R"({"op":"review","subject":"pad"})") == "done");
    }
};

}  // namespace

UTest cases{"agent.trust", [] {
    "off, the level set; on, the floor until the record earns more — each level by changes a person kept"_test = [] {
        Desk desk;
        desk.levels->trust.on = false;
        expect(ended(desk.helper, R"({"op":"pad.tear"})") == "done") << "off: the level set for every agent, open";
        desk.levels->trust.on = true;
        std::string basis;
        expect(ended(desk.helper, R"({"op":"pad.tear"})", &basis) == "refused") << "on, nothing kept yet: the floor, propose";
        expect(basis.contains("the level its record in `pad` earns, propose (0 kept, 0 taken back, 0 refused; at most open)")) << basis;
        desk.earn();
        expect(ended(desk.helper, R"({"op":"pad.tear"})") == "needs-answer") << "two kept: edit — an irreversible change asked first";
        desk.earn();
        std::string why;
        expect(ended(desk.helper, R"({"op":"pad.tear"})", &why) == "done") << "four kept: open — " << why;
    };

    "a change taken back costs, a refusal costs a level, the ceiling is the person's"_test = [] {
        Desk desk;
        desk.earn();
        desk.earn();
        expect(ended(desk.helper, R"({"op":"undo"})") == "done") << "its last note taken back";
        expect(ended(desk.helper, R"({"op":"pad.tear"})") == "needs-answer") << "4 kept less 1: edit again";
        // Asked first and refused by the person: a level down.
        const auto waiting = desk.approvals->list("agent:helper", true);
        expect(fatal(waiting.size() == 1u));
        expect(ended(desk.person, std::format(R"({{"op":"approve","approval":{},"answer":"no"}})", waiting.front().id)) == "done");
        expect(ended(desk.helper, R"({"op":"pad.tear"})") == "refused") << "refused once: propose";
        // However much it earns, never past the level the person set for it.
        desk.levels->agents.insert_or_assign("agent:helper", control::Level::edit);
        for (int round = 0; round < 4; ++round) desk.earn();
        expect(ended(desk.helper, R"({"op":"pad.tear"})") == "needs-answer") << "at most edit";
        expect(ended(desk.person, R"({"op":"pad.tear"})") == "done") << "a person is not an agent with a record";
    };

    "policy@1 carries trust: read, written the same bytes, refused with its words"_test = [] {
        const std::string text = R"({"$format":"policy@1","policy":{"level":"edit","merges":["*.history.merge"],"trust":{"floor":"observe","promote":5,"undone":2}}})";
        const auto read = control::read_levels(text);
        expect(fatal(read.has_value())) << (read ? "" : read.error());
        expect(read->trust.on && read->trust.floor == control::Level::observe && read->trust.promote == 5 && read->trust.undone == 2);
        expect(control::write_levels(*read) == text) << control::write_levels(*read);
        expect(!control::write_levels(control::Levels{}).contains("trust")) << "off unless turned on";
        const auto wrong = control::read_levels(R"({"$format":"policy@1","policy":{"trust":{"floor":"boss"}}})");
        expect(!wrong.has_value() && wrong.error().starts_with("/policy/trust/floor: one of")) << (wrong ? "read" : wrong.error());
        expect(control::earned({.on = true, .floor = control::Level::propose, .promote = 2}, control::Level::observe, {.kept = 10}) == control::Level::observe)
            << "a ceiling under the floor is the ceiling";
    };
}};
