// The book of changes and claims' fairness (the design 2026-12-20 §11.4, §13.2; the plan's K2, K3, K5): what changed,
// by address, the same for every reader and resumed from a cursor; a batch merged per safe point; a participant takes
// back its own last change, refused when another has changed the same place since; a claim renewed while another
// waits is let go after a while.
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

// Cells of text: `board.set` sets one (and says how it is taken back); `board.twice` sets one twice in one answer.
class Board final : public agent::Subject {
public:
    std::string_view name() const noexcept override { return "board"; }
    std::string_view interface_name() const noexcept override { return "example.board@1"; }
    agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override {
        static constexpr std::array<control::Parameter, 2> parameters{{{"cell", "string", "the cell", false}, {"value", "json", "its text", false}}};
        static constexpr std::array<control::CatalogEntry, 2> all{{
            {{"board.set", openas::Effect::reversible, false}, "Set a cell", parameters, "json", control::Cost::instant, "board.set with the value before", false, false, false},
            {{"board.twice", openas::Effect::reversible, false}, "Set a cell twice at once", parameters, "json", control::Cost::instant, "board.set with the value before", false, false, false},
        }};
        return all;
    }
    control::Guide guide() const noexcept override { return {"A board of cells.", {}}; }
    std::uint64_t state_hash() const override { return std::hash<std::string>{}(std::format("{}", cells)); }
    void operate(std::string_view operation, const agent::Request& request, agent::Answer& answer) override {
        const std::string cell = request["cell"].text().value_or("");
        const std::string before = cells.contains(cell) ? cells[cell] : std::string("\"\"");
        const std::string value = request["value"].dump();
        if (operation == "board.twice") answer.changed(cell, "value", "set", "\"first\"");
        cells[cell] = value;
        answer.changed(cell, "value", "set", value);
        answer.undo(std::format(R"({{"op":"board.set","cell":{},"value":{}}})", agent::json_text(cell), before));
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

}  // namespace

static UTest cases{"agent.changes", [] {
    "what changed, by address: the same sequence for every reader, resumed from a cursor, a property merged per batch"_test = [] {
        Board board;
        auto book = std::make_shared<agent::Changes>();
        agent::SubjectSession ada({&board}, {.actor = {openas::Kind::agent, "ada", {}}, .changes = book});
        agent::SubjectSession bo({&board}, {.actor = {openas::Kind::agent, "bo", {}}, .changes = book});
        expect(ask(ada, R"({"op":"board.set","cell":"a/one","value":"x"})").done);
        expect(ask(bo, R"({"op":"board.twice","cell":"b","value":"y"})").done);
        const Said first = ask(ada, R"({"op":"changes","since":0})"), second = ask(bo, R"({"op":"changes","since":0})");
        expect(first.done && first.data == second.data) << first.data;
        auto read = mlibs::json::Document::parse(first.data, "changes");
        expect(fatal(read.has_value()));
        expect(eq(read->root()["changes"].size(), std::size_t{2})) << "board.twice set `b` twice in one batch: one change, its last value";
        expect(read->root()["changes"][1]["value"].text() == "y" && read->root()["changes"][1]["by"].text() == "agent:bo");
        expect(read->root()["cursor"].integer() == 2 && read->root()["lost"].boolean() == false);
        // From its cursor a reader reads only what is new; under an address, only what is there.
        expect(ask(ada, R"({"op":"board.set","cell":"a/two","value":"z"})").done);
        auto next = mlibs::json::Document::parse(ask(bo, R"({"op":"changes","since":2})").data, "changes");
        expect(next && next->root()["changes"].size() == 1 && next->root()["changes"][0]["address"].text() == "a/two");
        auto under = mlibs::json::Document::parse(ask(bo, R"({"op":"changes","since":0,"at":"a"})").data, "changes");
        expect(under && under->root()["changes"].size() == 2) << "a/one and a/two are under a";
        // A small book drops the oldest: a cursor from before them is told it lost some.
        auto small = std::make_shared<agent::Changes>(2);
        agent::SubjectSession cy({&board}, {.actor = {openas::Kind::agent, "cy", {}}, .changes = small});
        for (const std::string_view cell : {"c1", "c2", "c3"}) expect(ask(cy, std::format(R"({{"op":"board.set","cell":"{}","value":1}})", cell)).done);
        auto lost = mlibs::json::Document::parse(ask(cy, R"({"op":"changes","since":0})").data, "changes");
        expect(lost && lost->root()["lost"].boolean() == true);
    };

    "each takes back its own last change; refused, with ways out, when another changed the same place since"_test = [] {
        Board board;
        auto book = std::make_shared<agent::Changes>();
        agent::SubjectSession ada({&board}, {.actor = {openas::Kind::agent, "ada", {}}, .changes = book});
        agent::SubjectSession bo({&board}, {.actor = {openas::Kind::agent, "bo", {}}, .changes = book});
        expect(ask(ada, R"({"op":"undo"})").code == "not-found") << "nothing of hers yet";
        expect(ask(ada, R"({"op":"board.set","cell":"a","value":"ada"})").done);
        expect(ask(bo, R"({"op":"board.set","cell":"b","value":"bo"})").done);
        expect(ask(ada, R"({"op":"undo"})").done && board.cells["a"] == "\"\"" && board.cells["b"] == "\"bo\"") << "hers alone taken back";
        expect(ask(ada, R"({"op":"board.set","cell":"a","value":"ada again"})").done);
        expect(ask(bo, R"({"op":"board.set","cell":"a","value":"bo over"})").done);
        const Said refused = ask(ada, R"({"op":"undo"})");
        expect(refused.code == "refused" && refused.text.contains("agent:bo") && board.cells["a"] == "\"bo over\"") << refused.text;
        // Once bo takes his back, hers can go too: what was taken back leaves the place as it was.
        expect(ask(bo, R"({"op":"undo"})").done && board.cells["a"] == "\"ada again\"");
        expect(ask(ada, R"({"op":"undo"})").done && board.cells["a"] == "\"\"");
        expect(ask(bo, R"({"op":"undo"})").done && board.cells["b"] == "\"\"") << "and bo's first, still his to take back";
    };

    "a claim renewed while another waits is let go after renew_limit; without a waiter it stays"_test = [] {
        agent::Claims claims;
        const agent::ClaimRequest part{.part = "doc/title", .property = {}, .subtree = false, .intent = "editing", .seconds = 10};
        expect(claims.claim(part, "agent:ada", 0).has_value());
        const auto refused = claims.claim(part, "agent:bo", 1);
        expect(!refused && refused.error().actor == "agent:ada") << "bo waits";
        expect(claims.waiting(2).size() == 1);
        // ada renews before her lease ends; bo keeps asking, as one waiting does (each refusal keeps it waiting).
        for (const double at : {9.0, 18.0, 27.0}) {
            expect(claims.claim(part, "agent:ada", at).has_value()) << std::format("renewed at {}: not yet long", at);
            expect(!claims.claim(part, "agent:bo", at + 1).has_value()) << std::format("bo still waits at {}", at + 1);
        }
        const auto let_go = claims.claim(part, "agent:ada", agent::Claims::renew_limit + 1);
        expect(!let_go && let_go.error().actor == "agent:bo" && let_go.error().intent == "waiting") << "the waiter named";
        expect(claims.claim(part, "agent:bo", agent::Claims::renew_limit + 2).has_value()) << "and the part is bo's";
        expect(claims.waiting(agent::Claims::renew_limit + 3).empty());
        agent::Claims alone;
        expect(alone.claim(part, "agent:ada", 0).has_value());
        for (double now = 9; now < 100; now += 9) expect(alone.claim(part, "agent:ada", now).has_value()) << "no one waits: renewed as asked";
    };
}};
