// The four levels (the design 2026-12-20 §13.4, the plan's K4): the same requests, asked under each level, are
// decided differently, and each decision is on record with its basis; reading another actor's facts is itself a
// fact.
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

// A subject with one operation of each effect, and a merge into the main line.
class Desk final : public agent::Subject {
public:
    std::string_view name() const noexcept override { return "desk"; }
    std::string_view interface_name() const noexcept override { return "example.desk@1"; }
    agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override {
        static constexpr std::array<control::CatalogEntry, 5> all{{
            {{"desk.look", openas::Effect::read, false}, "What is on the desk", {}, "json", control::Cost::instant, "", false, false, false},
            {{"desk.note", openas::Effect::reversible, false}, "Write a note", {}, "json", control::Cost::instant, "desk.note again", false, false, false},
            {{"desk.history.merge", openas::Effect::reversible, false}, "Merge a branch into the main line", {}, "json", control::Cost::instant, "desk.history.revert", false, false, false},
            {{"desk.shred", openas::Effect::irreversible, false}, "Shred the notes", {}, "json", control::Cost::instant, "none", false, false, false},
            {{"desk.mail", openas::Effect::external, false}, "Mail the notes", {}, "json", control::Cost::instant, "none", false, false, false},
        }};
        return all;
    }
    control::Guide guide() const noexcept override { return {"A desk.", {}}; }
    std::uint64_t state_hash() const override { return asked; }
    void operate(std::string_view, const agent::Request&, agent::Answer& answer) override {
        ++asked;
        answer.data("{}");
    }
    std::uint64_t asked = 0;
};

constexpr std::array<std::string_view, 5> asked{"desk.look", "desk.note", "desk.history.merge", "desk.shred", "desk.mail"};

// Each request's ending under a level: done, needs-answer (asked first) or refused.
std::vector<std::string> endings(control::Level level, std::shared_ptr<agent::Facts> facts) {
    const std::vector<std::string> merges{std::string(control::default_merges)};
    auto access = std::make_shared<control::Access>(control::policy_of(level, merges));
    const auto session = access->open_session();
    Desk desk;
    agent::SubjectSession conversation({&desk}, {.access = access, .session = session, .actor = {openas::Kind::agent, "helper", {}}, .facts = std::move(facts)});
    std::vector<std::string> out;
    for (const std::string_view op : asked) {
        std::string ended = "done";
        conversation.request(std::format(R"({{"op":"{}"}})", op), [&](std::string_view record) {
            auto parsed = mlibs::json::Document::parse(record, "record");
            if (parsed && parsed->root()["kind"].text() == "error") ended = parsed->root()["code"].text().value_or("?");
        });
        out.push_back(ended);
    }
    return out;
}

}  // namespace

static UTest cases{"agent.levels", [] {
    "the same requests under the four levels are decided differently, each decision with its basis"_test = [] {
        const std::vector<std::vector<std::string>> expected{
            {"done", "refused", "refused", "refused", "refused"},                 // observe: reading alone
            {"done", "done", "needs-answer", "refused", "refused"},               // propose: reversible, a merge asked first
            {"done", "done", "done", "needs-answer", "needs-answer"},             // edit: irreversible and external asked
            {"done", "done", "done", "done", "done"},                             // open: everything declared
        };
        for (const control::Level level : {control::Level::observe, control::Level::propose, control::Level::edit, control::Level::open}) {
            auto facts = std::make_shared<agent::Facts>();
            const auto got = endings(level, facts);
            expect(got == expected[static_cast<std::size_t>(level)]) << std::format("{}: {}", control::level_name(level), got);
            // Every change and every refusal is a fact, and each says why.
            for (const agent::Fact& fact : facts->read({.limit = 256}))
                expect(!fact.basis.empty()) << std::format("{} {} has its basis", control::level_name(level), fact.operation);
        }
        // What the basis says, where it matters.
        auto facts = std::make_shared<agent::Facts>();
        (void)endings(control::Level::propose, facts);
        const auto kept = facts->read({.limit = 256});
        const auto merge = std::ranges::find(kept, std::string("desk.history.merge"), &agent::Fact::operation);
        expect(merge != kept.end() && merge->basis.contains("user layer") && merge->basis.contains("desk.history.merge")) << (merge != kept.end() ? merge->basis : "none");
        const auto shred = std::ranges::find(kept, std::string("desk.shred"), &agent::Fact::operation);
        expect(shred != kept.end() && shred->basis.contains("beyond the cap reversible")) << (shred != kept.end() ? shred->basis : "none");
        auto edit = std::make_shared<agent::Facts>();
        (void)endings(control::Level::edit, edit);
        const auto mailed = edit->read({.limit = 256});
        const auto mail = std::ranges::find(mailed, std::string("desk.mail"), &agent::Fact::operation);
        expect(mail != mailed.end() && mail->basis.contains("asks a person first") && mail->basis.contains("dual-user")) << (mail != mailed.end() ? mail->basis : "none");
        // A fact kept in a file keeps its basis.
        const agent::Fact first = kept.front();
        auto line = mlibs::json::Document::parse(agent::json_of(first), "fact");
        expect(line.has_value() && line->root()["basis"].text() == first.basis);
    };

    "log keeps an actor's facts alone, and reading another's is itself on record"_test = [] {
        auto facts = std::make_shared<agent::Facts>();
        Desk desk;
        agent::SubjectSession ada({&desk}, {.actor = {openas::Kind::agent, "ada", {}}, .facts = facts});
        agent::SubjectSession bo({&desk}, {.actor = {openas::Kind::agent, "bo", {}}, .facts = facts});
        ada.request(R"({"op":"desk.note"})", [](std::string_view) {});
        bo.request(R"({"op":"desk.note"})", [](std::string_view) {});
        std::string answered;
        bo.request(R"({"op":"log","actor":"agent:ada"})", [&](std::string_view record) {
            if (record.contains("\"kind\":\"data\"")) answered = record;
        });
        expect(answered.contains("\"name\":\"ada\"") && !answered.contains("\"name\":\"bo\"")) << answered;
        const auto kept = facts->read({.limit = 256, .actor = "agent:bo"});
        expect(!kept.empty() && kept.back().operation == "log" && kept.back().text.contains("read 1 facts of others")) << (kept.empty() ? "none" : kept.back().text);
        // Its own alone: nothing new on record.
        const auto before = facts->last();
        ada.request(R"({"op":"log","actor":"agent:ada"})", [](std::string_view) {});
        expect(facts->last() == before);
    };
}};
