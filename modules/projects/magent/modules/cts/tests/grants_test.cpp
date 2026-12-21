// Grants with places, an end and a budget, and approvers, in the kernel (the plan's MK6, MK7; openas 0.2.3–0.2.6), on
// the suite's poster: a session opened on a grant writes and reads at its places unasked and is refused elsewhere —
// or where its place cannot be told — with the ways to its places; its budget refuses what is past it; others'
// records outside its places are withheld; an approver answers in the person's stead, for this once, within its
// approval, and the fact names it, its chain of delegation and the approval.
import std;
import openas;
import meng.agent.cts;
import meng.agent.control;
import mlibs.json;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace control = meng::agent::control;
namespace contract = meng::agent::cts;

namespace {

struct Said {
    bool done = false;
    std::string data, code, text, next;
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
            out.next = root["next"].dump();
        }
        if (root["kind"].text() == "result") out.done = root["exitCode"].integer() == 0;
    });
    return out;
}

openas::Grant grant_of(std::string_view text) {
    auto grant = openas::parse_grant(text);
    expect(fatal(grant.has_value())) << text;
    return *grant;
}

// The poster at `edit`, with the books every session shares.
struct Studio {
    contract::Poster poster;
    std::shared_ptr<control::Access> access = std::make_shared<control::Access>(control::policy_of(control::Level::edit, std::vector<std::string>{}));
    std::shared_ptr<agent::Facts> facts = std::make_shared<agent::Facts>();
    std::shared_ptr<agent::Changes> changes = std::make_shared<agent::Changes>();
    std::shared_ptr<agent::Approvals> approvals = std::make_shared<agent::Approvals>();
    agent::SubjectSession session(openas::Actor actor, control::Restrictions restrictions = {}) {
        return agent::SubjectSession({&poster}, {.access = access, .session = access->open_session(std::move(restrictions)), .actor = std::move(actor), .facts = facts,
                                                 .changes = changes, .approvals = approvals});
    }
};

const openas::Actor tester{openas::Kind::agent, "tester", {}}, ana{openas::Kind::person, "ana", {}};

}  // namespace

