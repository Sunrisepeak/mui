// A review through a window's sessions (D-482, D-483): while it is made an agent's acts go on and it is told only that
// one is under way; handed over, `ui.wait` with `review` answers the marks whole; a node to be kept and one another took
// refuse an act on them.
import std;
import mlibs.text.harfbuzz;
import omui.agent;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;
namespace agent = omui::agent;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection collection = [] {
        mlibs::text::FontCollection made{mlibs::text::harfbuzz::shaper()};
        (void)made.add_defaults();
        return made;
    }();
    return collection;
}

// Three buttons, each counting its presses.
struct Marked {
    Runtime                      rt;
    std::shared_ptr<AgentAccess> access = std::make_shared<AgentAccess>();
    int                          saved = 0, loaded = 0, shared = 0;
    double                       now = 0;

    Marked() : rt([] {
          RuntimeOptions options;
          options.fonts = &fonts();
          options.size = {480, 320};
          return options;
      }()) {
        access->set_policy({.mode = AgentMode::development});
        rt.set_agent_access(access);
        const auto button = [](std::string id, int& count) {
            return box({.id = std::move(id), .width = 80, .height = 24, .label = "Button", .on = {{"press", [&count](const Value&) { ++count; }}}});
        };
        rt.mount("main", column({.id = "page", .padding = 8, .gap = 8}, {button("save", saved), button("load", loaded), button("share", shared)}));
        frame();
    }

    void frame() {
        now += 1.0 / 60;
        FrameInput in;
        in.time = seconds(now);
        (void)rt.frame(in);
    }
};

struct Connection {
    agent::ProcessSession session;
    std::vector<Value>    answers;  // as they come, a wait's later

    Connection(Runtime& rt, std::string actor) : session(rt, {.default_actor = std::move(actor)}) {}
    std::string ask(std::string_view line) {
        answers.clear();
        session.request(line, [this](std::string_view record) { answers.push_back(parse_json(record).value()); });
        return text();
    }
    [[nodiscard]] std::string text() const {
        std::string out;
        for (const Value& record : answers) out += record.json() + '\n';
        return out;
    }
};

bool done(std::string_view answer) { return answer.contains("\"exitCode\":0"); }

// The mark an `annotate` answered with: its id.
std::int64_t made(const Connection& connection) {
    for (const Value& record : connection.answers)
        if (const Value* data = record.get("data"); data && data->get("id")) return data->get("id")->as_int();
    return 0;
}

}  // namespace

static UTest cases{"agent.review", [] {

    "a review interrupts nobody; handed over, a waiting agent gets its marks, and what is kept or taken refuses another"_test = [] {
        Marked page;
        Connection alice(page.rt, "person:alice"), bo(page.rt, "agent:bo"), cy(page.rt, "agent:cy");
        expect(done(alice.ask(R"({"op":"review.begin"})"))) << alice.text();
        expect(done(alice.ask(R"({"op":"annotate","subject":"ui","at":"main/save","text":"stays as it is","asks":"keep"})"))) << alice.text();
        const std::int64_t kept = made(alice);
        expect(done(alice.ask(R"({"op":"annotate","subject":"ui","at":"main/load","text":"say what it loads","box":[0,0,1,1]})"))) << alice.text();
        const std::int64_t change = made(alice);

        const std::string during = bo.ask(R"({"op":"ui.act","node":"main/save","action":"activate"})");
        expect(done(during) && page.saved == 1) << during;
        expect(during.contains(R"("state":"making")") && !during.contains("main/load") && !during.contains("stays as")) << during;
        (void)cy.ask(R"({"op":"changes"})");  // (the tree's own changes name the nodes: the review's member is the result's)
        const std::string plain = cy.answers.back().json();
        expect(plain.contains(R"("state":"making")") && !plain.contains("main/load")) << "the protocol's own requests say it: " << plain;

        bo.ask(R"({"op":"ui.wait","review":true,"timeout":30})");
        page.frame();
        bo.session.poll();
        expect(bo.answers.empty()) << bo.text();
        expect(done(alice.ask(R"({"op":"review.submit","words":"two marks"})"))) << alice.text();
        page.frame();
        bo.session.poll();
        const std::string waited = bo.text();
        expect(done(waited) && waited.contains(R"("by":"review")")) << waited;
        expect(waited.contains(R"("address":"main/save")") && waited.contains(R"("address":"main/load")") && waited.contains("say what it loads")) << waited;

        const std::string refused = bo.ask(R"({"op":"ui.act","node":"main/save","action":"activate"})");
        expect(!done(refused) && refused.contains("review 1") && page.saved == 1) << refused;
        const std::string plainly = cy.ask(R"({"op":"act","node":"main/save","action":"activate"})");
        expect(!done(plainly) && plainly.contains("review 1") && page.saved == 1) << plainly;
        expect(done(cy.ask(R"({"op":"ui.act","node":"main/share","action":"activate"})")) && page.shared == 1) << "elsewhere: " << cy.text();

        expect(done(bo.ask(std::format(R"({{"op":"review.take","mark":{}}})", change)))) << bo.text();
        expect(!done(cy.ask(R"({"op":"ui.act","node":"main/load","action":"activate"})")) && page.loaded == 0) << cy.text();
        expect(done(bo.ask(std::format(R"({{"op":"ui.act","node":"main/load","action":"activate","mark":{}}})", change))) && page.loaded == 1) << bo.text();
        expect(done(bo.ask(std::format(R"({{"op":"review.done","mark":{}}})", change)))) << bo.text();
        expect(done(cy.ask(R"({"op":"ui.act","node":"main/load","action":"activate"})"))) << cy.text();

        expect(done(alice.ask(std::format(R"({{"op":"resolve","id":{}}})", kept)))) << alice.text();
        expect(done(cy.ask(R"({"op":"ui.act","node":"main/save","action":"activate"})")) && page.saved == 2) << cy.text();
    };
}};
