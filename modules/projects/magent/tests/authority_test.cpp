// Who may do what (D-137, D-155, D-419): a name never raises, a yes is about the one it was asked of, and a
// refused `redo` throws nothing away.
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

// Cells: `cells.set` writes one and can be taken back, `cells.shred` cannot; a cell named `locked` is refused.
class Cells final : public agent::Subject {
public:
    std::string_view name() const noexcept override { return "cells"; }
    std::string_view interface_name() const noexcept override { return "example.cells@1"; }
    agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override {
        static constexpr std::array<control::Parameter, 2> parameters{{{"cell", "string", "the cell", true}, {"value", "json", "its text", true}}};
        static constexpr std::array<control::CatalogEntry, 2> all{{
            {{"cells.set", openas::Effect::reversible, false}, "Set a cell", parameters, "json", control::Cost::instant, "cells.set with the value before", false, false, false},
            {{"cells.shred", openas::Effect::irreversible, false}, "Shred every cell", {}, "json", control::Cost::instant, "none", false, false, false},
        }};
        return all;
    }
    control::Guide guide() const noexcept override { return {"Cells.", {}}; }
    std::uint64_t state_hash() const override { return std::hash<std::string>{}(std::format("{}", cells)); }
    std::vector<agent::SeatInfo> seats() const override { return offered; }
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
    std::vector<agent::SeatInfo> offered;
};

