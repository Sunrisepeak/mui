// meng.agent:acts (D-434): every request a participant makes is one act — its kind read off what came of it and what
// it changed —, told before it runs and again as it ends; `acts` answers the book, a person's by the rule their place
// is read by; nothing is made where nobody is told.
import std;
import mcpplibs.mtest;
import mlibs.json;
import openas;
import meng.agent;
import meng.agent.control;
import meng.agent.documents;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace control = meng::agent::control;
namespace documents = meng::agent::documents;
using mlibs::json::Document;
using mlibs::json::Node;
using agent::ActKind;

namespace {

std::filesystem::path fresh(std::string_view name) {
    const auto directory = std::filesystem::temp_directory_path() / "agent-acts" / name;
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    return directory;
}
void write(const std::filesystem::path& path, std::string_view text) { std::ofstream(path, std::ios::binary) << text; }

// Trees of named items: `<file>/<name>/<name>…`.
std::expected<documents::Located, std::string> locate(const Node& root, const std::string& stem, std::span<const std::string> inside) {
    std::string pointer;
    Node here = root;
    for (const std::string& name : inside) {
        const auto items = here["items"].items();
        const auto found = std::ranges::find_if(items, [&](const Node& item) { return item["name"].text() == name; });
        if (found == items.end()) return std::unexpected(std::format("`{}` has no item `{}`", stem, name));
        pointer += std::format("/items/{}", found - items.begin());
        here = *found;
    }
    return documents::Located{.pointer = pointer, .inside = pointer + "/items"};
}

documents::Files trees(const std::filesystem::path& directory) {
    return {.name = "tree", .suffix = ".tree.xdef.json", .directory = directory, .locate = locate,
            .refused = [](std::string_view text, std::string_view file) -> std::optional<std::string> {
                const auto document = Document::parse(text, std::string(file));
                return document ? std::nullopt : std::optional(document.error().text());
            }};
}

constexpr std::array<control::Parameter, 6> any{{{"file", "string", "", true}, {"pointer", "string", "", true}, {"node", "string", "", true},
                                                  {"property", "string", "", true}, {"value", "any", "", true}, {"index", "integer", "", true}}};
constexpr control::CatalogEntry op(std::string_view name, openas::Effect effect) {
    return {{name, effect, false}, name, any, "json", control::Cost::instant, "", false, false, false};
}
constexpr std::array<control::CatalogEntry, 8> tree_operations{{
    op("tree.set", openas::Effect::reversible), op("tree.insert", openas::Effect::reversible), op("tree.remove", openas::Effect::reversible),
    op("tree.move", openas::Effect::reversible), op("tree.read", openas::Effect::read), op("tree.run", openas::Effect::reversible),
    op("tree.later", openas::Effect::reversible), op("tree.wipe", openas::Effect::irreversible)}};

// Documents as a subject, with what an act is read off besides: a text property, a run and an answer that comes later.
class Trees final : public documents::Designed {
public:
    explicit Trees(const std::filesystem::path& directory)
        : documents::Designed({.name = "tree", .interface_name = "example.tree@1", .capabilities = {.observation = true, .control = true}, .operations = tree_operations}, trees(directory)) {}
    [[nodiscard]] agent::Facets facets() const noexcept override { return {.sources = true, .properties = true}; }
    [[nodiscard]] std::expected<std::vector<agent::DesignProperty>, std::string> properties(std::string_view) override {
        return std::vector<agent::DesignProperty>{{.name = "note", .type = agent::ValueType::text}, {.name = "size", .type = agent::ValueType::number}};
    }
    void operate(std::string_view operation, const agent::Request& request, agent::Answer& answer) override {
        if (operation == "tree.later") return void(waiting.push_back(answer.later()));
        if (operation == "tree.read" || operation == "tree.run" || operation == "tree.wipe") {
            answer.data("{}");
            return answer.result();
        }
        files_.change(operation, request, answer);
    }
    std::vector<agent::Answer> waiting;
};

// What a book told, as it was told.
struct Followed {
    std::vector<agent::Act> begun, ended;
    std::shared_ptr<void> held;
    explicit Followed(agent::Acts& book) : held(book.on_act([this](const agent::Act& act) { (act.ended < 0 ? begun : ended).push_back(act); })) {}
};

std::string ask(agent::Session& session, std::string_view line) {
    std::string out;
    session.request(line, [&](std::string_view record) { out += record, out += '\n'; });
    return out;
}
openas::Actor agent_named(std::string name) { return {openas::Kind::agent, std::move(name), {}}; }

constexpr std::string_view tree = R"json({"items":[{"name":"a","note":"first","size":1,"items":[{"name":"a1"}]},{"name":"b","size":2}]})json";

}  // namespace