static UTest cases{"agent.grants", [] {
    "a session on a grant writes and reads at its places; elsewhere, or where it cannot tell, it is refused with the ways there"_test = [] {
        Studio studio;
        const openas::Grant grant = grant_of("agent:tester=reversible@poster.*,tree,props#poster/sky");
        studio.access->give(grant);
        auto session = studio.session(tester, control::restrictions_of(grant));
        expect(ask(session, R"({"op":"poster.set","at":"sky/sun","property":"fill","value":"#3366ff"})").done);
        const Said elsewhere = ask(session, R"({"op":"poster.set","at":"ground/house","property":"fill","value":"#000000"})");
        expect(elsewhere.code == "refused" && elsewhere.text.contains("places (poster/sky) do not hold `poster/ground/house`")) << elsewhere.text;
        expect(elsewhere.next.contains(R"("at":"sky")")) << "its way: what is at its place: " << elsewhere.next;
        expect(!studio.poster.text().contains("#000000")) << "nothing changed there";
        const Said untold = ask(session, R"({"op":"poster.insert","parent":"sky","kind":"circle","id":"moon"})");
        expect(untold.code == "refused" && untold.text.contains("cannot be told")) << untold.text;
        // Readings too: what leaves the machine is what its places hold.
        expect(ask(session, R"({"op":"props","subject":"poster","at":"sky/sun"})").done);
        expect(ask(session, R"({"op":"tree","subject":"poster","at":"sky"})").done);
        const Said above = ask(session, R"({"op":"tree","subject":"poster"})");
        expect(above.code == "refused" && above.next.contains(R"("at":"sky")")) << above.text;
        expect(ask(session, R"({"op":"props","subject":"poster","at":"ground/house"})").code == "refused");
    };

    "its budget: what it let run is spent, and the request past it is refused"_test = [] {
        Studio studio;
        const openas::Grant grant = grant_of("agent:tester=reversible@poster.*|runs=2");
        studio.access->give(grant);
        auto session = studio.session(tester, control::restrictions_of(grant));
        expect(ask(session, R"({"op":"poster.set","at":"sky/sun","property":"x","value":100})").done);
        expect(ask(session, R"({"op":"poster.set","at":"sky/sun","property":"x","value":101})").done);
        const Said past = ask(session, R"({"op":"poster.set","at":"sky/sun","property":"x","value":102})");
        expect(past.code == "refused" && past.text.contains("budget of 2 for poster.* is spent")) << past.text;
        expect(studio.access->given().front().ran == 2u);
        const auto facts = studio.facts->read({.failed = true, .limit = 5});
        expect(!facts.empty() && facts.back().basis.contains("is spent")) << "the fact keeps why";
    };

    "others' records outside its places are withheld, and the answer says how many"_test = [] {
        Studio studio;
        auto person = studio.session(ana);
        expect(ask(person, R"({"op":"poster.set","at":"sky/sun","property":"x","value":90})").done);
        expect(ask(person, R"({"op":"poster.set","at":"ground/house","property":"x","value":20})").done);
        const openas::Grant grant = grant_of("agent:tester=reversible@poster.*#poster/sky");
        auto session = studio.session(tester, control::restrictions_of(grant));
        const Said changes = ask(session, R"({"op":"changes"})");
        expect(changes.data.contains("sky/sun") && !changes.data.contains("ground/house") && changes.data.contains("\"withheld\":1")) << changes.data;
        const Said log = ask(session, R"({"op":"log"})");
        expect(log.data.contains("sky/sun") && !log.data.contains("ground/house") && log.data.contains("\"withheld\":1")) << log.data;
        auto unbounded = studio.session(tester);
        expect(ask(unbounded, R"({"op":"changes"})").data.contains("ground/house")) << "a session without places reads them all";
    };

    "an approver answers in the person's stead, for this once and within its approval; the fact names its chain"_test = [] {
        Studio studio;
        const openas::Actor writer{openas::Kind::agent, "writer", {}};
        const auto checker = openas::parse("agent:checker;via=agent:reviewer");
        expect(fatal(checker.has_value()));
        studio.access->give(grant_of("agent:reviewer=reversible@poster.*#poster/ground|answers=agent:writer|runs=1"));
        // The writer's removals ask its person first.
        auto writing = studio.session(writer, {.asks = std::vector<std::string>{"poster.remove"}});
        const Said asked = ask(writing, R"({"op":"poster.remove","at":"ground/house"})");
        expect(asked.code == "needs-answer" && asked.data.contains("\"pending\":1")) << asked.text;
        expect(ask(writing, R"({"op":"approve","approval":1,"answer":"yes"})").code == "refused") << "never its own";
        auto reviewing = studio.session(*checker);
        const Said listed = ask(reviewing, R"({"op":"approvals","waiting":true})");
        expect(listed.data.contains("\"answers\":true")) << "an approver finds what it answers: " << listed.data;
        expect(ask(reviewing, R"({"op":"approve","approval":1,"answer":"yes","scope":"always"})").code == "refused") << "a standing yes is a person's grant";
        const Said approved = ask(reviewing, R"({"op":"approve","approval":1,"answer":"yes"})");
        expect(approved.done && approved.data.contains("agent:checker;via=agent:reviewer") && approved.data.contains("the approval 1")) << approved.text << approved.data;
        expect(ask(writing, R"({"op":"poster.remove","at":"ground/house","approval":1})").done);
        const auto facts = studio.facts->read({.limit = 10});
        const auto removed = std::ranges::find_if(facts, [](const agent::Fact& fact) { return fact.operation == "poster.remove" && fact.outcome == "done"; });
        expect(fatal(removed != facts.end()));
        expect(removed->basis.contains("approved (1) by agent:checker;via=agent:reviewer through the approval 1")) << removed->basis;
        expect(std::ranges::any_of(facts, [](const agent::Fact& fact) { return fact.operation == "approve" && fact.basis.contains("the approval 1"); }));
        // Its budget was one answer; and the sky is outside it.
        const Said again = ask(writing, R"({"op":"poster.remove","at":"sky/sun"})");
        expect(again.code == "needs-answer") << again.text;
        expect(ask(reviewing, R"({"op":"approve","approval":2,"answer":"yes"})").code == "refused");
    };
}};