struct Said {
    bool done = false;
    std::string all, data, code, text;
};
Said ask(agent::Session& session, std::string_view line) {
    Said out;
    session.request(line, [&](std::string_view record) {
        out.all += record, out.all += '\n';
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

openas::Actor agent_named(std::string name) { return {openas::Kind::agent, std::move(name), {}}; }
const openas::Actor ana{openas::Kind::person, "ana", {}};

// One workspace: the release default access, the books every session shares.
struct Place {
    Cells cells;
    std::shared_ptr<control::Access>   access = std::make_shared<control::Access>(control::Policy{});
    std::shared_ptr<agent::Approvals>  approvals = std::make_shared<agent::Approvals>();
    std::shared_ptr<control::Levels>   levels = std::make_shared<control::Levels>();
    std::shared_ptr<agent::Changes>    changes = std::make_shared<agent::Changes>();
    std::shared_ptr<agent::Facts>      facts = std::make_shared<agent::Facts>();
    std::shared_ptr<agent::Claims>     claims = std::make_shared<agent::Claims>();
    std::shared_ptr<agent::Presence>   presence = std::make_shared<agent::Presence>();
    std::function<std::shared_ptr<const agent::Role>(const openas::Actor&)> roles;
    agent::SubjectSession session(openas::Actor actor) {
        agent::SessionOptions options{.access = access, .actor = actor, .facts = facts, .changes = changes, .claims = claims, .presence = presence,
                                      .approvals = approvals, .levels = levels, .role_of = roles};
        if (roles) options.role = roles(actor);
        return agent::SubjectSession({&cells}, std::move(options));
    }
    void grant(std::string_view text) { access->give(openas::parse_grant(text).value()); }
};

constexpr std::string_view set_by_helper = R"({"op":"cells.set","cell":"a","value":"x","actor":"agent:helper"})";
constexpr std::string_view shred_by_helper = R"({"op":"cells.shred","actor":"agent:helper"})";

}  // namespace

static UTest cases{"agent.authority", [] {
    "a name never raises: the lower of the two levels holds, and the record says through whom"_test = [] {
        Place place;
        place.levels->agents.emplace("agent:tool", control::Level::observe);
        auto tool = place.session(agent_named("tool"));
        const Said named = ask(tool, set_by_helper);
        expect(named.code == "refused" && place.cells.cells.empty()) << named.all;
        expect(named.text.contains("agent:tool")) << "it says whose level: " << named.text;
        expect(ask(tool, R"({"op":"cells.set","cell":"a","value":"x"})").code == "refused");

        auto free = place.session(agent_named("speaker"));
        expect(ask(free, set_by_helper).done) << "a connection not narrowed speaks for another as before";
        const std::string log = ask(free, R"({"op":"log","subject":"cells"})").data;
        expect(log.contains(R"("through":"agent:speaker")")) << "through whom it was asked: " << log;
        auto helper = place.session(agent_named("helper"));
        expect(ask(helper, R"({"op":"cells.set","cell":"b","value":"y"})").done);
        const std::string after = ask(helper, R"({"op":"log","subject":"cells","limit":1})").data;
        expect(!after.contains("through")) << "asked as itself: nothing to say: " << after;

        // The named one's own level holds too.
        place.levels->agents.emplace("agent:held", control::Level::observe);
        expect(ask(free, R"({"op":"cells.set","cell":"c","value":"z","actor":"agent:held"})").code == "refused");
    };

    "both roles bound what is asked under another's name"_test = [] {
        Place place;
        const auto narrow = std::make_shared<const agent::Role>(agent::Role{.name = "guest", .doc = {}, .level = control::Level::edit, .subjects = {"elsewhere"}, .reviews = {}});
        place.roles = [narrow](const openas::Actor& actor) { return actor.name == "tool" ? narrow : nullptr; };
        auto tool = place.session(agent_named("tool"));
        const Said named = ask(tool, set_by_helper);
        expect(named.code == "refused" && place.cells.cells.empty()) << named.all;
        expect(ask(tool, R"({"op":"role","actor":"agent:helper"})").data.contains("guest")) << "what bounds it is said";
    };

    "a grant of the named one's does not carry to the connection, nor a yes given to it"_test = [] {
        Place place;
        place.cells.cells["a"] = "\"kept\"";
        place.grant("agent:helper=irreversible@cells.shred");
        auto tool = place.session(agent_named("tool"));
        const Said named = ask(tool, shred_by_helper);
        expect(named.code == "needs-answer" && !place.cells.cells.empty()) << named.all;
        expect(ask(tool, R"({"op":"approvals","actor":"agent:helper"})").data.contains(R"("via":"agent:tool")"));

        // A yes for the session to what the connection asked serves the connection …
        auto person = place.session(ana);
        expect(ask(person, R"({"op":"approve","approval":1,"answer":"yes","scope":"once"})").done);
        expect(ask(tool, R"({"op":"cells.shred","actor":"agent:helper","approval":1})").done && place.cells.cells.empty());

        // … and one given to what the named one asked itself is not the connection's.
        Place other;
        other.cells.cells["a"] = "\"kept\"";
        auto helper = other.session(agent_named("helper"));
        auto again = other.session(agent_named("tool"));
        auto owner = other.session(ana);
        expect(ask(helper, R"({"op":"cells.shred"})").code == "needs-answer");
        expect(ask(owner, R"({"op":"approve","approval":1,"answer":"yes","scope":"always"})").done);
        expect(ask(again, shred_by_helper).code == "needs-answer" && !other.cells.cells.empty()) << "a standing yes of another's";
        expect(ask(again, R"({"op":"cells.shred","actor":"agent:helper","approval":1})").code == "needs-answer") << "nor its number";
        expect(ask(helper, R"({"op":"cells.shred"})").done) << "its own goes on as before";
    };

    "an approver answers by a grant of its own connection, and never what that connection asked"_test = [] {
        Place place;
        place.grant("agent:judge=irreversible@cells.*|answers=agent:helper");
        auto helper = place.session(agent_named("helper"));
        expect(ask(helper, R"({"op":"cells.shred"})").code == "needs-answer");
        auto tool = place.session(agent_named("tool"));
        const Said posed = ask(tool, R"({"op":"approve","approval":1,"answer":"yes","actor":"agent:judge"})");
        expect(posed.code == "refused") << "the judge's grant is not the tool's: " << posed.all;
        auto judge = place.session(agent_named("judge"));
        expect(ask(judge, R"({"op":"approve","approval":1,"answer":"yes"})").done) << "the judge itself";

        Place second;
        second.grant("agent:tool=irreversible@cells.*|answers=agent:helper");
        auto asking = second.session(agent_named("tool"));
        expect(ask(asking, shred_by_helper).code == "needs-answer");
        const Said own = ask(asking, R"({"op":"approve","approval":1,"answer":"yes"})");
        expect(own.code == "refused") << "it asked that itself, under a name: " << own.all;
    };

    "a connection not narrowed by a name sits only where both may"_test = [] {
        Place place;
        place.cells.offered.push_back({.at = "guard", .view = "senses", .tier = "npc", .who = {"agent:helper"}});
        auto tool = place.session(agent_named("tool"));
        expect(ask(tool, R"({"op":"sit","subject":"cells","at":"guard","actor":"agent:helper"})").code == "refused");
        auto helper = place.session(agent_named("helper"));
        expect(ask(helper, R"({"op":"sit","subject":"cells","at":"guard"})").done);
    };

    "a development session stays open, whoever is named"_test = [] {
        Place place;
        place.access = std::make_shared<control::Access>(control::Policy{.mode = control::Mode::development});
        const auto session = place.access->open_session();
        agent::SubjectSession tool({&place.cells}, {.access = place.access, .session = session, .actor = agent_named("tool"), .approvals = place.approvals});
        expect(ask(tool, set_by_helper).done);
    };

    "a yes about one person opens that one's place and acts, and no one else's"_test = [] {
        Place place;
        place.presence->point("person:ana", agent::Pointed{.target = {"cells", "a1"}, .place = {}, .time = {}, .doing = "drag"}, 1);
        place.presence->point("person:ben", agent::Pointed{.target = {"cells", "b2"}, .place = {}, .time = {}, .doing = "drag"}, 2);
        auto bo = place.session(agent_named("bo"));
        auto person = place.session(ana);
        constexpr std::string_view of_ana = R"({"op":"presence","of":"person:ana"})", of_ben = R"({"op":"presence","of":"person:ben"})";
        expect(ask(bo, of_ana).code == "needs-answer");
        expect(ask(bo, R"({"op":"approvals"})").data.contains(R"("about":"person:ana")")) << "it says whom it is about";
        expect(ask(person, R"({"op":"approve","approval":1,"answer":"yes","scope":"session"})").done);
        expect(ask(bo, of_ana).data.contains("a1"));
        const Said other = ask(bo, of_ben);
        expect(other.code == "needs-answer" && !other.data.contains("b2")) << other.all;
        const std::string all = ask(bo, R"({"op":"presence"})").data;
        expect(all.contains("a1") && !all.contains("b2") && all.contains(R"("withheld":1)")) << all;
        expect(ask(bo, R"({"op":"acts","of":"person:ben"})").code == "needs-answer") << "their acts by the same rule";

        // One granted once covers its request alone.
        auto cy = place.session(agent_named("cy"));
        expect(ask(cy, of_ben).code == "needs-answer");
        const std::string waiting = ask(cy, R"({"op":"approvals","waiting":true})").data;
        const auto document = mlibs::json::Document::parse(waiting, "approvals");
        expect(fatal(document.has_value()));
        const auto number = document->root()["approvals"][0]["approval"].integer().value_or(0);
        expect(ask(person, std::format(R"({{"op":"approve","approval":{},"answer":"yes"}})", number)).done);
        expect(ask(cy, std::format(R"({{"op":"presence","of":"person:ana","approval":{}}})", number)).code == "needs-answer") << "not ana's";
        expect(ask(cy, std::format(R"({{"op":"presence","approval":{}}})", number)).data.contains("b2"));

        // With no book, a bare yes names nobody: the people stay withheld.
        agent::SubjectSession bare({&place.cells}, {.actor = agent_named("di"), .presence = place.presence});
        const std::string unasked = ask(bare, R"({"op":"presence","answer":"yes"})").data;
        expect(!unasked.contains("a1") && !unasked.contains("b2")) << unasked;
    };

    "a redo or an undo inside a transaction is refused there, and the transaction stays"_test = [] {
        Place place;
        auto helper = place.session(agent_named("helper"));
        expect(ask(helper, R"({"op":"cells.set","cell":"a","value":"one"})").done);
        expect(ask(helper, R"({"op":"undo"})").done);
        expect(ask(helper, R"({"op":"begin"})").done);
        expect(ask(helper, R"({"op":"cells.set","cell":"b","value":"two"})").done);
        for (const std::string_view line : {std::string_view(R"({"op":"redo"})"), std::string_view(R"({"op":"undo"})")}) {
            const Said said = ask(helper, line);
            expect(said.code == "refused" && said.all.contains(R"("op":"commit")") && said.all.contains(R"("op":"discard")")) << said.all;
        }
        const Said committed = ask(helper, R"({"op":"commit"})");
        expect(committed.done && committed.data.contains(R"("committed":1)")) << committed.all;
        expect(place.cells.cells["b"] == "\"two\"" && place.cells.cells["a"] == "\"\"");
        expect(ask(helper, R"({"op":"undo"})").done && place.cells.cells["b"] == "\"\"") << "the transaction is one change, taken back whole";
    };
}};