static UTest cases{"meng.agent.acts", [] {
    "each kind once, told before it runs and as it ends"_test = [] {
        const auto directory = fresh("kinds");
        write(directory / "one.tree.xdef.json", tree);
        Trees subject(directory);
        auto book = std::make_shared<agent::Acts>();
        Followed told(*book);
        auto claims = std::make_shared<agent::Claims>();
        auto presence = std::make_shared<agent::Presence>();
        auto changes = std::make_shared<agent::Changes>();
        double now = 0;
        agent::SubjectSession ada({&subject}, {.access = std::make_shared<control::Access>(control::Policy{}), .actor = agent_named("ada"), .changes = changes, .claims = claims,
                                               .clock = [&] { return now; }, .presence = presence, .acts = book});
        const auto one = [&](std::string_view line, ActKind kind) -> agent::Act {
            const std::size_t ended = told.ended.size();
            now += 1;
            ask(ada, line);
            expect(fatal(eq(told.ended.size(), ended + 1))) << line;
            const agent::Act act = told.ended.back();
            expect(eq(agent::act_kind_name(act.kind), agent::act_kind_name(kind))) << line << act.code << act.text;
            expect(act.number == told.begun.back().number && act.ended >= act.at && act.actor == "agent:ada") << line;
            return act;
        };
        const auto read = one(R"({"op":"tree.read","node":"one/a"})", ActKind::look);
        expect(read.targets == std::vector<agent::Target>{{"tree", "one/a"}} && read.fact == 0u);
        expect(fatal(eq(presence->all().size(), std::size_t{1}))) << "who acts is here, before anything says where";
        expect(presence->all().front().actor == "agent:ada");
        const auto pointed = one(R"({"op":"point","subject":"tree","at":"one/b","place":[2,3],"time":1.5,"intent":"this one"})", ActKind::point);
        expect(pointed.place.count == 2 && pointed.place.at[1] == 3 && pointed.time == 1.5 && pointed.intent == "this one");
        const auto selected = one(R"({"op":"select","subject":"tree","at":["one/a","one/b"]})", ActKind::select);
        expect(eq(selected.targets.size(), std::size_t{2}));
        one(R"({"op":"claim","subject":"tree","at":"one/b","intent":"working"})", ActKind::hold);
        const auto set = one(R"({"op":"tree.set","node":"one/a","property":"size","value":4})", ActKind::set);
        expect(set.property == "size" && set.before == "1" && set.after == "4") << set.before << set.after;
        expect(set.fact > 0u && set.batch > 0u && set.targets == std::vector<agent::Target>{{"tree", "one/a"}});
        const auto typed = one(R"({"op":"tree.set","node":"one/a","property":"note","value":"second"})", ActKind::type);
        expect(typed.before == R"("first")" && typed.after == R"("second")") << typed.before << typed.after;
        one(R"({"op":"tree.insert","node":"one/a","value":{"name":"a2"}})", ActKind::insert);
        one(R"({"op":"tree.move","node":"one/a/a2","index":0,"into":"one/b"})", ActKind::move);
        one(R"({"op":"tree.remove","node":"one/a/a1"})", ActKind::remove);
        one(R"({"op":"tree.run"})", ActKind::run);
        const auto undone = one(R"({"op":"undo"})", ActKind::undo);
        const auto again = one(R"({"op":"redo"})", ActKind::remove);
        const auto places = [](const agent::Act& act) {
            std::string out;
            for (const agent::Target& target : act.targets) out += std::format("{} {};", target.subject, target.at);
            return out;
        };
        expect(!again.targets.empty() && eq(places(again), places(undone))) << "done again where it was taken back, and as what it was";
        one(R"({"op":"undo"})", ActKind::undo);
        const agent::Act* const reverses = book->of_batch(undone.undoes);
        expect(fatal(reverses != nullptr));
        expect(reverses->kind == ActKind::remove && !undone.targets.empty());
        one(R"({"op":"annotate","subject":"tree","at":"one/b","text":"too small"})", ActKind::say);
        const auto asked = one(R"({"op":"tree.wipe","node":"one/b"})", ActKind::ask);
        expect(asked.code == openas::error_code::needs_answer && !asked.text.empty());
        const auto refused = one(R"({"op":"tree.set","node":"one/nowhere","property":"size","value":1})", ActKind::refuse);
        expect(!refused.code.empty() && !refused.text.empty());

        // What only asks who is here, or what happened, is no act.
        const std::size_t ended = told.ended.size();
        for (const std::string_view line : {R"({"op":"subjects"})", R"({"op":"help"})", R"({"op":"describe","subject":"tree"})", R"({"op":"find","q":"set"})", R"({"op":"log"})",
                                            R"({"op":"changes"})", R"({"op":"presence"})", R"({"op":"acts"})"})
            ask(ada, line);
        expect(eq(told.ended.size(), ended));

        // Nor is what a person's window reads to show it, answered or refused; what they do is.
        agent::SubjectSession ana({&subject}, {.actor = {openas::Kind::person, "ana", {}}, .changes = changes, .claims = claims, .clock = [&] { return now; }, .presence = presence, .acts = book});
        for (const std::string_view line : {R"({"op":"tree","subject":"tree"})", R"({"op":"props","subject":"tree","at":"one/a"})", R"({"op":"props","subject":"tree","at":"one/nowhere"})",
                                            R"({"op":"tree.read","node":"one/a"})", R"({"op":"time","subject":"tree","at":"one/a"})"})
            ask(ana, line);
        expect(eq(told.ended.size(), ended)) << agent::json_of(told.ended.back());
        ask(ana, R"({"op":"select","subject":"tree","at":["one/b"]})");
        expect(told.ended.size() == ended + 1 && told.ended.back().actor == "person:ana");
    };
    "an answer that comes later is a run until it ends"_test = [] {
        const auto directory = fresh("later");
        write(directory / "one.tree.xdef.json", tree);
        Trees subject(directory);
        auto book = std::make_shared<agent::Acts>();
        Followed told(*book);
        double now = 1;
        agent::SubjectSession ada({&subject}, {.actor = agent_named("ada"), .clock = [&] { return now; }, .acts = book});
        ask(ada, R"({"op":"tree.later","node":"one/a"})");
        expect(fatal(eq(told.begun.size(), std::size_t{1}) && told.ended.empty()));
        expect(told.begun[0].kind == ActKind::run && told.begun[0].ended < 0 && book->read(0).empty());
        // Another meanwhile ends first; the book keeps them in the order they were asked.
        now = 2;
        ask(ada, R"({"op":"tree.run","node":"one/b"})");
        now = 5;
        subject.waiting.at(0).result();
        expect(fatal(eq(told.ended.size(), std::size_t{2})));
        expect(told.ended[1].number == told.begun[0].number && told.ended[1].at == 1 && told.ended[1].ended == 5);
        const auto kept = book->read(0);
        expect(eq(kept.size(), std::size_t{2}) && kept[0].number < kept[1].number);
    };

    "a batch over several places is committed as one act"_test = [] {
        const auto directory = fresh("batch");
        write(directory / "one.tree.xdef.json", tree);
        Trees subject(directory);
        auto book = std::make_shared<agent::Acts>();
        Followed told(*book);
        agent::SubjectSession ada({&subject}, {.actor = agent_named("ada"), .acts = book});
        ask(ada, R"({"op":"begin"})");
        ask(ada, R"({"op":"tree.set","node":"one/a","property":"size","value":7})");
        ask(ada, R"({"op":"tree.set","node":"one/b","property":"size","value":8})");
        ask(ada, R"({"op":"commit"})");
        const agent::Act commit = told.ended.back();
        expect(commit.operation == "commit" && commit.kind == ActKind::set && commit.batch > 0u) << agent::json_of(commit);
        expect(commit.targets == std::vector<agent::Target>{{"tree", "one/a"}, {"tree", "one/b"}}) << agent::json_of(commit);
        ask(ada, R"({"op":"undo"})");
        const agent::Act undone = told.ended.back();
        expect(undone.kind == ActKind::undo && undone.undoes == commit.batch) << agent::json_of(undone);
        expect(undone.targets.size() == 2u && book->of_batch(undone.undoes)->number == commit.number);
        // The requests the undo sent were no acts of their own: `begin`, the two writes, `commit` and the undo.
        expect(eq(told.ended.size(), std::size_t{5}));
    };

    "eight sessions at a hundred acts a second lose none"_test = [] {
        const auto directory = fresh("eight");
        write(directory / "one.tree.xdef.json", tree);
        Trees subject(directory);
        auto book = std::make_shared<agent::Acts>();
        Followed told(*book);
        auto changes = std::make_shared<agent::Changes>();
        double now = 0;
        std::vector<std::unique_ptr<agent::SubjectSession>> sessions;
        for (int index = 0; index < 8; ++index)
            sessions.push_back(std::make_unique<agent::SubjectSession>(std::vector<agent::Subject*>{&subject},
                agent::SessionOptions{.actor = agent_named(std::format("a{}", index)), .changes = changes, .clock = [&] { return now; }, .acts = book}));
        std::uint64_t seen = 0, read = 0;
        for (int step = 0; step < 200; ++step) {
            now = step * 0.01;
            for (auto& session : sessions) ask(*session, R"({"op":"tree.run","node":"one/a"})");
            // A reader that goes on from its last every tenth of a second.
            if (step % 10 == 9)
                for (const agent::Act& act : book->read(seen)) seen = act.number, ++read;
        }
        expect(eq(told.begun.size(), std::size_t{1600}) && eq(told.ended.size(), std::size_t{1600}));
        expect(eq(read, std::uint64_t{1600}) && eq(book->last(), std::uint64_t{1600}));
    };

    "where nobody is told, no act is made"_test = [] {
        const auto directory = fresh("nobody");
        write(directory / "one.tree.xdef.json", tree);
        Trees subject(directory);
        auto book = std::make_shared<agent::Acts>();
        agent::SubjectSession ada({&subject}, {.actor = agent_named("ada"), .acts = book});
        ask(ada, R"({"op":"tree.set","node":"one/a","property":"size","value":4})");
        ask(ada, R"({"op":"point","subject":"tree","at":"one/b"})");
        expect(eq(book->last(), std::uint64_t{0}));
        // Asked for once, the session follows from then on.
        expect(ask(ada, R"({"op":"acts"})").contains(R"("acts":[])"));
        ask(ada, R"({"op":"tree.run","node":"one/a"})");
        expect(ask(ada, R"({"op":"acts"})").contains(R"("operation":"tree.run")"));
        // A session with a book of its own answers from the start.
        agent::SubjectSession own({&subject}, {.actor = agent_named("bo")});
        ask(own, R"({"op":"tree.run","node":"one/a"})");
        expect(ask(own, R"({"op":"acts"})").contains(R"("by":"agent:bo")"));
    };

    "`acts` answers the book; a person's once they agree"_test = [] {
        const auto directory = fresh("read");
        write(directory / "one.tree.xdef.json", tree);
        Trees subject(directory);
        auto book = std::make_shared<agent::Acts>();
        Followed told(*book);
        agent::SubjectSession ana({&subject}, {.actor = {openas::Kind::person, "ana", {}}, .acts = book});
        agent::SubjectSession ada({&subject}, {.actor = agent_named("ada"), .acts = book});
        ask(ana, R"({"op":"point","subject":"tree","at":"one/a"})");
        ask(ada, R"({"op":"tree.run","node":"one/b"})");
        const std::string mine = ask(ada, R"({"op":"acts"})");
        expect(mine.contains("agent:ada") && !mine.contains("person:ana") && mine.contains(R"("withheld":1)")) << mine;
        expect(ask(ada, R"({"op":"acts","of":"person:ana"})").contains("needs-answer"));
        expect(ask(ada, R"({"op":"acts","of":"person:ana","answer":"yes"})").contains("person:ana"));
        const std::string since = ask(ana, std::format(R"({{"op":"acts","since":{},"limit":1}})", told.ended.front().number));
        expect(since.contains("agent:ada") && !since.contains("person:ana")) << since;
    };

    "what a program reads to show it is nobody's doing when it finds nothing; what a person asks, and any write, is on record"_test = [] {
        const auto directory = fresh("looks");
        write(directory / "one.tree.xdef.json", tree);
        Trees subject(directory);
        auto book = std::make_shared<agent::Acts>();
        auto facts = std::make_shared<agent::Facts>();
        Followed told(*book);
        agent::SubjectSession window({&subject}, {.actor = {openas::Kind::person, "ana", {}}, .facts = facts, .acts = book});
        const auto look = [&](std::string_view line) {
            std::string out;
            window.look(line, [&](std::string_view record) { out += record, out += '\n'; });
            return out;
        };
        // An operation nobody has, a facet the subject lacks, a subject that is not here, a place that is not there.
        for (const std::string_view line : {R"({"op":"elsewhere.who"})", R"({"op":"time","subject":"tree","at":"one"})", R"({"op":"tree","subject":"none"})", R"({"op":"props","subject":"none","at":"x"})"})
            expect(look(line).contains(R"("kind":"error")")) << line;
        expect(told.ended.empty() && facts->last() == 0) << told.ended.size() << " acts, " << facts->last() << " facts";
        // The same asked for themselves.
        expect(ask(window, R"({"op":"elsewhere.who"})").contains(R"("kind":"error")"));
        expect(told.ended.size() == 1 && told.ended.back().kind == ActKind::refuse && facts->last() == 1);
        // A write is on record however it is asked, refused or done.
        expect(look(R"({"op":"tree.set","node":"one/none","property":"size","value":1})").contains(R"("kind":"error")"));
        expect(look(R"({"op":"tree.set","node":"one/a","property":"size","value":3})").contains(R"("exitCode":0)"));
        expect(told.ended.size() == 3 && facts->last() == 3) << told.ended.size() << " acts, " << facts->last() << " facts";
    };
}};
