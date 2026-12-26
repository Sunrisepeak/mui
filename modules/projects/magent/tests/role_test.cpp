// A role (role@1; the plan 2026-12-21's MK8): read and written the same bytes, refused with its words; loaded into a
// session, it asks its subjects alone, works at its level at most, answers `role`, and reads its review duties —
// others' changes in the subjects it reviews that no person has looked at.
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

// A board and a ledger: each with a note written (reversible, told by address).
class Book final : public agent::Subject {
public:
    explicit Book(std::string name) : name_(std::move(name)), note_(name_ + ".note") {}
    std::string_view name() const noexcept override { return name_; }
    std::string_view interface_name() const noexcept override { return "example.book@1"; }
    agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override {
        entries_ = {{{note_, openas::Effect::reversible, false}, "Write a note", {}, "json", control::Cost::instant, "the note before", false, false, false}};
        return entries_;
    }
    control::Guide guide() const noexcept override { return {"A book.", {}}; }
    std::uint64_t state_hash() const override { return std::hash<std::string>{}(text) | 1; }
    void operate(std::string_view, const agent::Request& request, agent::Answer& answer) override {
        text = std::string(request["text"].text().value_or(""));
        answer.changed("note", "text", "set", agent::json_text(text));
        answer.data("{}");
    }
    std::string text;

private:
    std::string name_, note_;
    mutable std::vector<control::CatalogEntry> entries_;
};

struct Said {
    std::string data, code, text;
};
Said said(agent::SubjectSession& session, std::string_view line) {
    Said out;
    session.request(line, [&](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        if (parsed->root()["kind"].text() == "data" && out.data.empty()) out.data = parsed->root()["data"].dump();
        if (parsed->root()["kind"].text() == "error") out.code = parsed->root()["code"].text().value_or(""), out.text = parsed->root()["text"].text().value_or("");
    });
    return out;
}

constexpr std::string_view reviewer = R"({"$format":"role@1","role":{"name":"reviewer","doc":"Looks at what agents changed on the board","level":"observe","subjects":["board"],"reviews":["board"]}})";

}  // namespace

UTest cases{"agent.role", [] {
    "role@1: read, written the same bytes; what is wrong refused with its words"_test = [] {
        const auto read = agent::read_role(reviewer);
        expect(fatal(read.has_value())) << (read ? "" : read.error());
        expect(read->name == "reviewer" && read->level == control::Level::observe && read->subjects == std::vector<std::string>{"board"} && read->works_with("board") &&
               !read->works_with("ledger") && read->reviews_in("board"));
        expect(agent::write_role(*read) == reviewer) << agent::write_role(*read);
        const auto wrong = agent::read_role(R"({"$format":"role@1","role":{"name":"x","level":"boss"}})");
        expect(!wrong && wrong.error().starts_with("/role/level: one of")) << (wrong ? "read" : wrong.error());
        expect(!agent::read_role(R"({"$format":"role@1","role":{"name":"x","powers":[]}})")) << "no such field";
        agent::Role prefix{.name = "designer", .subjects = {"design*"}};
        expect(prefix.works_with("design.world") && !prefix.works_with("ledger"));
    };

    "a session with a role: its subjects alone, its level at most, `role` answered, its review duties read"_test = [] {
        Book board("board"), ledger("ledger");
        auto changes = std::make_shared<agent::Changes>();
        auto role = std::make_shared<const agent::Role>(*agent::read_role(reviewer));
        agent::SubjectSession helper({&board, &ledger}, {.actor = {openas::Kind::agent, "helper", {}}, .changes = changes});
        agent::SubjectSession looker({&board, &ledger}, {.actor = {openas::Kind::agent, "looker", {}}, .changes = changes, .role = role});
        agent::SubjectSession ana({&board, &ledger}, {.actor = {openas::Kind::person, "ana", {}}, .changes = changes});
        expect(said(looker, R"({"op":"role"})").data.contains(R"("name":"reviewer")"));
        expect(said(helper, R"({"op":"role"})").data == R"({"role":null})");
        const Said elsewhere = said(looker, R"({"op":"ledger.note","text":"x"})");
        expect(elsewhere.code == "refused" && elsewhere.text.contains("not the role `reviewer`'s to ask")) << elsewhere.text;
        const Said written = said(looker, R"({"op":"board.note","text":"x"})");
        expect(written.code == "refused" && written.text.contains("the role `reviewer`'s level observe")) << "observe: reading alone — " << written.text;
        // Its duties: the helper's changes on the board, until a person looks at them; not the ledger's.
        (void)said(helper, R"({"op":"board.note","text":"one"})");
        (void)said(helper, R"({"op":"ledger.note","text":"two"})");
        auto duties = mlibs::json::Document::parse(said(looker, R"({"op":"changes","duties":true})").data, "duties");
        expect(fatal(duties.has_value()));
        expect(duties->root()["changes"].size() == 1u && duties->root()["changes"][0]["subject"].text() == "board") << duties->root().dump();
        (void)said(ana, R"({"op":"review","subject":"board"})");
        auto after = mlibs::json::Document::parse(said(looker, R"({"op":"changes","duties":true})").data, "after");
        expect(after && after->root()["changes"].size() == 0u) << "looked at: no longer a duty";
        expect(said(helper, R"({"op":"changes","duties":true})").code == "invalid-argument") << "no role, no duties";
    };
}};
