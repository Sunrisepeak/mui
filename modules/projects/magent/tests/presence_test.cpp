// The book of where participants are (D-419): one entry a participant whatever session they come by, each part with
// when it changed, the revision raised by changes alone, and a participant gone with all of theirs.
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

// A board of cells: `board.set` writes the one at `at`.
class Board final : public agent::Subject {
public:
    std::string_view name() const noexcept override { return "board"; }
    std::string_view interface_name() const noexcept override { return "example.board@1"; }
    agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override {
        static constexpr std::array<control::Parameter, 2> parameters{{{"at", "string", "the cell", false}, {"value", "string", "its text", true}}};
        static constexpr std::array<control::CatalogEntry, 1> all{{
            {{"board.set", openas::Effect::reversible, false}, "Set a cell", parameters, "json", control::Cost::instant, "board.set with the value before", false, false, false},
        }};
        return all;
    }
    std::uint64_t state_hash() const override { return writes; }
    void operate(std::string_view, const agent::Request&, agent::Answer& answer) override {
        ++writes;
        answer.data("{}");
        answer.result();
    }
    std::uint64_t writes = 0;
};

std::string ask(agent::Session& session, std::string_view line) {
    std::string out;
    session.request(line, [&](std::string_view record) { out += record, out += '\n'; });
    return out;
}

openas::Actor agent_named(std::string name) { return {openas::Kind::agent, std::move(name), {}}; }

}  // namespace

static UTest cases{"meng.agent.presence", [] {
    "a participant's sessions are one entry; the same again changes nothing"_test = [] {
        agent::Presence book;
        const agent::Pointed place{.target = {"document", "promo/0/1"}, .place = {{12, 4}, 2}, .time = 1.5, .doing = "drag"};
        book.point("agent:ada;via=service:session-1", place, 10);
        const auto after = book.revision();
        book.point("agent:ada;via=person:alice", place, 11);
        expect(eq(book.revision(), after)) << "nothing moved";
        expect(fatal(eq(book.all().size(), std::size_t{1})));
        const agent::Participant* ada = book.of("agent:ada");
        expect(fatal(ada != nullptr));
        expect(ada->actor == "agent:ada" && ada->pointer == place && ada->pointed == 10);
        expect(ada->pointer->place.values().size() == 2);
    };

    "pointer, focus and selection move on their own; leaving takes all of them"_test = [] {
        agent::Presence book;
        book.point("person:alice", agent::Pointed{.target = {"ui", "main/list"}}, 1);
        book.focus("person:alice", agent::Target{"ui", "main/search"}, 2);
        book.select("person:alice", {{"document", "a"}, {"document", "b"}}, 3);
        book.select("agent:bo", {{"world", "crate"}}, 4);
        const agent::Participant* alice = book.of("person:alice");
        expect(fatal(alice != nullptr));
        expect(alice->pointed == 1 && alice->focused == 2 && alice->selected == 3 && alice->selection.size() == 2);
        expect(fatal(eq(book.all().size(), std::size_t{2})));
        expect(book.all()[0].actor == "person:alice" && book.all()[1].actor == "agent:bo") << "in the order they came";
        const auto before = book.revision();
        book.leave("person:alice;via=service:session-9");
        expect(book.revision() > before && book.of("person:alice") == nullptr && book.all().size() == 1);
        book.leave("person:alice");
        expect(eq(book.revision(), before + 1)) << "gone once";
    };

    "a request that names an address moves its asker's pointer; point and select are told to others"_test = [] {
        Board board;
        const auto book = std::make_shared<agent::Presence>();
        agent::SubjectSession ada({&board}, {.actor = agent_named("ada"), .presence = book});
        agent::SubjectSession bo({&board}, {.actor = agent_named("bo"), .presence = book});
        expect(ask(ada, R"({"op":"board.set","at":"b3","value":"x","time":2})").contains("\"exitCode\":0"));
        const agent::Participant* one = book->of("agent:ada");
        expect(fatal(one != nullptr && one->pointer.has_value()));
        expect(one->pointer->target == agent::Target{"board", "b3"} && one->pointer->doing == "board.set" && one->pointer->time == 2.0);
        expect(ask(ada, R"({"op":"point","subject":"board","at":"c1","place":[0.5,0.25]})").contains("c1"));
        expect(ask(ada, R"({"op":"select","subject":"board","at":["b3","c1"]})").contains("\"exitCode\":0"));
        const std::string told = ask(bo, R"({"op":"presence"})");
        expect(told.contains("agent:ada") && told.contains("\"place\":[0.5,0.25]") && told.contains(R"({"subject":"board","at":"b3"})")) << told;
        expect(ask(bo, R"({"op":"log"})").contains("presence")) << "reading another's is on record";
        expect(!ask(bo, R"({"op":"changes"})").contains("point")) << "and nothing of it is a change";
        expect(eq(board.writes, std::uint64_t{1}));
        // No `at`: nothing pointed at.
        expect(ask(ada, R"({"op":"point"})").contains("\"pointer\":null"));
        expect(!book->of("agent:ada")->pointer.has_value());
        expect(ask(ada, R"({"op":"point","at":"b3"})").contains("invalid")) << "an address says its subject";
        expect(ask(ada, R"({"op":"point","subject":"board","at":"b3","place":[1,2,3,4,5]})").contains("invalid"));
    };

    "a person's place is theirs: withheld unasked, asked by name it needs their answer"_test = [] {
        Board board;
        const auto book = std::make_shared<agent::Presence>();
        book->point("person:alice", agent::Pointed{.target = {"board", "a1"}, .place = {}, .time = {}, .doing = "drag"}, 1);
        agent::SubjectSession bo({&board}, {.actor = agent_named("bo"), .presence = book});
        const std::string unasked = ask(bo, R"({"op":"presence"})");
        expect(!unasked.contains("a1") && unasked.contains("\"withheld\":1")) << unasked;
        expect(ask(bo, R"({"op":"presence","actor":"person:alice"})").contains("needs-answer"));
        expect(ask(bo, R"({"op":"presence","actor":"person:alice","answer":"yes"})").contains("a1"));
        agent::SubjectSession alice({&board}, {.actor = {openas::Kind::person, "alice", {}}, .presence = book});
        expect(ask(alice, R"({"op":"presence"})").contains("a1")) << "their own";
        expect(ask(alice, R"({"op":"board.set","at":"z9","value":"y"})").contains("\"exitCode\":0"));
        expect(book->of("person:alice")->pointer->target.at == "a1") << "a person's pointer is where their editor says they point";
    };
}};
