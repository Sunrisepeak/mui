// The designer (Live Design, D-149, D-151) over a player in development mode:
// design edits run at once and written back, where a node was built and back,
// structured edits, the history and its merges, previews and variants in
// stand-ins, the timeline, a person's demonstration kept as a test.
import std;
import omui.core;
import omui.view;
import omui.abi;
import omui.player;
import mstudio.designer;
import omui.semantic;
import omui.agent;
import omui.ui.base;
import omui.host.headless;
import omui.film;
import mlibs.image;
import hanim.timeline;
import omui.generate;
import omui.entry.player;
import meng.agent;
import mlibs.testing;
import mcpplibs.mtest;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace mcpplibs::mtest;
using namespace omui;

namespace {

void write(const std::filesystem::path& p, std::string_view text) {
    std::filesystem::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary | std::ios::trunc) << text;
    // A modification time no file system can confuse with the last one.
    static int bump = 0;
    std::filesystem::last_write_time(p, std::filesystem::file_time_type::clock::now() + std::chrono::seconds(++bump));
}

// A language for the test: a "script" is a view document, mounted at "side"
// through the C ABI, as a binding's mount would.
class Stub final : public player::Engine {
public:
    explicit Stub(abi::OmuiRuntime rt) : rt_(rt) {}
    std::future<player::Status> run(std::string code, std::string) override { return mount(code); }
    std::future<player::Status> reload(std::string code, std::string) override { return mount(code); }
    player::Status reload_now(std::string code, std::string) override { return mount(code).get(); }
    [[nodiscard]] bool idle() const override { return true; }

private:
    std::future<player::Status> mount(const std::string& code) {
        std::promise<player::Status> p;
        if (abi::omuiMount(rt_, {"side", 4}, {code.data(), code.size()}) != abi::OMUI_SUCCESS) p.set_value(std::unexpected(std::string("refused")));
        else p.set_value({});
        return p.get_future();
    }
    abi::OmuiRuntime rt_;
};

// A language whose script imports one module by path (logic/part.stub): it
// says so, and each run mounts that module's text (its edit, or the file's).
struct ModuleLog {
    std::vector<std::string> changes;  // module_changed: "<file>=<text or (file)>"
    int                      runs = 0;
    std::string              script;  // the script's code as it last ran
};

class ModuleStub final : public player::Engine {
public:
    ModuleStub(abi::OmuiRuntime rt, std::filesystem::path part, ModuleLog& log) : rt_(rt), part_(std::move(part)), log_(log) {}
    std::future<player::Status> run(std::string code, std::string) override { return ready(mount(std::move(code))); }
    std::future<player::Status> reload(std::string code, std::string) override { return ready(mount(std::move(code))); }
    player::Status reload_now(std::string code, std::string) override { return mount(std::move(code)); }
    [[nodiscard]] bool idle() const override { return true; }
    void module_changed(const std::filesystem::path& file, std::optional<std::string> text) override {
        log_.changes.push_back(std::format("{}={}", file.filename().generic_string(), text ? *text : std::string("(file)")));
        edit_ = std::move(text);
    }
    [[nodiscard]] std::vector<std::filesystem::path> modules() const override { return {part_}; }

private:
    static std::future<player::Status> ready(player::Status s) {
        std::promise<player::Status> p;
        p.set_value(std::move(s));
        return p.get_future();
    }
    player::Status mount(std::string script) {
        ++log_.runs;
        log_.script = std::move(script);
        std::ifstream in(part_, std::ios::binary);
        const std::string code = edit_ ? *edit_ : std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        if (abi::omuiMount(rt_, {"side", 4}, {code.data(), code.size()}) != abi::OMUI_SUCCESS) return std::unexpected(std::string("refused"));
        return {};
    }
    abi::OmuiRuntime             rt_;
    std::filesystem::path        part_;
    ModuleLog&                   log_;
    std::optional<std::string>   edit_;
};

player::Language stub() {
    return {"stub", {".stub"}, [](abi::OmuiRuntime rt) -> std::unique_ptr<player::Engine> { return std::make_unique<Stub>(rt); }, {}};
}

// A twin as the entry makes one, over the test's language: the application
// again, headless, its time stepped by the caller.
class StubTwin final : public player::Twin {
public:
    StubTwin(const player::Manifest& manifest, bool design)
        : host_(HeadlessOptions{.level = HeadlessLevel::pixels, .size = {320, 240}}), shown_(host_.runtime(), manifest, {stub()}, {.design = design}) {
        (void)shown_.start();
        host_.settle();
    }
    player::Player& player() override { return shown_; }
    Runtime& runtime() override { return host_.runtime(); }
    seconds time() override { return host_.runtime().now(); }
    void step(std::optional<seconds> at) override { (void)host_.step({}, at); }
    void settle() override { host_.settle(); }
    void wait_scripts() override {}  // its language runs on the caller's thread: nothing to wait for
    std::expected<std::vector<std::uint8_t>, omui::ViewFailure> png() override { return host_.png(); }
    const mrender::raster::Surface& pixels() override { return host_.pixels(); }
    std::expected<const mrender::raster::Surface*, omui::ViewFailure> framed(Rect frame, std::string_view fixed) override {
        cameras.push_back(frame);
        return host_.framed(frame, fixed);
    }
    static inline std::vector<Rect> cameras;  // every camera a film asked of a twin, in order

private:
    Headless       host_;
    player::Player shown_;
};

player::TwinFn stub_twins(const player::Manifest& manifest, int* made = nullptr) {
    return [manifest, made](bool design) -> std::expected<std::unique_ptr<player::Twin>, std::string> {
        if (made) ++*made;
        return std::make_unique<StubTwin>(manifest, design);
    };
}

constexpr std::string_view counter = R"j({"omui": "0.1", "view": {"signals": {"count": {"type": "int"}},
  "root": {"type": "column", "children": [
    {"type": "tally_tag", "id": "badge", "props": {"label": "clicks"}},
    {"type": "text", "id": "n", "props": {"text": {"expr": "format('{} clicks', count)"}}},
    {"type": "button", "id": "inc", "props": {"text": "+1"}, "on": {"activated": [{"set": "count", "expr": "count + 1"}]}}]}}})j";

constexpr std::string_view badge_doc = R"j({"omui": "0.1", "component": {"name": "tally_tag",
  "interface": {"props": {"label": {"type": "string"}}},
  "root": {"type": "text", "id": "t", "props": {"text": {"expr": "upper(label)"}}}}})j";

std::string file_text(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// The hash of the first source a design.sources answer lists.
std::string hash_of_first(const Envelope& answer) {
    const Value* scripts = answer.data_value() ? answer.data_value()->get("scripts") : nullptr;
    return scripts && scripts->list() && !scripts->list()->empty() ? std::string(scripts->list()->front().get("hash")->as_string()) : std::string();
}

std::string name_of(Headless& h, std::string_view id) {
    auto n = h.tree().node(id);
    return n ? n->name : std::string("<none>");
}

// A page of three lines that are changed apart.
std::string plans_page(std::string_view title, std::string_view sub) {
    return std::format("{{\"omui\": \"0.1\", \"view\": {{\"root\": {{\"type\": \"column\", \"children\": [\n"
                       "  {{\"type\": \"text\", \"id\": \"title\", \"props\": {{\"text\": \"{}\"}}}},\n"
                       "  {{\"type\": \"text\", \"id\": \"kept\", \"props\": {{\"text\": \"as it was\"}}}},\n"
                       "  {{\"type\": \"text\", \"id\": \"sub\", \"props\": {{\"text\": \"{}\"}}}}]}}}}}}\n",
                       title, sub);
}

// Five lines, each saying `word` and its number.
std::string lines_page(std::string_view word, int lines = 5) {
    std::string children;
    for (int i = 1; i <= lines; ++i)
        children += std::format("{}\n  {{\"type\": \"text\", \"id\": \"l{}\", \"props\": {{\"text\": \"{} {}\"}}}}", i > 1 ? "," : "", i, word, i);
    return std::format("{{\"omui\": \"0.1\", \"view\": {{\"root\": {{\"type\": \"column\", \"children\": [{}]}}}}}}\n", children);
}

// A button that counts and what it counted; `news`: a line above them; `button` false: the button taken away.
std::string press_page(bool news, bool button = true) {
    return std::format(R"j({{"omui": "0.1", "view": {{"signals": {{"count": {{"type": "int"}}}}, "root": {{"type": "column", "children": [
  {}{}{{"type": "text", "id": "n", "props": {{"text": {{"expr": "format('{{}} clicks', count)"}}}}}}]}}}}}}
)j",
                       news ? R"j({"type": "text", "id": "news", "props": {"text": "news of the day"}}, )j" : "",
                       button ? R"j({"type": "button", "id": "inc", "props": {"text": "+1"}, "on": {"activated": [{"set": "count", "expr": "count + 1"}]}}, )j" : "");
}

// The application in development mode over its own sources, a window of 320 by 240 with no screen.
struct App {
    player::Manifest                 manifest;
    std::unique_ptr<Headless>        h;
    std::unique_ptr<player::Player>  p;

    App(std::string_view name, const std::string& page, Size size = {320, 240}) {
        const auto dir = scratch_dir(name);
        write(dir / "logic" / "side.stub", page);
        manifest.id = "org.omui.design-shown";
        manifest.base = dir;
        manifest.scripts = {{"stub", "logic/side.stub"}};
        h = std::make_unique<Headless>(HeadlessOptions{.size = size});
        p = std::make_unique<player::Player>(h->runtime(), manifest, std::vector<player::Language>{stub()},
                                             player::PlayerOptions{.design = true, .twin = stub_twins(manifest)});
        expect(p->start().has_value());
        h->settle();
    }
    Envelope verb(std::string_view name, Value args = Value(Value::Map{}), std::string_view agent = "ada") {
        Invocation call;
        call.args = std::move(args);
        call.actor = {"agent", std::string(agent), {}};
        return h->runtime().verbs().invoke(name, call);
    }
    Envelope whole(const std::string& text, std::string_view say = "") {
        return verb("design.edit", Value{}.set("path", "logic/side.stub").set("text", text).set("say", say));
    }
    void followed() { expect(verb("design.pace", Value{}.set("show", "steps")).exit_code().value_or(-1) == 0); }
    std::size_t waiting() { return h->runtime().unshown().places; }
    // The window's pixels across the node's rows.
    std::vector<std::uint8_t> band(Rect of) {
        const auto& picture = h->pixels();
        const auto row = static_cast<std::size_t>(picture.width()) * 4;
        const auto all = picture.bytes();
        const auto from = row * static_cast<std::size_t>(of.y), to = row * static_cast<std::size_t>(of.y + of.height);
        return {all.begin() + static_cast<std::ptrdiff_t>(from), all.begin() + static_cast<std::ptrdiff_t>(std::min(to, all.size()))};
    }
    static Point middle(Rect of) { return {of.x + of.width / 2, of.y + of.height / 2}; }
    // Where an agent is told a node is.
    std::string told(std::string_view id) {
        const auto node = h->tree().node(id);
        if (!node || !node->bounds) return "not placed";
        return std::format("{} {} {} {}", node->bounds->x, node->bounds->y, node->bounds->width, node->bounds->height);
    }
};

}  // namespace

static UTest cases{"designer", [] {
    register_base_components();

    "development mode: design.edit runs new text at once — its semantic changes, or its problems with nothing changed; discard and commit"_test = [] {
        const auto dir = scratch_dir("player-design");
        const std::string first = R"j({"omui": "0.1", "view": {"root": {"type": "text", "id": "hello", "props": {"text": "first"}}}})j";
        write(dir / "logic" / "side.stub", first);
        player::Manifest m;
        m.id = "org.omui.player-design";
        m.base = dir;
        m.scripts = {{"stub", "logic/side.stub"}};
        Headless h(HeadlessOptions{.size = {320, 240}});
        player::Player p(h.runtime(), m, {stub()}, {.design = true});
        auto started = p.start();
        expect(started.has_value()) << (started ? "" : started.error());
        h.settle();
        const auto invoke = [&](std::string_view verb, Value args = Value(Value::Map{})) {
            Invocation call;
            call.args = std::move(args);
            call.actor = {"agent", "designer", {}};
            return h.runtime().verbs().invoke(verb, call);
        };
        const auto data = [](const Envelope& answer) { return answer.data_value() ? *answer.data_value() : Value{}; };

        const auto sources = data(invoke("design.sources"));
        const Value* script = sources.get("scripts") && sources.get("scripts")->list() && !sources.get("scripts")->list()->empty()
                                  ? &sources.get("scripts")->list()->front()
                                  : nullptr;
        expect(script && script->get("path")->as_string() == "logic/side.stub" && script->get("text")->as_string() == first &&
               !script->get("edited")->as_bool())
            << sources.json();

        // An edit: run at once, its changes answered, the file untouched.
        std::string second = first;
        second.replace(second.find("first"), 5, "second");
        const auto edited = invoke("design.edit", Value{}.set("path", "logic/side.stub").set("text", second));
        expect(eq(edited.exit_code().value_or(-1), 0)) << edited.ndjson();
        const Value answer = data(edited);
        const Value* changes = answer.get("changes");
        expect(changes && changes->get("changed") && changes->get("changed")->list() && changes->get("changed")->list()->size() == 1) << edited.ndjson();
        expect(changes && changes->json().contains("\"before\":\"first\"") && changes->json().contains("\"after\":\"second\"")) << edited.ndjson();
        expect(answer.get("took_ms") && answer.get("took_ms")->as_double() >= 0);
        expect(eq(name_of(h, "side"), std::string("second")));
        // One stretch of it, without the rest said again: the lines it changed named; a stretch that is not there refused.
        const auto stretch = invoke("design.edit", Value{}.set("path", "logic/side.stub").set("find", "second").set("put", "third"));
        expect(eq(stretch.exit_code().value_or(-1), 0)) << stretch.ndjson();
        expect(data(stretch).get("source") && data(stretch).get("source")->get("line") && eq(name_of(h, "side"), std::string("third"))) << stretch.ndjson();
        const auto absent = invoke("design.edit", Value{}.set("path", "logic/side.stub").set("find", "fourth").set("put", "x"));
        expect(absent.exit_code().value_or(0) != 0 && absent.ndjson().contains("not in it") && eq(name_of(h, "side"), std::string("third"))) << absent.ndjson();
        expect(eq(invoke("design.edit", Value{}.set("path", "logic/side.stub").set("find", "third").set("put", "second")).exit_code().value_or(-1), 0));
        expect(eq(file_text(dir / "logic" / "side.stub"), first)) << "an edit stays in the session until committed";
        // The agent's edit is said beside what it changed (its presence shows it).
        const auto notes = h.runtime().agent_notes();
        expect(!notes.empty() && notes.back().actor == "agent:designer" && notes.back().text.starts_with("logic/side.stub: 1 change — changed ") &&
               !notes.back().node.empty())
            << (notes.empty() ? std::string("no note") : notes.back().text);

        // A text that does not run: refused with its problem, nothing changed.
        const auto refused = invoke("design.edit", Value{}.set("path", "logic/side.stub").set("text", "{\"omui\": \"0.1\", \"view\": {\"root\": {\"type\": \"colum\"}}}"));
        expect(refused.exit_code().value_or(0) != 0) << refused.ndjson();
        h.settle();
        expect(eq(name_of(h, "side"), std::string("second"))) << "what ran before runs";
        expect(invoke("design.edit", Value{}.set("path", "logic/nothing.stub").set("text", first)).exit_code().value_or(0) != 0);

        // What the person expects, checked as facts against the tree as it is.
        expect(eq(invoke("design.expect", Value{}.set("say", "the side panel says second").set("query", Value{}.set("id", "side").set("name", "second")))
                      .exit_code()
                      .value_or(-1),
                  0));
        (void)invoke("design.expect", Value{}.set("say", "a help link is there").set("query", Value{}.set("id", "side/help")));
        const auto checked = invoke("design.check");
        const Value facts = data(checked);
        expect(facts.get("held") && facts.get("held")->as_int() == 1 && facts.get("of")->as_int() == 2) << checked.ndjson();
        expect(checked.ndjson().contains("\"why\":\"no node side/help\"")) << checked.ndjson();
        // Discard: the file's text runs again; the dropped edit answered.
        const auto discarded = invoke("design.discard");
        expect(eq(discarded.exit_code().value_or(-1), 0) && discarded.ndjson().contains("second")) << discarded.ndjson();
        expect(eq(name_of(h, "side"), std::string("first")));

        // Commit: the edit written to the file, the text before answered; the watcher does not run it again.
        (void)invoke("design.edit", Value{}.set("path", "logic/side.stub").set("text", second));
        const auto committed = invoke("design.commit");
        expect(eq(committed.exit_code().value_or(-1), 0) && committed.ndjson().contains("\"before\"")) << committed.ndjson();
        expect(eq(file_text(dir / "logic" / "side.stub"), second));
        expect(p.poll().empty()) << "committed text is not run twice";
        expect(eq(name_of(h, "side"), std::string("second")));
    };

    "no one's work is written over in silence: a whole text made from one that is another by now is merged by lines, or refused and nothing changed (LD6, D-473)"_test = [] {
        const auto dir = scratch_dir("design-from");
        const auto page = plans_page;
        const std::string first = page("Plans", "monthly");
        write(dir / "logic" / "side.stub", first);
        player::Manifest m;
        m.id = "org.omui.design-from";
        m.base = dir;
        m.scripts = {{"stub", "logic/side.stub"}};
        Headless h(HeadlessOptions{.size = {320, 240}});
        player::Player p(h.runtime(), m, {stub()}, {.design = true});
        expect(p.start().has_value());
        h.settle();
        const auto as = [&](std::string_view agent, std::string_view verb, Value args = Value(Value::Map{})) {
            Invocation call;
            call.args = std::move(args);
            call.actor = {"agent", std::string(agent), {}};
            return h.runtime().verbs().invoke(verb, call);
        };
        const auto running = [&] { return p.text("logic/side.stub").value_or(""); };
        const auto whole = [](const std::string& text) { return Value{}.set("path", "logic/side.stub").set("text", text); };
        const auto ok = [](const Envelope& answer) { return answer.exit_code().value_or(-1) == 0; };
        const auto hash_of = [&](std::string_view agent) {
            const Envelope answer = as(agent, "design.sources");
            const Value* scripts = answer.data_value() ? answer.data_value()->get("scripts") : nullptr;
            return std::string(scripts && scripts->list() && !scripts->list()->empty() ? scripts->list()->front().get("hash")->as_string() : "");
        };

        // Both read the same text; each writes the whole of it with its own change.
        const std::string read = hash_of("ada");
        expect(!read.empty() && eq(read, hash_of("ben")) && eq(read, meng::agent::source_hash(first)));
        expect(ok(as("ada", "design.edit", whole(page("Plans and prices", "monthly")))));
        const Envelope both = as("ben", "design.edit", whole(page("Plans", "yearly")));
        expect(ok(both)) << both.ndjson();
        expect(eq(running(), page("Plans and prices", "yearly"))) << "both changes are in it";
        expect(both.ndjson().contains("\"merged\":true")) << both.ndjson();

        // The same lines changed by both: refused with who and which lines, and nothing changed.
        const std::string shared = running();
        expect(!hash_of("ada").empty() && !hash_of("ben").empty());
        expect(ok(as("ada", "design.edit", whole(page("Our plans", "yearly")).set("say", "a friendlier title"))));
        const std::string after_ada = running();
        const Envelope refused = as("ben", "design.edit", whole(page("All plans", "yearly")));
        expect(!ok(refused) && refused.ndjson().contains("\"code\":\"stale\"")) << refused.ndjson();
        expect(refused.ndjson().contains("agent:ada") && refused.ndjson().contains("a friendlier title") && refused.ndjson().contains("line 2")) << refused.ndjson();
        expect(refused.ndjson().contains("design.sources") && refused.ndjson().contains(meng::agent::source_hash(after_ada))) << "the way out: " << refused.ndjson();
        expect(eq(running(), after_ada)) << "nothing changed";
        // The same said outright, by the text it was made from.
        const Envelope named = as("ben", "design.edit", whole(page("All plans", "yearly")).set("from", meng::agent::source_hash(shared)));
        expect(!ok(named) && eq(running(), after_ada)) << named.ndjson();
        expect(ok(as("ben", "design.edit", whole(page("Our plans", "weekly")).set("from", meng::agent::source_hash(after_ada))))) << "made from what runs: put in as it is";
        expect(eq(running(), page("Our plans", "weekly")));
        // `from` an older text whose change meets nothing: merged.
        const Envelope older = as("ada", "design.edit", whole(page("Every plan", "yearly")).set("from", meng::agent::source_hash(after_ada)));
        expect(ok(older) && eq(running(), page("Every plan", "weekly"))) << older.ndjson();
        // A `from` that names no text of this program.
        const Envelope unknown = as("ada", "design.edit", whole(page("x", "y")).set("from", "0123456789abcdef"));
        expect(!ok(unknown) && eq(running(), page("Every plan", "weekly"))) << unknown.ndjson();

        // One who never read it writes a whole text: refused while others' changes are in it; read, it writes.
        const Envelope unread = as("cal", "design.edit", whole(page("Cal's plans", "weekly")));
        expect(!ok(unread) && unread.ndjson().contains("not read") && eq(running(), page("Every plan", "weekly"))) << unread.ndjson();
        // One stretch is changed on the running text and needs none of this.
        expect(ok(as("cal", "design.edit", Value{}.set("path", "logic/side.stub").set("find", "as it was").set("put", "as it is"))));
        expect(running().contains("as it is") && running().contains("Every plan"));
        expect(!hash_of("cal").empty() && ok(as("cal", "design.edit", whole(page("Cal's plans", "weekly")))));
        // A stretch another changed since one read it: the whole text written from that reading keeps the other's change.
        expect(!hash_of("ada").empty());
        const std::string adas = running();
        expect(ok(as("ben", "design.edit", Value{}.set("path", "logic/side.stub").set("find", "weekly").set("put", "daily"))));
        std::string retitled = adas;
        retitled.replace(retitled.find("Cal's plans"), 11, "Ada's plans");
        expect(ok(as("ada", "design.edit", whole(retitled))));
        expect(running().contains("Ada's plans") && running().contains("daily")) << running();

        // The file saved by another hand meanwhile is a change like another's.
        expect(!hash_of("ada").empty());
        const std::string before_save = running();
        (void)p.poll();
        write(dir / "logic" / "side.stub", page("Saved by hand", "daily"));
        (void)p.poll();
        h.settle();
        expect(eq(running(), page("Saved by hand", "daily")));
        std::string late = before_save;
        late.replace(late.find("Ada's plans"), 11, "Late plans");
        const Envelope over_save = as("ada", "design.edit", whole(late));
        expect(!ok(over_save) && eq(running(), page("Saved by hand", "daily"))) << over_save.ndjson();
        const Envelope never = as("dee", "design.edit", whole(page("Dee", "daily")));
        expect(!ok(never) && eq(running(), page("Saved by hand", "daily"))) << never.ndjson();
    };

    "several at once on one file (LD10, D-488): sixty writes turn about are all there; twice back and forth on one place is the person's to say"_test = [] {
        const auto dir = scratch_dir("design-places");
        std::string first = "{\"omui\": \"0.1\", \"view\": {\"root\": {\"type\": \"column\", \"id\": \"all\", \"children\": [\n";
        for (int item = 0; item < 64; item += 2)
            first += std::format("  {{\"type\": \"text\", \"id\": \"t{}\", \"props\": {{\"text\": \"a{}\"}}}}, {{\"type\": \"text\", \"id\": \"t{}\", \"props\": {{\"text\": \"a{}\"}}}}{}\n",
                                 item, item, item + 1, item + 1, item + 2 < 64 ? "," : "]}}}");
        write(dir / "logic" / "side.stub", first);
        player::Manifest m;
        m.id = "org.omui.design-places";
        m.base = dir;
        m.scripts = {{"stub", "logic/side.stub"}};
        Headless h(HeadlessOptions{.size = {320, 240}});
        player::Player p(h.runtime(), m, {stub()}, {.design = true});
        expect(p.start().has_value());
        h.settle();
        const auto as = [&](std::string_view who, std::string_view verb, Value args = Value(Value::Map{})) {
            Invocation call;
            call.args = std::move(args);
            call.actor = {who == "ana" ? "person" : "agent", std::string(who), {}};
            return h.runtime().verbs().invoke(verb, call);
        };
        const auto running = [&] { return p.text("logic/side.stub").value_or(""); };
        const auto ok = [](const Envelope& answer) { return answer.exit_code().value_or(-1) == 0; };
        const auto whole = [](const std::string& text) { return Value{}.set("path", "logic/side.stub").set("text", text); };
        const auto with = [](std::string text, int item, std::string_view now) {
            const std::string from = std::format("\"id\": \"t{}\", \"props\": {{\"text\": \"", item);
            const auto at = text.find(from);
            expect(fatal(at != std::string::npos)) << item;
            const auto begin = at + from.size();
            text.replace(begin, text.find('"', begin) - begin, now);
            return text;
        };

        // Each writes the whole text from what it last wrote, the other's changes not in it.
        std::array<std::string, 2> had{first, first};
        expect(!hash_of_first(as("ada", "design.sources")).empty() && !hash_of_first(as("ben", "design.sources")).empty());
        for (int turn = 0; turn < 60; ++turn) {
            const int writer = turn % 2;
            had[writer] = with(had[writer], turn, std::format("b{}", turn));
            const Envelope written = as(writer ? "ben" : "ada", "design.edit", whole(had[writer]));
            expect(fatal(ok(written))) << turn << written.ndjson();
        }
        for (int turn = 0; turn < 60; ++turn)
            expect(running().contains(std::format("\"b{}\"", turn))) << turn;

        // Back and forth on one place, each insisting: two rounds, then the person's.
        for (int turn = 0; turn < 4; ++turn) {
            const Envelope set = as(turn % 2 ? "ben" : "ada", "design.edit", whole(with(running(), 62, std::format("turn {}", turn))).set("over", true));
            expect(ok(set)) << turn << set.ndjson();
        }
        const std::string held = running();
        const Envelope third = as("ada", "design.edit", whole(with(held, 62, "turn 4")).set("over", true));
        expect(!ok(third) && third.ndjson().contains("person's to say") && third.ndjson().contains("`t62`") && eq(running(), held)) << third.ndjson();
        expect(ok(as("ada", "design.edit", whole(with(held, 63, "elsewhere"))))) << "another place goes on";
        expect(ok(as("ana", "design.edit", whole(with(running(), 62, "the person's"))))) << "the person is never held";
        expect(ok(as("ben", "design.edit", whole(with(running(), 62, "after")).set("over", true)))) << "their change ends it";

        // One takes a component out while another changes it: the other is told who took it out.
        expect(!hash_of_first(as("ada", "design.sources")).empty() && !hash_of_first(as("ben", "design.sources")).empty());
        const std::string both_read = running();
        std::string without = both_read;
        const std::string taken = "{\"type\": \"text\", \"id\": \"t40\", \"props\": {\"text\": \"b40\"}}, ";
        expect(fatal(without.find(taken) != std::string::npos));
        without.erase(without.find(taken), taken.size());
        expect(ok(as("ada", "design.edit", whole(without))));
        const Envelope gone = as("ben", "design.edit", whole(with(both_read, 40, "kept")));
        expect(!ok(gone) && gone.ndjson().contains("agent:ada took out") && gone.ndjson().contains("`t40`") && eq(running(), without)) << gone.ndjson();
    };

    "each step since the files were last written: who, in what words, where, its lines; each file's net lines against the disk; taken back alone (LD4)"_test = [] {
        const auto dir = scratch_dir("design-changes");
        const std::string first = plans_page("Plans", "monthly");
        write(dir / "logic" / "side.stub", first);
        player::Manifest m;
        m.id = "org.omui.design-changes";
        m.base = dir;
        m.scripts = {{"stub", "logic/side.stub"}};
        Headless h(HeadlessOptions{.size = {320, 240}});
        player::Player p(h.runtime(), m, {stub()}, {.design = true});
        expect(p.start().has_value());
        h.settle();
        const auto as = [&](std::string_view agent, std::string_view verb, Value args = Value(Value::Map{})) {
            Invocation call;
            call.args = std::move(args);
            call.actor = {"agent", std::string(agent), {}};
            return h.runtime().verbs().invoke(verb, call);
        };
        const auto running = [&] { return p.text("logic/side.stub").value_or(""); };
        const auto ok = [](const Envelope& answer) { return answer.exit_code().value_or(-1) == 0; };
        const auto changes = [&](Value args = Value(Value::Map{})) {
            const Envelope answer = as("ada", "design.changes", std::move(args));
            return answer.data_value() ? *answer.data_value() : Value{};
        };
        const auto steps = [](const Value& of) { return of.get("steps") && of.get("steps")->list() ? *of.get("steps")->list() : Value::List{}; };
        const auto whole = [](const std::string& text) { return Value{}.set("path", "logic/side.stub").set("text", text); };
        const auto stretch = [](std::string_view find, std::string_view put) { return Value{}.set("path", "logic/side.stub").set("find", find).set("put", put); };

        expect(steps(changes()).empty() && changes().get("added")->as_int() == 0) << "nothing yet";
        expect(!hash_of_first(as("ada", "design.sources")).empty());
        expect(ok(as("ada", "design.edit", whole(plans_page("Plans and prices", "monthly")).set("say", "a warmer header"))));
        expect(ok(as("ben", "design.edit", stretch("monthly", "yearly"))));
        const Value both = changes();
        const auto two = steps(both);
        expect(fatal(eq(two.size(), std::size_t{2}))) << both.json();
        const Value& one = two[0];
        expect(one.get("who")->as_string() == "agent:ada" && one.get("say")->as_string() == "a warmer header") << one.json();
        expect(one.get("path")->as_string() == "logic/side.stub" && one.get("line")->as_int() == 2 && one.get("added")->as_int() == 1 && one.get("removed")->as_int() == 1) << one.json();
        expect(one.get("hunks")->json().contains("\"text\\\": \\\"Plans\\\"") && one.get("hunks")->json().contains("Plans and prices")) << one.json();
        expect(!one.get("node")->is_null() && !one.get("commit")->is_null()) << one.json();
        expect(two[1].get("who")->as_string() == "agent:ben" && two[1].get("line")->as_int() == 4) << two[1].json();
        expect(both.get("added")->as_int() == 2 && both.get("removed")->as_int() == 2 && both.get("files")->list()->size() == 1) << both.json();
        expect(eq(steps(changes(Value{}.set("actor", "agent:ben"))).size(), std::size_t{1}));
        const Value newest = changes(Value{}.set("limit", 1));
        expect(steps(newest).size() == 1 && steps(newest)[0].get("who")->as_string() == "agent:ben" && newest.get("total")->as_int() == 2) << newest.json();

        // Taking back writes as an edit does: not at a place another holds.
        const std::string place(one.get("node")->as_string());
        expect(h.runtime().claim({.part = place, .intent = "the header's words", .seconds = 60}, {"agent", "ben", {}}).has_value()) << place;
        const std::string as_it_was = running();
        const Envelope held = as("cal", "design.changes.revert", Value{}.set("step", *one.get("id")));
        expect(!ok(held) && held.ndjson().contains("the header's words") && eq(running(), as_it_was)) << held.ndjson();
        expect(h.runtime().release_claim(place, "", {"agent", "ben", {}}));

        // Ada's step taken back: ben's change stays, and the taking back is a step.
        const Envelope back = as("cal", "design.changes.revert", Value{}.set("step", *one.get("id")));
        expect(ok(back)) << back.ndjson();
        expect(eq(running(), plans_page("Plans", "yearly"))) << running();
        const Value after = changes();
        expect(steps(after).size() == 3 && steps(after)[2].get("who")->as_string() == "agent:cal" && steps(after)[2].get("say")->as_string() == "took back: a warmer header") << after.json();
        expect(after.get("added")->as_int() == 1 && after.get("removed")->as_int() == 1) << after.json();
        // One whose lines were changed again since cannot be taken back alone.
        expect(ok(as("ada", "design.edit", stretch("yearly", "weekly"))));
        const std::string kept = running();
        const Envelope refused = as("ada", "design.changes.revert", Value{}.set("step", *two[1].get("id")));
        expect(!ok(refused) && refused.ndjson().contains("\"code\":\"stale\"") && eq(running(), kept)) << refused.ndjson();
        expect(!ok(as("ada", "design.changes.revert", Value{}.set("step", 999))));

        // design.commit and design.discard begin it anew.
        expect(ok(as("ada", "design.commit")));
        expect(steps(changes()).empty() && changes().get("added")->as_int() == 0 && changes().get("files")->list()->empty()) << changes().json();
        expect(ok(as("ada", "design.edit", stretch("weekly", "daily"))));
        expect(eq(steps(changes()).size(), std::size_t{1}));
        expect(ok(as("ada", "design.discard")));
        expect(steps(changes()).empty() && changes().get("added")->as_int() == 0) << changes().json();
        // A file saved by another hand: what is on disk is what runs, and no step of it is left to show.
        expect(ok(as("ada", "design.edit", stretch("weekly", "daily"))));
        (void)p.poll();
        write(dir / "logic" / "side.stub", plans_page("Saved by hand", "weekly"));
        (void)p.poll();
        h.settle();
        expect(steps(changes()).empty() && changes().get("added")->as_int() == 0) << changes().json();
        // A branch switched to is a step of the one who switched, and the lines are counted against the disk as it is.
        expect(ok(as("ada", "design.history.commit", Value{}.set("message", "as saved"))));
        expect(ok(as("ada", "design.history.branch", Value{}.set("name", "other"))));
        expect(ok(as("ada", "design.history.switch", Value{}.set("to", "other"))));
        expect(ok(as("ada", "design.edit", stretch("Saved by hand", "Another way"))));
        expect(ok(as("ben", "design.history.switch", Value{}.set("to", "main"))));
        const Value switched = changes();
        expect(steps(switched).size() == 2 && steps(switched)[1].get("who")->as_string() == "agent:ben" && switched.get("added")->as_int() == 0) << switched.json();
        expect(ok(as("ben", "design.history.switch", Value{}.set("to", "other"))));
        expect(changes().get("added")->as_int() == 1 && changes().get("removed")->as_int() == 1) << changes().json();
    };

    "the window of changes: opened beside on a host with windows, the steps in it; take back and show where act on the application; refused without (LD4)"_test = [] {
        const auto dir = scratch_dir("design-changes-window");
        write(dir / "logic" / "side.stub", plans_page("Plans", "monthly"));
        player::Manifest m;
        m.id = "org.omui.design-window";
        m.title = "Plans";
        m.base = dir;
        m.scripts = {{"stub", "logic/side.stub"}};
        Headless h(HeadlessOptions{.size = {320, 240}});
        Headless other(HeadlessOptions{.size = {900, 600}});
        player::Player p(h.runtime(), m, {stub()}, {.design = true});
        expect(p.start().has_value());
        h.settle();
        const auto as = [&](std::string_view verb, Value args = Value(Value::Map{})) {
            Invocation call;
            call.args = std::move(args);
            call.actor = {"agent", "ada", {}};
            return h.runtime().verbs().invoke(verb, call);
        };
        const Envelope alone = as("design.changes.window");
        expect(alone.exit_code().value_or(0) != 0 && alone.ndjson().contains("one window")) << alone.ndjson();

        std::vector<std::string> told;
        p.set_windows({.open = [&](std::string_view id, std::string_view title) -> std::expected<Runtime*, std::string> {
                           told.push_back(std::format("open {} {}", id, title));
                           return &other.runtime();
                       },
                       .close = [&](std::string_view id) { told.push_back(std::format("close {}", id)); }});
        expect(as("design.edit", Value{}.set("path", "logic/side.stub").set("find", "monthly").set("put", "yearly").set("say", "Yearly is usual")).exit_code().value_or(-1) == 0);
        // The designer's tools for the window's bar: the mark, which opens the window.
        h.runtime().mount("tools", column({}, {p.tools()()}));
        h.settle();
        const Rect mark = h.runtime().drawn_bounds(h.runtime().find("tools/design/changes"));
        expect(fatal(mark.width > 0));
        h.move({mark.x + mark.width / 2, mark.y + mark.height / 2});
        (void)h.advance(seconds(1.0));
        expect(h.runtime().find("tools/design/about") != NodeId{});
        expect(h.click("tools/design/changes"));
        h.settle();
        other.settle();
        expect(told.back() == "open changes Changes — Plans") << told.back();
        const auto words = other.tree().node("main/panes/detail/words");
        expect(fatal(words.has_value()));
        expect(eq(words->name, std::string("Yearly is usual")));
        expect(other.click("main/panes/detail/actions/show-where"));
        expect(eq(h.runtime().pointed_out(), std::string("side/sub")));  // the script is at its slot
        h.advance(seconds(2.5));
        expect(h.runtime().pointed_out().empty()) << "let go after a moment";
        expect(other.click("main/panes/detail/actions/take-back"));
        h.settle();
        other.settle();
        expect(eq(p.text("logic/side.stub").value_or(""), plans_page("Plans", "monthly")));
        expect(as("design.changes.window", Value{}.set("open", false)).exit_code().value_or(-1) == 0 && told.back() == "close changes");
    };

    "design.locate: a node to the line of the script that built it, and a line to the nodes built there"_test = [] {
        const auto dir = scratch_dir("player-locate");
        // Where a script engine says its elements were built, in development mode (built_at: file:line:column).
        const std::string file = generic_utf8(dir / "logic" / "side.stub");
        const std::string doc = std::format(R"j({{"omui": "0.1", "view": {{"root": {{"type": "column", "built_at": "{0}:1:30", "children": [
  {{"type": "text", "id": "hello", "built_at": "{0}:2:3", "props": {{"text": "hi"}}}},
  {{"type": "text", "id": "bye", "built_at": "{0}:3:3", "props": {{"text": "bye"}}}},
  {{"type": "text", "id": "later", "built_at": "{0}:3:60", "props": {{"text": "later"}}}}]}}}}}})j",
                                            file);
        write(dir / "logic" / "side.stub", doc);
        player::Manifest m;
        m.id = "org.omui.player-locate";
        m.base = dir;
        m.scripts = {{"stub", "logic/side.stub"}};
        Headless h(HeadlessOptions{.size = {320, 240}});
        player::Player p(h.runtime(), m, {stub()}, {.design = true});
        expect(p.start().has_value());
        h.settle();
        const auto invoke = [&](Value args) {
            Invocation call;
            call.args = std::move(args);
            call.actor = {"agent", "designer", {}};
            const Envelope answer = h.runtime().verbs().invoke("design.locate", call);
            return std::pair{answer.exit_code().value_or(-1), answer.data_value() ? *answer.data_value() : Value{}};
        };
        const auto [found, place] = invoke(Value{}.set("node", "side/hello"));
        expect(eq(found, 0)) << place.json();
        expect(place.get("path") && place.get("path")->as_string() == "logic/side.stub") << place.json();
        expect(place.get("line") && place.get("line")->as_int() == 2 && place.get("column")->as_int() == 3) << place.json();
        expect(place.get("text") && place.get("text")->as_string().contains("\"id\": \"hello\"")) << place.json() << " — the line's text";
        const auto [listed, nodes] = invoke(Value{}.set("path", "logic/side.stub").set("line", 3));
        expect(eq(listed, 0)) << nodes.json();
        expect(nodes.get("nodes") && nodes.get("nodes")->json().contains("side/bye") && nodes.get("nodes")->json().contains("side/later") &&
               !nodes.get("nodes")->json().contains("side/hello"))
            << nodes.json();
        expect(invoke(Value{}.set("node", "side/none")).first != 0) << "no such node";
        expect(invoke(Value{}.set("path", "logic/other.stub").set("line", 1)).first != 0) << "no such script";
        expect(invoke(Value{}.set("path", "logic/side.stub")).first != 0) << "a path needs a line";
    };

    "the design's history: commit, branch, switch, merge line by line, diff, tag, revert — under .omui/design/, nothing lost"_test = [] {
        const auto dir = scratch_dir("player-history");
        std::error_code error;
        std::filesystem::remove_all(dir / ".omui", error);
        const std::string base = R"j({"omui": "0.1", "view": {"root": {"type": "column", "children": [
  {"type": "text", "id": "hello", "props": {"text": "first"}},
  {"type": "text", "id": "bye", "props": {"text": "bye"}}]}}}
)j";
        write(dir / "logic" / "side.stub", base);
        player::Manifest m;
        m.id = "org.omui.player-history";
        m.base = dir;
        m.scripts = {{"stub", "logic/side.stub"}};
        Headless h(HeadlessOptions{.size = {320, 240}});
        player::Player p(h.runtime(), m, {stub()}, {.design = true});
        expect(p.start().has_value());
        h.settle();
        const auto invoke = [&](std::string_view verb, Value args = Value(Value::Map{})) {
            Invocation call;
            call.args = std::move(args);
            call.actor = {"agent", "designer", {}};
            const Envelope answer = h.runtime().verbs().invoke(verb, call);
            h.settle();
            return std::pair{answer.exit_code().value_or(-1), answer.data_value() ? *answer.data_value() : Value{answer.ndjson()}};
        };
        const auto edit = [&](std::string_view from, std::string_view to) {
            const std::string now = file_text(dir / "logic" / "side.stub");
            const auto sources = invoke("design.sources").second;
            std::string text(sources.get("scripts")->list()->front().get("text")->as_string());
            text.replace(text.find(from), from.size(), to);
            return invoke("design.edit", Value{}.set("path", "logic/side.stub").set("text", text)).first;
        };
        const auto commit = [&](std::string_view message) { return invoke("design.history.commit", Value{}.set("message", message)); };

        expect(invoke("design.history").second.get("uncommitted")->as_bool()) << "nothing committed yet";
        const auto [began, begin_answer] = invoke("design.begin", Value{}.set("intent", "greetings"));
        expect(eq(began, 0) && begin_answer.get("commit")->type() == Value::Type::text) << begin_answer.json() << " — the state it begins from";
        expect(commit("again").first != 0) << "nothing changed: no commit";
        expect(eq(invoke("design.history.branch", Value{}.set("name", "quiet")).first, 0));
        // Each step is a commit of its own, saying the intent and what it did, with its semantic changes.
        expect(eq(edit("\"first\"", "\"second\""), 0));
        const auto after_edit = invoke("design.history").second;
        const Value& last = after_edit.get("log")->list()->front();
        expect(last.get("message")->as_string() == "greetings — edit logic/side.stub" && !after_edit.get("uncommitted")->as_bool()) << after_edit.json();
        // Another branch: its texts run at once.
        expect(eq(invoke("design.history.switch", Value{}.set("to", "quiet")).first, 0));
        expect(eq(name_of(h, "side/hello"), std::string("first")));
        expect(eq(edit("\"bye\"}", "\"later\"}"), 0));
        expect(eq(invoke("design.history.switch", Value{}.set("to", "main")).first, 0));
        expect(eq(name_of(h, "side/hello"), std::string("second")) && eq(name_of(h, "side/bye"), std::string("bye")));
        // Merged line by line: each branch's own line.
        const auto [merged, merge_answer] = invoke("design.history.merge", Value{}.set("from", "quiet"));
        expect(eq(merged, 0)) << merge_answer.json();
        expect(eq(name_of(h, "side/hello"), std::string("second")) && eq(name_of(h, "side/bye"), std::string("later")));
        expect(merge_answer.get("commit") && merge_answer.get("commit")->get("parents")->list()->size() == 2) << merge_answer.json();
        const auto diff = invoke("design.history.diff", Value{}.set("from", "HEAD~1").set("to", "HEAD")).second;
        expect(diff.get("files") && diff.get("files")->list()->size() == 1 && diff.get("files")->list()->front().get("line")->as_int() == 3) << diff.json();
        expect(eq(invoke("design.history.tag", Value{}.set("name", "v1")).first, 0));
        // A commit seen, the branch staying where it is; then back to the beginning, kept as a new commit.
        const auto [seen, seen_answer] = invoke("design.history.switch", Value{}.set("to", "HEAD~1"));
        expect(eq(seen, 0) && seen_answer.get("detached") && seen_answer.get("detached")->as_bool()) << seen_answer.json();
        expect(seen_answer.get("presented") && seen_answer.get("presented")->as_string() == "switch") << "a switch carries what both share";
        expect(eq(name_of(h, "side/bye"), std::string("bye")));
        const auto [reverted, revert_answer] = invoke("design.history.revert", Value{}.set("to", "HEAD~2"));
        expect(eq(reverted, 0)) << revert_answer.json();
        expect(revert_answer.get("presented") && revert_answer.get("presented")->as_string() == "undo") << "back: played back";
        // The pace of what is seen: refused out of its range, answered with the one before.
        expect(invoke("design.pace", Value{}.set("pace", 9)).first != 0);
        const auto [paced, pace_answer] = invoke("design.pace", Value{}.set("pace", 0.5));
        expect(eq(paced, 0) && pace_answer.get("before")->as_double() == 1 && h.runtime().design_presentation().pace == 0.5) << pace_answer.json();
        expect(eq(invoke("design.pace", Value{}.set("pace", 1)).first, 0));
        expect(eq(name_of(h, "side/hello"), std::string("first")) && eq(name_of(h, "side/bye"), std::string("bye")));
        const auto history = invoke("design.history").second;
        expect(eq(history.get("log")->list()->size(), std::size_t{4})) << history.json();
        expect(history.get("log")->list()->front().get("message")->as_string().starts_with("back to")) << history.json();
        expect(history.get("tags")->get("v1") != nullptr && !history.get("uncommitted")->as_bool()) << history.json();
        // Changes not committed (a file saved) are not dropped by a switch, unless asked.
        std::string saved = file_text(dir / "logic" / "side.stub");
        saved.replace(saved.find("\"first\""), 7, "\"draft\"");
        write(dir / "logic" / "side.stub", saved);
        expect(p.poll() == std::vector<std::string>{"logic/side.stub"});
        h.settle();
        expect(invoke("design.history.switch", Value{}.set("to", "quiet")).first != 0);
        expect(eq(invoke("design.history.switch", Value{}.set("to", "quiet").set("force", true)).first, 0));
        expect(eq(name_of(h, "side/bye"), std::string("later")));
        // The store beside the application.
        expect(std::filesystem::exists(dir / ".omui" / "design" / "HEAD") && std::filesystem::exists(dir / ".omui" / "design" / "refs" / "heads" / "quiet"));
    };

    "a preview and a variants board in stand-ins: their pictures and changes, the application untouched until one is taken"_test = [] {
        const auto dir = scratch_dir("player-stand-in");
        std::error_code error;
        std::filesystem::remove_all(dir / ".omui", error);
        const std::string doc = R"j({"omui": "0.1", "view": {"root": {"type": "column", "children": [
  {"type": "text", "id": "hello", "props": {"text": "first"}}]}}}
)j";
        write(dir / "logic" / "side.stub", doc);
        player::Manifest m;
        m.id = "org.omui.player-stand-in";
        m.base = dir;
        m.scripts = {{"stub", "logic/side.stub"}};
        int stand_ins = 0;
        Headless h(HeadlessOptions{.level = HeadlessLevel::pixels, .size = {320, 240}});
        player::Player p(h.runtime(), m, {stub()}, {.design = true, .twin = stub_twins(m, &stand_ins)});
        expect(p.start().has_value());
        h.settle();
        const auto invoke = [&](std::string_view verb, Value args = Value(Value::Map{})) {
            Invocation call;
            call.args = std::move(args);
            call.actor = {"agent", "designer", {}};
            const Envelope answer = h.runtime().verbs().invoke(verb, call);
            h.settle();
            return std::pair{answer.exit_code().value_or(-1), answer.data_value() ? *answer.data_value() : Value{answer.ndjson()}};
        };
        const auto saying = [&](std::string_view words) {
            std::string text = doc;
            text.replace(text.find("\"first\""), 7, std::format("\"{}\"", words));
            return text;
        };

        // A preview: the picture and the changes it would bring; nothing changed until accepted.
        const auto [previewed, preview] = invoke("design.preview", Value{}.set("path", "logic/side.stub").set("text", saying("previewed")));
        expect(eq(previewed, 0)) << preview.json();
        expect(eq(name_of(h, "side/hello"), std::string("first"))) << "the application untouched";
        expect(preview.json().contains("\"after\":\"previewed\"")) << preview.json();
        const auto picture = preview.get("picture") ? std::filesystem::path(std::string(preview.get("picture")->as_string())) : std::filesystem::path();
        expect(std::filesystem::exists(picture) && picture.extension() == ".png") << picture.string();
        expect(h.tree().node("design-preview/ghost").has_value()) << "shown over the application, half seen";
        expect(eq(invoke("design.preview.reject").first, 0));
        expect(!h.tree().node("design-preview/ghost").has_value() && eq(name_of(h, "side/hello"), std::string("first")));
        expect(eq(invoke("design.preview", Value{}.set("path", "logic/side.stub").set("text", saying("accepted"))).first, 0));
        const auto [accepted, accept_answer] = invoke("design.preview.accept");
        expect(eq(accepted, 0) && accept_answer.get("commit")) << accept_answer.json() << " — a step of the design";
        expect(eq(name_of(h, "side/hello"), std::string("accepted")));

        // A board of variants, each a branch with its picture; picking one runs it.
        Value::List variants;
        for (const std::string_view name : {"calm", "bold", "warm"})
            variants.push_back(Value{}.set("name", name).set("edits", Value(Value::List{Value{}.set("path", "logic/side.stub").set("text", saying(name))})));
        const auto [boarded, board] = invoke("design.variants", Value{}.set("brief", "how it greets").set("variants", Value(variants)));
        expect(eq(boarded, 0)) << board.json();
        expect(board.get("variants") && board.get("variants")->list()->size() == 3) << board.json();
        expect(eq(name_of(h, "side/hello"), std::string("accepted"))) << "nothing the person sees changed";
        expect(h.tree().node("design-variants/cards/variant-bold").has_value())
            << "the cards, side by side: " << h.tree().snapshot({.root = "design-variants"}).to_value().json();
        const auto history = invoke("design.history").second;
        expect(history.get("branches")->get("variant/calm") && history.get("branches")->get("variant/warm")) << history.json();
        const auto [picked, pick_answer] = invoke("design.variants.pick", Value{}.set("name", "bold"));
        expect(eq(picked, 0)) << pick_answer.json();
        expect(eq(name_of(h, "side/hello"), std::string("bold")) && !h.tree().node("design-variants/cards/variant-bold").has_value());
        expect(eq(stand_ins, 5)) << "two previews, three variants: a twin each";
        expect(pick_answer.get("flying") && pick_answer.get("flying")->as_string() == "bold" && pick_answer.get("presented") &&
               pick_answer.get("presented")->as_string() == "switch") << pick_answer.json();

        // A preview split: the design now beside it, each its half (W14 step 4).
        const auto [split, split_answer] = invoke("design.preview", Value{}.set("path", "logic/side.stub").set("text", saying("split")).set("split", true));
        expect(eq(split, 0) && split_answer.get("now")) << split_answer.json();
        expect(h.tree().node("design-preview/split/now").has_value() && h.tree().node("design-preview/split/after").has_value())
            << h.tree().snapshot({.root = "design-preview"}).to_value().json();
        expect(eq(invoke("design.preview.reject").first, 0));
        expect(eq(stand_ins, 7)) << "the preview and the design now: a twin each";

        // Picked, a card flies from the board to fill the window — the same picture springing to its new place — and the board goes.
        Value::List again;
        for (const std::string_view name : {"cool", "loud"})
            again.push_back(Value{}.set("name", name).set("edits", Value(Value::List{Value{}.set("path", "logic/side.stub").set("text", saying(name))})));
        expect(eq(invoke("design.variants", Value{}.set("brief", "once more").set("variants", Value(again))).first, 0));
        const NodeId card = h.runtime().find("design-variants/cards/variant-loud/picture");
        const float card_width = card ? h.runtime().drawn_bounds(card).width : 0;
        Invocation pick_call;
        pick_call.args = Value{}.set("name", "loud");
        pick_call.actor = {"agent", "designer", {}};
        const seconds began = h.runtime().now();
        (void)h.runtime().verbs().invoke("design.variants.pick", pick_call);
        std::vector<float> widths;
        for (int k = 1; k <= 12; ++k) {
            (void)h.step({}, began + seconds(0.05 * k));
            if (const NodeId flying = h.runtime().find("design-variants/cards/variant-loud/picture")) widths.push_back(h.runtime().drawn_bounds(flying).width);
        }
        expect(card_width > 0 && card_width < 200) << std::format("on the board, {} wide", card_width);
        expect(widths.size() >= 6 && widths.front() < 300 && *std::ranges::max_element(widths) >= 310)
            << std::format("flying to fill the window: {}", widths);
        expect(widths.size() >= 3 && widths[1] > widths[0]) << std::format("growing as it flies: {}", widths);
        (void)h.step({}, began + seconds(1.2));
        h.settle();
        expect(!h.tree().node("design-variants").has_value()) << "the board gone once it has flown";
        expect(eq(name_of(h, "side/hello"), std::string("loud")));
        // Without twins, they say so.
        Headless plain(HeadlessOptions{.size = {320, 240}});
        player::Player without(plain.runtime(), m, {stub()}, {.design = true});
        expect(without.start().has_value());
        Invocation call;
        call.args = Value{}.set("path", "logic/side.stub").set("text", saying("x"));
        call.actor = {"agent", "designer", {}};
        const Envelope refused = plain.runtime().verbs().invoke("design.preview", call);
        expect(refused.exit_code().value_or(0) != 0 && refused.ndjson().contains("twin")) << refused.ndjson();
    };

    "the timeline: lanes of branches, commits in time with their pictures; a commit pressed is seen, steps go through time, two compared"_test = [] {
        const auto dir = scratch_dir("player-timeline");
        std::error_code error;
        std::filesystem::remove_all(dir / ".omui", error);
        const std::string doc = R"j({"omui": "0.1", "view": {"root": {"type": "column", "children": [
  {"type": "text", "id": "hello", "props": {"text": "one"}}]}}}
)j";
        write(dir / "logic" / "side.stub", doc);
        player::Manifest m;
        m.id = "org.omui.player-timeline";
        m.base = dir;
        m.scripts = {{"stub", "logic/side.stub"}};
        int stand_ins = 0;
        Headless h(HeadlessOptions{.level = HeadlessLevel::pixels, .size = {480, 360}});
        player::Player p(h.runtime(), m, {stub()}, {.design = true, .twin = stub_twins(m, &stand_ins)});
        expect(p.start().has_value());
        h.settle();
        const auto invoke = [&](std::string_view verb, Value args = Value(Value::Map{})) {
            Invocation call;
            call.args = std::move(args);
            call.actor = {"agent", "designer", {}};
            const Envelope answer = h.runtime().verbs().invoke(verb, call);
            h.settle();
            return std::pair{answer.exit_code().value_or(-1), answer.data_value() ? *answer.data_value() : Value{answer.ndjson()}};
        };
        const auto say = [&](std::string_view words) {
            std::string text = doc;
            text.replace(text.find("\"one\""), 5, std::format("\"{}\"", words));
            return invoke("design.edit", Value{}.set("path", "logic/side.stub").set("text", text)).first;
        };
        // The person's press, as their pointer would make it.
        const auto press = [&](const std::string& path) {
            Invocation as;
            as.actor = {"person", "tester", {}};
            const Envelope done = semantic::Tree(h.runtime()).act(path, "activate", as);
            h.settle();
            return done.exit_code().value_or(-1);
        };
        expect(eq(invoke("design.begin", Value{}.set("intent", "counting")).first, 0));
        expect(eq(say("two"), 0) && eq(say("three"), 0));
        expect(eq(invoke("design.history.branch", Value{}.set("name", "spare").set("at", "HEAD~1")).first, 0));
        expect(eq(invoke("design.history.switch", Value{}.set("to", "spare")).first, 0));
        expect(eq(say("deux"), 0));
        expect(eq(invoke("design.history.switch", Value{}.set("to", "main")).first, 0));

        // Shown, with pictures made for the commits in stand-ins.
        const auto [opened, model] = invoke("design.timeline", Value{}.set("pictures", true));
        expect(eq(opened, 0)) << model.json();
        expect(model.get("lanes") && model.get("lanes")->list()->size() == 2 && model.get("columns")->as_int() == 4) << model.json();
        expect(model.get("lanes")->list()->front().get("branch")->as_string() == "main") << "the branch designed on first";
        expect(eq(stand_ins, 4)) << "a picture for each commit, a twin each";
        expect(model.json().contains(".png")) << model.json();
        expect(h.tree().node("design-timeline/panel/bar/back").has_value()) << "shown over the application";
        // A commit pressed: the application shows it, the branch where it was.
        const auto& main_commits = *model.get("lanes")->list()->front().get("commits")->list();
        const std::string first(main_commits.front().get("id")->as_string());
        const std::string cell = std::format("design-timeline/panel/lanes/branches/lane-main/commits/commit-{}", first.substr(0, 12));
        expect(h.tree().node(cell).has_value()) << cell;
        expect(eq(press(cell), 0));
        expect(eq(name_of(h, "side/hello"), std::string("one"))) << "the first commit, seen";
        // Forward in time, then back.
        expect(eq(invoke("design.timeline", Value{}.set("step", 1)).first, 0));
        expect(eq(name_of(h, "side/hello"), std::string("two")));
        expect(eq(invoke("design.timeline", Value{}.set("step", 2)).first, 0));
        expect(eq(name_of(h, "side/hello"), std::string("deux"))) << "time, across branches";
        expect(eq(invoke("design.timeline", Value{}.set("at", "main")).first, 0));
        expect(eq(name_of(h, "side/hello"), std::string("three")));
        // Dragged along the scrubber: each commit the hand passes is seen; let go, a pointer passing changes nothing.
        const auto track = h.tree().node("design-timeline/panel/scrub/track");
        expect(track.has_value()) << "the scrubber under the lanes";
        if (track) {
            const Rect along = h.runtime().screen_bounds(h.runtime().find("design-timeline/panel/scrub/track"));
            const auto at_column = [&](std::size_t column) {
                return Point{along.x + static_cast<float>(column) * 74.0f + 34.0f, along.y + along.height / 2};
            };
            const auto pointer = [&](PointerKind kind, std::size_t column) {
                PointerEvent event;
                event.kind = kind;
                event.position = at_column(column);
                event.button = MouseButton::left;
                event.buttons = kind == PointerKind::up ? 0 : 1;
                (void)h.step({event});
                h.settle();
                return name_of(h, "side/hello");
            };
            expect(eq(pointer(PointerKind::down, 0), std::string("one"))) << "pressed on the first column";
            expect(eq(pointer(PointerKind::move, 1), std::string("two"))) << "dragged to the second";
            expect(eq(pointer(PointerKind::move, 3), std::string("deux"))) << "on to the last, across branches";
            expect(eq(pointer(PointerKind::up, 3), std::string("deux")));
            PointerEvent passing;
            passing.kind = PointerKind::move;
            passing.position = at_column(0);
            (void)h.step({passing});
            h.settle();
            expect(eq(name_of(h, "side/hello"), std::string("deux"))) << "let go: passing over it is not a drag";
        }
        // Two compared: the person presses Compare, then two commits.
        expect(eq(press("design-timeline/panel/bar/compare"), 0));
        const std::string last(main_commits.back().get("id")->as_string());
        for (const auto& id : {first, last}) expect(eq(press(std::format("design-timeline/panel/lanes/branches/lane-main/commits/commit-{}", id.substr(0, 12))), 0));
        const auto note = h.tree().node("design-timeline/panel/note");
        expect(note.has_value() && note->name.contains("logic/side.stub from line 2")) << (note ? note->name : std::string("<none>"));
        expect(eq(name_of(h, "side/hello"), std::string("deux"))) << "comparing changes nothing";
        // Put away.
        expect(eq(invoke("design.timeline", Value{}.set("show", false)).first, 0));
        expect(!h.tree().node("design-timeline/panel/bar/back").has_value());
    };

    "a cut drawn frame by frame: asked onwards, the camera on what the cut says, its caption as much as the cut says"_test = [] {
        namespace timeline = hanim::timeline;
        Headless h(HeadlessOptions{.level = HeadlessLevel::pixels, .size = {320, 240}});
        h.mount("main", column({.width = 320, .height = 240}, {box({.id = "mark", .width = 40, .height = 40, .background = Fill(std::string("#ff0000"))})}));
        // A second at 10 a second, the camera twice as near at the top-left corner, words coming over two frames.
        timeline::Timeline cut;
        cut.rate = {10, 1};
        cut.width = 320;
        cut.height = 240;
        const mlibs::time::Flicks length = cut.rate.frame_time(10);
        timeline::Property x{.name = "x"}, y{.name = "y"}, zoom{.name = "zoom"};
        x.keys.key(hanim::seconds{0}, 80);
        y.keys.key(hanim::seconds{0}, 60);
        zoom.keys.key(hanim::seconds{0}, 2);
        cut.tracks.push_back({.name = "camera", .kind = timeline::Kind::animation, .clips = {{.name = "camera", .source = "camera", .length = length, .properties = {x, y, zoom}}}});
        cut.tracks.push_back({.name = "captions", .kind = timeline::Kind::events,
                              .clips = {{.name = "some words", .source = "caption", .length = length, .fade = {.in = cut.rate.frame_time(2)}}}});
        std::vector<double> stepped;
        CutFrames frames(h, cut, {10, 1}, "caption", [&](const timeline::Moment& moment, double at) -> std::expected<void, std::string> {
            stepped.push_back(at);
            h.mount("caption", film_caption(h.runtime().size(), std::string(moment.words), moment.words_level));
            h.step();
            return {};
        });
        expect(eq(frames.count(), std::size_t{10}));
        const auto first = frames.frame(0);
        expect(fatal(first.has_value())) << (first ? "" : first.error());
        expect(frames.frame(0).has_value() && stepped.size() == 1) << "the last again, nothing stepped";
        // The bytes of a picture's rows from `top` down, and whether a pixel is the mark's red.
        const auto rows = [](const mrender::raster::Surface& picture, int top) {
            std::string bytes;
            for (int row = top; row < picture.height(); ++row) bytes.append(reinterpret_cast<const char*>(picture.row(row)), static_cast<std::size_t>(picture.width()) * 4);
            return bytes;
        };
        const auto red = [](const mrender::raster::Surface& picture, int column, int row) {
            const auto* pixel = reinterpret_cast<const std::uint8_t*>(picture.row(row)) + column * 4;
            return pixel[0] == 255 && pixel[1] == 0 && pixel[2] == 0;
        };
        expect(red(**first, 70, 70)) << "the 40 px mark, twice as near, covers 80 px";
        expect(!red(h.pixels(), 70, 70)) << "the window itself is as it was";
        const std::string none(rows(**first, 180).size(), '\xff');
        expect(rows(**first, 180) == none) << "at the start the words are not there yet";
        std::vector<std::string> foot;
        for (std::size_t k = 1; k < frames.count(); ++k) {
            const auto picture = frames.frame(k);
            expect(fatal(picture.has_value())) << (picture ? "" : picture.error());
            foot.push_back(rows(**picture, 180));
        }
        expect(foot[0] != none && foot[0] != foot[1]) << "half there at the second frame";
        expect(foot[1] == foot.back() && foot[1] != none) << "all there from the third, then still";
        expect(!frames.frame(10).has_value() && !frames.frame(3).has_value()) << "past the end, or back";
        expect(eq(stepped.size(), std::size_t{10}) && std::abs(stepped.back() - 0.9) < 1e-12);
    };

    "the design as a film: each step run in a twin as it was presented, under its caption, frame by frame; a description for the video command"_test = [] {
        const auto dir = scratch_dir("designer-film");
        std::error_code error;
        std::filesystem::remove_all(dir / ".omui", error);
        const std::string doc = R"j({"omui": "0.1", "view": {"root": {"type": "column", "children": [
  {"type": "text", "id": "hello", "props": {"text": "one"}}]}}}
)j";
        write(dir / "logic" / "side.stub", doc);
        player::Manifest m;
        m.id = "org.openmui.designer-film";
        m.base = dir;
        m.scripts = {{"stub", "logic/side.stub"}};
        Headless h(HeadlessOptions{.level = HeadlessLevel::pixels, .size = {320, 240}});
        player::Player p(h.runtime(), m, {stub()}, {.design = true, .twin = stub_twins(m)});
        expect(p.start().has_value());
        h.settle();
        const auto invoke = [&](std::string_view verb, Value args) {
            Invocation call;
            call.args = std::move(args);
            call.actor = {"agent", "designer", {}};
            const Envelope answer = h.runtime().verbs().invoke(verb, call);
            h.settle();
            return std::pair{answer.exit_code().value_or(-1), answer.data_value() ? *answer.data_value() : Value{answer.ndjson()}};
        };
        expect(eq(invoke("design.begin", Value{}.set("intent", "a film")).first, 0));
        for (const std::string_view words : {"two", "three"}) {
            std::string text = doc;
            text.replace(text.find("\"one\""), 5, std::format("\"{}\"", words));
            Value args = Value{}.set("path", "logic/side.stub").set("text", text);
            if (words == "three") args.set("say", "the last word");  // the step in its maker's words
            expect(eq(invoke("design.edit", std::move(args)).first, 0));
        }
        const auto [filmed, film] = invoke("design.film", Value{}.set("fps", 10).set("seconds", 0.3));
        expect(eq(filmed, 0)) << film.json();
        expect(film.get("steps") && film.get("steps")->as_int() == 3 && film.get("frames")->as_int() == 9) << film.json();
        const auto out = dir / ".omui" / "design" / "film" / "main";
        const std::string description = file_text(out / "design.video.xdef.json");
        expect(description.contains("\"frames\": 9") && description.contains("\"png\": \"frames/{:05}.png\"") && description.contains("\"width\": 320")) << description;
        const std::string first = file_text(out / "frames" / "00000.png"), last = file_text(out / "frames" / "00008.png");
        expect(!first.empty() && !last.empty() && first != last) << "the design changing over the film";
        expect(eq(name_of(h, "side/hello"), std::string("three"))) << "what the person sees untouched";

        // Edited: the film's script, written beside it — the second step left out, the last with its own
        // words, a second on screen and the camera on what was built there; filmed again, as written.
        const auto script_file = dir / ".omui" / "design" / "film" / "main.film.xdef.json";
        auto script = parse_json(file_text(script_file));
        expect(fatal(script.has_value() && script->get("film") && script->get("film")->get("steps")));
        Value::List steps = *script->get("film")->get("steps")->list();
        expect(fatal(steps.size() == 3));
        expect(steps[0].get("caption")->as_string().starts_with("1/3") && steps[0].get("camera")->is_null()) << steps[0].json();
        expect(eq(std::string(steps[1].get("caption")->as_string()), std::string("2/3 · edit logic/side.stub")) &&
               eq(std::string(steps[2].get("caption")->as_string()), std::string("3/3 · the last word")))
            << "what a step did, or what its maker said it does";
        steps[1].set("keep", false);
        steps[2].set("caption", "The end").set("seconds", 1.0).set("camera", Value{}.set("node", "side/hello"));
        Value edited = *script->get("film");
        edited.set("steps", Value(steps));
        std::ofstream(script_file, std::ios::binary) << Value(Value::Map{}).set("film", edited).json();
        StubTwin::cameras.clear();
        const auto [again, refilmed] = invoke("design.film", Value{}.set("fps", 10).set("seconds", 0.3));
        expect(eq(again, 0)) << refilmed.json();
        expect(refilmed.get("steps")->as_int() == 2 && refilmed.get("frames")->as_int() == 13) << "0.3 s and 1 s at 10 a second: " << refilmed.json();
        expect(fatal(StubTwin::cameras.size() == 9)) << "the last shot's frames through the camera, its first still the whole window";
        const Rect first_move = StubTwin::cameras.front(), landed = StubTwin::cameras.back();
        // Where it lands: on what the node draws in the person's window (the same design), with 16 px around it — the
        // window's shape, inside the window, as near as that fits. The text is stretched over its column: its words
        // are approached, not its box.
        const Rect node = h.runtime().ink_bounds(h.runtime().find("side/hello"));
        expect(h.runtime().drawn_bounds(h.runtime().find("side/hello")).width > 319 && node.width < 160) << "stretched, its words narrow: " << node.width;
        expect(std::abs(landed.width / landed.height - 320.0f / 240.0f) < 0.01f) << "the window's shape: " << landed.width << "x" << landed.height;
        expect(landed.x > -0.01f && landed.y > -0.01f && landed.x + landed.width < 320.01f && landed.y + landed.height < 240.01f) << "never past the window";
        expect(landed.x <= std::max(0.0f, node.x) + 0.5f && landed.y <= std::max(0.0f, node.y) + 0.5f && landed.x + landed.width >= node.x + node.width - 0.5f &&
               landed.y + landed.height >= node.y + node.height - 0.5f)
            << "the node in it";
        expect(std::abs(landed.width - (node.width + 32)) < 0.5f || std::abs(landed.height - (node.height + 32)) < 0.5f)
            << "as near as the node with its margin fits: " << landed.width << "x" << landed.height << " on " << node.width << "x" << node.height;
        expect(first_move.height < 240 && first_move.height > landed.height) << "moving from the whole window toward it, eased";
        expect(std::abs(StubTwin::cameras[6].width - landed.width) < 0.01f) << "arrived after 0.6 s, then still";
        const std::string kept = file_text(script_file);
        expect(kept.contains("\"keep\": false") && kept.contains("The end")) << "the edits kept when the script is written back";
        expect(file_text(out / "frames" / "00012.png") != file_text(out / "frames" / "00002.png")) << "the close-up differs from the whole window";

        // The participants' layer at work over the window while it films (D-437): none of it is in the film. The
        // same script filmed again, an agent's pointer on its way to a node, gives the same frames.
        const auto frames_of = [&] {
            std::vector<std::string> all;
            for (int at = 0; at < 13; ++at) all.push_back(file_text(out / "frames" / std::format("{:05}.png", at)));
            return all;
        };
        const std::vector<std::string> without = frames_of();
        h.runtime().set_slot_presented(agent_presence_slot, false);
        h.runtime().mount(agent_presence_slot, agent_presence({.id = "presence"}));
        h.settle();
        omui::agent::ProcessSession participant(h.runtime(), {.app = m.id, .default_actor = "agent:ada"});
        std::string said;
        participant.request(R"({"op":"point","subject":"ui","at":"side/hello"})", [&](std::string_view record) { said += record; });
        (void)h.step();
        (void)h.step();
        const std::string shown = h.svg().transform([](const auto& vectors) { return vectors.svg; }).value_or("");
        expect(shown.contains("agent:ada")) << "the layer draws the participant: " << said;
        Invocation again_call;
        again_call.args = Value{}.set("fps", 10).set("seconds", 0.3);
        again_call.actor = {"agent", "designer", {}};
        expect(eq(h.runtime().verbs().invoke("design.film", again_call).exit_code().value_or(-1), 0));
        expect(frames_of() == without) << "the layer is in no frame of the film";

        // The same script as the replay a release ships (G8): the steps it keeps, their words, times and texts.
        const auto [exported, replay_answer] = invoke("design.history.export", Value{}.set("seconds", 0.3));
        expect(eq(exported, 0) && replay_answer.get("steps")->as_int() == 2) << replay_answer.json();
        const auto replay = meng::agent::read_replay(file_text(dir / ".omui" / "design" / "main.replay.xdef.json"), "main.replay.xdef.json");
        expect(fatal(replay.has_value())) << (replay ? "" : replay.error());
        expect(eq(replay->subject, std::string("org.openmui.designer-film")) && eq(replay->steps.size(), std::size_t{2}));
        expect(replay->steps[0].caption.starts_with("1/3 · a film") && eq(replay->steps[0].seconds, 0.3) && eq(replay->steps[0].actor, std::string("agent:designer")))
            << replay->steps[0].caption;
        expect(eq(replay->steps[1].caption, std::string("The end")) && eq(replay->steps[1].seconds, 1.0) && replay->steps[1].texts.at("logic/side.stub").contains("\"three\""));
        expect(replay->steps[0].texts.at("logic/side.stub").contains("\"one\"")) << "each step the texts as they were then";
    };

    "a replay edited — steps reordered and cut, a caption, the pace — filmed as the page plays it: each frame the page's at that moment"_test = [] {
        const auto dir = scratch_dir("designer-replay-film");
        std::error_code error;
        std::filesystem::remove_all(dir / ".omui", error);
        const std::string doc = R"j({"omui": "0.1", "view": {"root": {"type": "column", "children": [
  {"type": "text", "id": "hello", "props": {"text": "one"}}]}}}
)j";
        write(dir / "logic" / "side.stub", doc);
        player::Manifest m;
        m.id = "org.openmui.designer-replay-film";
        m.base = dir;
        m.scripts = {{"stub", "logic/side.stub"}};
        Headless h(HeadlessOptions{.level = HeadlessLevel::pixels, .size = {320, 240}});
        player::Player p(h.runtime(), m, {stub()}, {.design = true, .twin = stub_twins(m)});
        expect(p.start().has_value());
        h.settle();
        const auto invoke = [&](std::string_view verb, Value args) {
            Invocation call;
            call.args = std::move(args);
            call.actor = {"agent", "designer", {}};
            const Envelope answer = h.runtime().verbs().invoke(verb, call);
            h.settle();
            return std::pair{answer.exit_code().value_or(-1), answer.data_value() ? *answer.data_value() : Value{answer.ndjson()}};
        };
        expect(eq(invoke("design.begin", Value{}.set("intent", "a replay")).first, 0));
        for (const std::string_view words : {"two", "three", "four"}) {
            std::string text = doc;
            text.replace(text.find("\"one\""), 5, std::format("\"{}\"", words));
            expect(eq(invoke("design.edit", Value{}.set("path", "logic/side.stub").set("text", text)).first, 0));
        }
        const auto [exported, answer] = invoke("design.history.export", Value{}.set("seconds", 0.5));
        expect(eq(exported, 0) && answer.get("steps")->as_int() == 4) << answer.json();
        const auto file = dir / ".omui" / "design" / "main.replay.xdef.json";
        auto replay = meng::agent::read_replay(file_text(file), "main.replay.xdef.json");
        expect(fatal(replay.has_value())) << (replay ? "" : replay.error());
        // Edited as the subject `replay` edits it: the last step first, the second cut, the first captioned and held
        // longer, the pace a little quicker.
        std::rotate(replay->steps.begin(), replay->steps.end() - 1, replay->steps.end());
        replay->steps.erase(replay->steps.begin() + 2);
        replay->steps[0].caption = "Where it ends";
        replay->steps[0].seconds = 0.8;
        for (auto& step : replay->steps) step.seconds *= 0.75;
        std::ofstream(file, std::ios::binary | std::ios::trunc) << meng::agent::write_replay(*replay);
        // Without a filmer the program films no replay, and says so; the player's main gives one as a root does.
        player::provide_replay_filmer(nullptr);
        const auto [unfilmed, why_not_filmed] = invoke("design.film", Value{}.set("replay", file.generic_string()).set("fps", 20));
        expect(unfilmed != 0 && why_not_filmed.json().contains("Replayer")) << why_not_filmed.json();
        player::provide_replay_filmer(&omui::film_replay);
        const auto [filmed, film] = invoke("design.film", Value{}.set("replay", file.generic_string()).set("fps", 20));
        expect(eq(filmed, 0)) << film.json();
        const auto frames = static_cast<std::size_t>(std::lround((0.8 + 0.5 + 0.5) * 0.75 * 20));
        expect(fatal(film.get("frames") && static_cast<std::size_t>(film.get("frames")->as_int()) == frames)) << film.json();
        const auto out = dir / ".omui" / "design" / "main.film";
        expect(file_text(out / "design.video.xdef.json").contains(std::format("\"frames\": {}", frames)));

        // The page: the application as it ships, its own Replayer playing the same file, its clock stepped by frames.
        StubTwin page(m, false);
        omui::generate::Replayer replayer(
            page.runtime(), *meng::agent::read_replay(file_text(file), "main.replay.xdef.json"),
            [&page](const std::map<std::string, std::string>& texts) -> std::expected<void, std::string> {
                if (auto shown = page.player().show(texts); !shown) return std::unexpected(shown.error().message);
                return {};
            },
            [&page] { (void)page.player().discard_edits(); });
        const double start = page.time().count();
        expect(fatal(replayer.play(1).has_value()));
        std::size_t same = 0;
        std::set<std::size_t> steps_seen;
        std::set<std::string> distinct;
        for (std::size_t index = 0; index < frames; ++index) {
            page.step(seconds(start + static_cast<double>(index + 1) / 20));
            if (replayer.step() != 0) steps_seen.insert(replayer.step());
            const auto png = page.png();
            expect(fatal(png.has_value()));
            const std::string drawn(png->begin(), png->end());
            same += drawn == file_text(out / "frames" / std::format("{:05}.png", index)) ? 1 : 0;
            distinct.insert(drawn);
        }
        expect(eq(same, frames)) << "every frame of the film is the page's at that moment";
        expect(steps_seen.size() == 3 && distinct.size() > 3) << steps_seen.size() << " steps, " << distinct.size() << " different frames: the steps and their presentation move";
        expect(eq(name_of(h, "side/hello"), std::string("four"))) << "what the person sees untouched";
    };

    "the design as a show: each kept step's beat measured in a twin, the timeline hanim's director makes of them, its rules the design's"_test = [] {
        const auto dir = scratch_dir("designer-show");
        std::error_code error;
        std::filesystem::remove_all(dir / ".omui", error);
        const std::string doc = R"j({"omui": "0.1", "view": {"root": {"type": "column", "children": [
  {"type": "text", "id": "hello", "props": {"text": "one"}}]}}}
)j";
        write(dir / "logic" / "side.stub", doc);
        player::Manifest m;
        m.id = "org.openmui.designer-show";
        m.base = dir;
        m.scripts = {{"stub", "logic/side.stub"}};
        Headless h(HeadlessOptions{.level = HeadlessLevel::pixels, .size = {320, 240}});
        player::Player p(h.runtime(), m, {stub()}, {.design = true, .twin = stub_twins(m)});
        expect(p.start().has_value());
        h.settle();
        const auto invoke = [&](std::string_view verb, Value args) {
            Invocation call;
            call.args = std::move(args);
            call.actor = {"agent", "designer", {}};
            const Envelope answer = h.runtime().verbs().invoke(verb, call);
            h.settle();
            return std::pair{answer.exit_code().value_or(-1), answer.data_value() ? *answer.data_value() : Value{answer.ndjson()}};
        };
        expect(eq(invoke("design.begin", Value{}.set("intent", "a show")).first, 0));
        std::string text = doc;
        text.replace(text.find("\"one\""), 5, "\"two\"");  // its words, in a small place
        expect(eq(invoke("design.edit", Value{}.set("path", "logic/side.stub").set("text", text)).first, 0));
        text.replace(text.rfind("}]}}}"), 5, R"j(},
  {"type": "text", "id": "more", "props": {"text": "a second line of words"}}]}}})j");  // a node added
        expect(eq(invoke("design.edit", Value{}.set("path", "logic/side.stub").set("text", text).set("say", "a second line")).first, 0));

        const auto [made, answer] = invoke("design.show", Value(Value::Map{}));
        expect(eq(made, 0)) << answer.json();
        expect(answer.get("beats") && answer.get("beats")->as_int() == 3 && answer.get("still")->as_int() == 0) << answer.json();
        expect(eq(std::string(answer.get("rules")->as_string()), std::string("defaults")));
        const auto file = dir / ".omui" / "design" / "film" / "main.show.timeline.xdef.json";
        const auto show = hanim::timeline::read_timeline(file_text(file), "main.show.timeline.xdef.json");
        expect(fatal(show.has_value())) << (show ? std::string() : show.error().front().text());
        expect(show->width == 320 && show->height == 240 && hanim::timeline::check(*show).empty());
        const auto& states = show->tracks.front();
        expect(fatal(states.name == "states" && states.clips.size() == 3));
        std::vector<std::string> names;
        for (const auto& clip : states.clips) names.push_back(clip.name);
        // The first step shows the page whole (added); then its words; then a node added.
        expect(names == std::vector<std::string>{"settle_in", "morph", "settle_in"}) << std::format("{}", names);
        expect(eq(states.clips[1].source, std::string("design:main#2")));
        expect(answer.get("moves")->as_int() >= 1) << "pushed in on the small change: " << answer.json();
        const auto& captions = *std::ranges::find(show->tracks, "captions", &hanim::timeline::Track::name);
        expect(eq(captions.clips.size(), std::size_t{3}) && captions.clips.back().name.contains("a second line")) << "each step's words";
        expect(eq(name_of(h, "side/hello"), std::string("two"))) << "what the person sees untouched";

        // The design's own rules, beside the script: read and followed.
        std::ofstream(dir / ".omui" / "design" / "film" / "main.direction.xdef.json", std::ios::binary)
            << R"({"$format": "direction@1", "direction": {"appear": "rise_in", "longest": 1.2}})";
        const auto [again, ruled] = invoke("design.show", Value(Value::Map{}));
        expect(eq(again, 0) && ruled.get("rules")->as_string().ends_with("main.direction.xdef.json")) << ruled.json();
        const auto ruled_show = hanim::timeline::read_timeline(file_text(file), "main.show.timeline.xdef.json");
        expect(fatal(ruled_show.has_value()));
        expect(eq(ruled_show->tracks.front().clips.front().name, std::string("rise_in")) &&
               ruled_show->tracks.front().clips.front().length <= mlibs::time::from_seconds(1.2))
            << "the design's rules";
        std::ofstream(dir / ".omui" / "design" / "film" / "main.direction.xdef.json", std::ios::binary) << R"({"$format": "direction@1", "direction": {"stil": 1}})";
        const auto [refused, why] = invoke("design.show", Value(Value::Map{}));
        expect(refused != 0 && why.json().contains("still")) << "a rule misspelt is refused with the right word: " << why.json();

        // A replay as a release ships it, measured as it is: its steps, every one kept; the timeline beside it.
        expect(eq(invoke("design.history.export", Value(Value::Map{})).first, 0));
        const auto replay_file = dir / ".omui" / "design" / "main.replay.xdef.json";
        const auto [replayed, from_replay] = invoke("design.show", Value{}.set("replay", generic_utf8(replay_file)));
        expect(eq(replayed, 0) && from_replay.get("beats")->as_int() == 3 && from_replay.get("rules")->as_string() == "defaults") << from_replay.json();
        expect(std::filesystem::exists(dir / ".omui" / "design" / "main.show.timeline.xdef.json")) << "beside the replay";
        // Paced: each step's time on screen its beat's length, written into the replay a page plays.
        const auto unpaced_replay = meng::agent::read_replay(file_text(replay_file), "main.replay.xdef.json");
        expect(fatal(unpaced_replay.has_value()));
        const auto [paced, paced_answer] = invoke("design.show", Value{}.set("replay", generic_utf8(replay_file)).set("pace", true));
        expect(eq(paced, 0) && paced_answer.get("paced")->as_bool(false)) << paced_answer.json();
        const auto paced_replay = meng::agent::read_replay(file_text(replay_file), "main.replay.xdef.json");
        expect(fatal(paced_replay.has_value() && paced_replay->steps.size() == 3));
        const Value::List& lengths = *paced_answer.get("lengths")->list();
        for (std::size_t index = 0; index < 3; ++index)
            expect(std::abs(paced_replay->steps[index].seconds - lengths[index].as_double()) < 0.001) << std::format("step {}: {}", index + 1, paced_replay->steps[index].seconds);
        expect(paced_replay->steps[0].texts == unpaced_replay->steps[0].texts && paced_replay->steps[2].caption == unpaced_replay->steps[2].caption) << "only the times change";
        const auto [unpaced, why_not] = invoke("design.show", Value{}.set("pace", true));
        expect(unpaced != 0 && why_not.json().contains("replay")) << "pacing names a replay";
    };

    "a motion expected and measured in a twin: how long it took, how far it sprang past — a fact against the person's words; fixed, it holds"_test = [] {
        const auto dir = scratch_dir("designer-motion");
        std::error_code error;
        std::filesystem::remove_all(dir / ".omui", error);
        const std::string springy = R"j({"omui": "0.1", "view": {"signals": {"open": {"type": "bool"}},
  "root": {"type": "column", "children": [
  {"type": "button", "id": "toggle", "props": {"text": "Plans"}, "on": {"activated": [{"set": "open", "expr": "!open"}]}},
  {"type": "box", "id": "card", "props": {"width": 120, "height": {"expr": "open ? 160 : 40"}, "background": "#38bdf8"},
   "animate": {"height": {"spring": {"stiffness": 300, "damping": 10}}}}]}}}
)j";
        write(dir / "logic" / "side.stub", springy);
        player::Manifest m;
        m.id = "org.openmui.designer-motion";
        m.base = dir;
        m.scripts = {{"stub", "logic/side.stub"}};
        Headless h(HeadlessOptions{.level = HeadlessLevel::pixels, .size = {320, 240}});
        player::Player p(h.runtime(), m, {stub()}, {.design = true, .twin = stub_twins(m)});
        expect(p.start().has_value());
        h.settle();
        const auto invoke = [&](std::string_view verb, Value args = Value(Value::Map{})) {
            Invocation call;
            call.args = std::move(args);
            call.actor = {"agent", "designer", {}};
            const Envelope answer = h.runtime().verbs().invoke(verb, call);
            h.settle();
            return std::pair{answer.exit_code().value_or(-1), answer.data_value() ? *answer.data_value() : Value{answer.ndjson()}};
        };
        const auto motion = [](double overshoot) {
            return Value{}
                .set("act", Value{}.set("node", "side/toggle").set("action", "activate"))
                .set("node", "side/card")
                .set("measure", "height")
                .set("within_ms", Value(Value::List{Value(50), Value(2500)}))
                .set("overshoot", overshoot);
        };
        expect(eq(invoke("design.expect", Value{}.set("say", "the card opens, a lively spring").set("motion", motion(0.6))).first, 0));
        expect(eq(invoke("design.expect", Value{}.set("say", "the card opens without springing past").set("motion", motion(0.05))).first, 0));
        const auto [checked, facts] = invoke("design.check");
        expect(eq(checked, 0)) << facts.json();
        const auto& results = *facts.get("results")->list();
        expect(results.size() == 2 && results[0].get("holds")->as_bool() && !results[1].get("holds")->as_bool()) << facts.json();
        const Value* measured = results[1].get("measured");
        expect(measured && measured->get("from")->as_double() < 41 && measured->get("to")->as_double() > 159) << facts.json();
        expect(measured && measured->get("overshoot")->as_double() > 0.2 && measured->get("settle_ms")->as_double() > 100) << facts.json();
        expect(results[1].get("why")->as_string().contains("more than 5%")) << results[1].get("why")->as_string();
        expect(eq(name_of(h, "side/toggle"), std::string("Plans"))) << "measured in a twin: the person's application untouched";
        // The fix the agent proposes — more damping — and the facts again.
        std::string calm = springy;
        const std::string_view lively = "\"damping\": 10";
        calm.replace(calm.find(lively), lively.size(), "\"damping\": 40");
        expect(eq(invoke("design.edit", Value{}.set("path", "logic/side.stub").set("text", calm)).first, 0));
        const auto again = invoke("design.check").second;
        expect(again.get("held") && again.get("held")->as_int() == 2) << again.json();
    };

    "a module a script imports: watched as the script is; edited and committed by design.edit like a script"_test = [] {
        const auto dir = scratch_dir("player-modules");
        const std::string one = R"j({"omui": "0.1", "view": {"root": {"type": "text", "props": {"text": "one"}}}})j";
        write(dir / "logic" / "main.stub", "the entry");
        write(dir / "logic" / "part.stub", one);
        ModuleLog log;
        const auto part = dir / "logic" / "part.stub";
        player::Language language{"stub", {".stub"}, [&](abi::OmuiRuntime rt) -> std::unique_ptr<player::Engine> { return std::make_unique<ModuleStub>(rt, part, log); }, {}, {}};
        player::Manifest m;
        m.id = "org.omui.player-modules";
        m.base = dir;
        m.scripts = {{"stub", "logic/main.stub"}};
        Headless h(HeadlessOptions{.size = {320, 240}});
        player::Player p(h.runtime(), m, {language}, {.design = true});
        expect(p.start().has_value());
        h.settle();
        expect(eq(name_of(h, "side"), std::string("one")));
        (void)p.poll();  // the module seen once
        // Saved on disk: its script runs again, told which module changed.
        write(part, R"j({"omui": "0.1", "view": {"root": {"type": "text", "props": {"text": "two"}}}})j");
        const auto reloaded = p.poll();
        expect(std::ranges::find(reloaded, std::string("logic/part.stub")) != reloaded.end()) << std::format("{} reloaded", reloaded.size());
        h.settle();
        expect(eq(name_of(h, "side"), std::string("two")));
        expect(!log.changes.empty() && log.changes.back() == "part.stub=(file)");
        // design.sources lists it; design.edit runs new text for it.
        Invocation call;
        call.actor = {"agent", "designer", {}};
        call.args = Value(Value::Map{});
        const auto sources = h.runtime().verbs().invoke("design.sources", call);
        expect(sources.ndjson().contains("\"imported_by\":\"logic/main.stub\"")) << sources.ndjson();
        call.args = Value{}.set("path", "logic/part.stub").set("text", R"j({"omui": "0.1", "view": {"root": {"type": "text", "props": {"text": "three"}}}})j");
        const auto edited = h.runtime().verbs().invoke("design.edit", call);
        expect(eq(edited.exit_code().value_or(-1), 0)) << edited.ndjson();
        expect(eq(name_of(h, "side"), std::string("three")));
        expect(edited.ndjson().contains("\"after\":\"three\"")) << edited.ndjson();
        // Committed: written to the module's file; the watcher does not run it again.
        call.args = Value(Value::Map{});
        const auto committed = h.runtime().verbs().invoke("design.commit", call);
        expect(eq(committed.exit_code().value_or(-1), 0)) << committed.ndjson();
        expect(file_text(part).contains("three"));
        const int runs = log.runs;
        expect(p.poll().empty() && log.runs == runs) << "committed text is not run twice";
        // The script edited and not committed, then the module saved under it: the script runs again with its
        // edit, not its file's text (red 183).
        call.args = Value{}.set("path", "logic/main.stub").set("text", "the entry, edited");
        const auto entry = h.runtime().verbs().invoke("design.edit", call);
        expect(eq(entry.exit_code().value_or(-1), 0)) << entry.ndjson();
        write(part, R"j({"omui": "0.1", "view": {"root": {"type": "text", "props": {"text": "four"}}}})j");
        const auto saved = p.poll();
        expect(std::ranges::find(saved, std::string("logic/part.stub")) != saved.end()) << std::format("{} reloaded", saved.size());
        h.settle();
        expect(eq(name_of(h, "side"), std::string("four")));
        expect(eq(log.script, std::string("the entry, edited")));
        call.args = Value(Value::Map{});
        expect(h.runtime().verbs().invoke("design.sources", call).ndjson().contains("\"edited\":true"));
    };

    "a design edit, seen over time: what it adds is written in — a middle state, then the same end as without the presentation"_test = [] {
        const auto page = [](bool cards) {
            std::string children = R"j({"type": "text", "id": "title", "props": {"text": "Subscriptions"}})j";
            if (cards)
                for (const auto* plan : {"Monthly", "Yearly"})
                    children += std::format(R"j(, {{"type": "box", "id": "{}", "props": {{"width": 120, "height": 44, "background": "#2563eb", "radius": 10}}}})j", plan);
            return std::format(R"j({{"omui": "0.1", "view": {{"root": {{"type": "column", "id": "page", "props": {{"padding": 16, "gap": 10}}, "children": [{}]}}}}}})j", children);
        };
        const auto dir = scratch_dir("player-design-film");
        write(dir / "logic" / "side.stub", page(false));
        player::Manifest m;
        m.id = "org.omui.player-design-film";
        m.base = dir;
        m.scripts = {{"stub", "logic/side.stub"}};
        Headless h(HeadlessOptions{.size = {240, 200}});
        player::Player p(h.runtime(), m, {stub()}, {.design = true});
        expect(p.start().has_value());
        h.settle();
        Invocation call;
        call.actor = {"agent", "designer", {}};
        call.args = Value{}.set("path", "logic/side.stub").set("text", page(true));
        expect(eq(h.runtime().verbs().invoke("design.edit", call).exit_code().value_or(-1), 0));
        // Nine moments over 0.8 s, side by side.
        std::vector<mrender::raster::Surface> frames;
        for (int index = 0; index < 9; ++index) {
            if (index) (void)h.advance(seconds(0.1));
            else (void)h.step();
            frames.push_back(h.pixels());
        }
        const auto differ = [](const mrender::raster::Surface& a, const mrender::raster::Surface& b) {
            for (int y = 0; y < a.height(); ++y)
                for (int x = 0; x < a.width(); ++x)
                    if (!(a.at(x, y) == b.at(x, y))) return true;
            return false;
        };
        expect(differ(frames[2], frames.front()) && differ(frames[2], frames.back())) << "a real middle state";
        // The end is the edit's own drawing: the same page mounted with no presentation.
        Headless plain(HeadlessOptions{.size = {240, 200}});
        const std::string end = page(true);
        expect(abi::omuiMount(abi::attach(plain.runtime(), "plain"), {"side", 4}, {end.data(), end.size()}) == abi::OMUI_SUCCESS);
        plain.settle();
        h.settle();
        expect(!differ(h.pixels(), plain.pixels())) << "the presentation ends where the edit draws, with nothing of the designer's over it (D-469)";
        // The strip, for the eye (README media are made from it).
        const int width = frames.front().width(), height = frames.front().height();
        std::vector<std::uint8_t> strip(static_cast<std::size_t>(width) * frames.size() * height * 4);
        for (std::size_t f = 0; f < frames.size(); ++f)
            for (int y = 0; y < height; ++y)
                std::memcpy(strip.data() + (static_cast<std::size_t>(y) * width * frames.size() + f * width) * 4, frames[f].row(y), static_cast<std::size_t>(width) * 4);
        const mlibs::image::View view{strip.data(), static_cast<int>(width * frames.size()), height, static_cast<int>(width * frames.size() * 4)};
        auto png = mlibs::image::encode_png(view);
        expect(png.has_value());
        if (png) std::ofstream(dir / "design-edit.strip.png", std::ios::binary).write(reinterpret_cast<const char*>(png->data()), static_cast<std::streamsize>(png->size()));
        std::println("design edit strip: {}", (dir / "design-edit.strip.png").string());
    };

    "an edit in its own frame; its act says what it changed and the participants' layer shows it — no frame added (D-283, D-434)"_test = [] {
        // The page; with an offer, a node the edit adds (it has no place until the edit is laid out).
        const auto page = [](std::string_view plan, std::string_view offer = {}) {
            const std::string added = offer.empty() ? std::string() : std::format(R"j(, {{"type": "text", "id": "offer", "props": {{"text": "{}"}}}})j", offer);
            return std::format(R"j({{"omui": "0.1", "view": {{"root": {{"type": "column", "id": "page", "props": {{"padding": 16, "gap": 10, "align": "start"}}, "children": [
                {{"type": "text", "id": "title", "props": {{"text": "Subscriptions"}}}}, {{"type": "text", "id": "plan", "props": {{"text": "{}"}}}}{}]}}}}}})j",
                               plan, added);
        };
        // The application in development mode, edited by an agent over its endpoint: the plain `invoke` of a
        // designer's verb is an act like any operation's.
        struct Run {
            Headless                    h{HeadlessOptions{.size = {240, 200}}};
            player::Player              p;
            omui::agent::ProcessSession session;
            std::string                 answered;  // the last answer, for a message
            Run(const player::Manifest& m, bool layer) : p(h.runtime(), m, {stub()}, {.design = true, .twin = stub_twins(m)}), session(h.runtime(), {.app = m.id, .default_actor = "agent:designer"}) {
                expect(p.start().has_value());
                if (layer) {
                    h.runtime().set_slot_presented(agent_presence_slot, false);
                    h.runtime().mount(agent_presence_slot, agent_presence({.id = "presence"}));
                }
                h.settle();
            }
            bool request(std::string_view line) {
                answered.clear();
                session.request(line, [&](std::string_view record) { answered += std::format("{}\n", record); });
                return answered.contains("\"exitCode\":0");
            }
            bool edit(const std::string& text) {
                return request(std::format(R"({{"op":"invoke","verb":"design.edit","args":{{"path":"logic/side.stub","text":{}}}}})", meng::agent::json_text(text)));
            }
            // A text of the page, by its own id wherever its slot put it.
            std::string path_of(std::string_view id) {
                for (const auto& node : h.tree().snapshot().nodes)
                    if (node.id.ends_with(std::format("/{}", id))) return node.id;
                return {};
            }
            std::vector<meng::agent::Act> acts() { return h.runtime().kernel_books().acts->read(0); }
            std::string svg() { return h.svg().transform([](const auto& vectors) { return vectors.svg; }).value_or(""); }
        };
        const auto frames_to_pixels = [&](bool layer) {
            const auto dir = scratch_dir(layer ? "design-act-shown" : "design-act-bare");
            write(dir / "logic" / "side.stub", page("Monthly"));
            player::Manifest m;
            m.id = "org.omui.design-act";
            m.base = dir;
            m.scripts = {{"stub", "logic/side.stub"}};
            Run run(m, layer);
            const std::string plan = run.path_of("plan");
            expect(fatal(!plan.empty()));
            const Rect inside = run.h.runtime().screen_bounds(run.h.runtime().find(plan));
            expect(fatal(inside.width > 4 && inside.height > 4)) << "the plan's text, found";
            const mrender::raster::Surface before = run.h.pixels();
            expect(run.edit(page("Yearly, 2 months free", "Two months free"))) << run.answered.substr(0, 900);
            const float scale = run.h.runtime().scale();
            for (int frame = 1; frame <= 30; ++frame) {
                (void)run.h.step();
                const mrender::raster::Surface& now = run.h.pixels();
                bool changed = false;
                for (int y = static_cast<int>((inside.y + 1) * scale); !changed && y < static_cast<int>((inside.y + inside.height - 1) * scale); ++y)
                    for (int x = static_cast<int>((inside.x + 1) * scale); x < static_cast<int>((inside.x + inside.width - 1) * scale); ++x)
                        if (!(now.at(x, y) == before.at(x, y))) {
                            changed = true;
                            break;
                        }
                if (!changed) continue;
                if (!layer) return frame;
                // The act: what the step's answer said it changed — the plan and the offer it added, on the interface.
                const std::string offer = run.path_of("offer");
                const auto acts = run.acts();
                expect(fatal(!acts.empty())) << "an act of the step";
                const meng::agent::Act& first = acts.back();
                const auto aims = [](const meng::agent::Act& act, const std::string& at) {
                    return std::ranges::any_of(act.targets, [&](const auto& target) { return target.subject == "ui" && target.at == at; });
                };
                expect(first.actor == "agent:designer" && first.kind == meng::agent::ActKind::insert) << meng::agent::act_kind_name(first.kind);
                expect(aims(first, plan) && aims(first, offer)) << "its places: the changed node and the added one, " << first.targets.size();
                (void)run.h.step();
                expect(run.svg().contains("agent:designer")) << "the layer draws it";
                expect(!run.h.runtime().valid(run.h.runtime().find("design-feedback"))) << "no ring of the designer's own";
                const auto notes = run.h.runtime().agent_notes();
                expect(std::ranges::any_of(notes, [](const AgentNote& note) { return note.actor == "agent:designer" && note.node.ends_with("plan"); }))
                    << "the maker's note at what it changed";
                // One node changed: a set of it. Its way back is the design's history, not an inverse of the interface.
                expect(run.edit(page("Yearly", "Two months free"))) << run.answered.substr(0, 900);
                const auto again = run.acts();
                expect(again.back().kind == meng::agent::ActKind::set && again.back().targets.size() == 1 && aims(again.back(), plan))
                    << meng::agent::act_kind_name(again.back().kind) << " of " << again.back().targets.size();
                const auto kept = run.h.runtime().kernel_books().changes->last_of("agent:designer");
                expect(kept.size() == 1 && kept.front().subject == "ui" && kept.front().undo.empty()) << "noted on the interface, with no inverse to take others' steps back with";
                // A step only tried changes nothing: no place in its act.
                const std::size_t changes = run.h.runtime().kernel_books().changes->last();
                expect(run.request(std::format(R"({{"op":"invoke","verb":"design.preview","args":{{"path":"logic/side.stub","text":{}}}}})", meng::agent::json_text(page("Weekly")))))
                    << run.answered.substr(0, 900);
                expect(eq(run.h.runtime().kernel_books().changes->last(), changes)) << "a preview is no change";
                return frame;
            }
            return -1;
        };
        const int bare = frames_to_pixels(false), shown = frames_to_pixels(true);
        std::println("    edit to pixels: {} frame(s) without the participants' layer, {} with it", bare, shown);
        expect(bare > 0 && eq(shown, bare)) << "no frame added";
    };

    "a demonstration as a test: the person's steps after design.handover saved as a scenario with what is expected, replayed on a fresh start"_test = [] {
        const auto dir = scratch_dir("player-scenario");
        write(dir / "ui" / "main.view.xdef.json", counter);
        write(dir / "ui" / "badge.view.xdef.json", badge_doc);
        player::Manifest m;
        m.id = "org.omui.player-scenario";
        m.base = dir;
        m.components = {"ui/badge.view.xdef.json"};
        m.views = {"ui/main.view.xdef.json"};
        const auto as_agent = [](Headless& h, std::string_view verb, Value args = Value(Value::Map{})) {
            Invocation call;
            call.args = std::move(args);
            call.actor = {"agent", "designer", {}};
            return h.runtime().verbs().invoke(verb, call);
        };
        {
            Headless h(HeadlessOptions{.size = {320, 240}});
            player::Player p(h.runtime(), m, {stub()}, {.design = true});
            expect(p.start().has_value());
            h.settle();
            expect(eq(as_agent(h, "design.handover").exit_code().value_or(-1), 0));
            Invocation person;  // the person, at the machine
            expect(eq(h.tree().act("main/inc", "activate", person).exit_code().value_or(-1), 0));
            h.settle();
            expect(eq(name_of(h, "main/n"), std::string("1 clicks")));
            (void)as_agent(h, "design.expect", Value{}.set("say", "one click counted").set("query", Value{}.set("id", "main/n").set("name", "1 clicks")));
            const auto saved = as_agent(h, "design.save_scenario", Value{}.set("name", "one-click"));
            expect(eq(saved.exit_code().value_or(-1), 0) && saved.ndjson().contains("\"steps\":1")) << saved.ndjson();
        }
        expect(file_text(dir / "tests" / "one-click.scenario.xdef.json").contains("\"node\":\"main/inc\""));
        // A fresh start: the count is 0 again, and the scenario brings it to what was expected.
        Headless h(HeadlessOptions{.size = {320, 240}});
        player::Player p(h.runtime(), m, {stub()}, {.design = true});
        expect(p.start().has_value());
        h.settle();
        expect(eq(name_of(h, "main/n"), std::string("0 clicks")));
        const auto replayed = as_agent(h, "design.replay", Value{}.set("name", "one-click"));
        expect(eq(replayed.exit_code().value_or(-1), 0) && replayed.ndjson().contains("\"held\":1") && replayed.ndjson().contains("\"of\":1")) << replayed.ndjson();
    };
    "a change followed is shown place by place: what an agent is answered and what it captures are as if shown at once (F9)"_test = [] {
        App at_once("design-at-once", lines_page("before")), followed("design-followed", lines_page("before"));
        followed.followed();
        const Envelope plain = at_once.whole(lines_page("after", 6)), shown = followed.whole(lines_page("after", 6));
        expect(eq(plain.exit_code().value_or(-1), 0) && eq(shown.exit_code().value_or(-1), 0)) << plain.ndjson() << shown.ndjson();
        // All but the times: how long it took, and the commit's name, which is of its text with the time in it.
        const auto but_times = [](const Envelope& answer) {
            Value data = *answer.data_value();
            data.set("took_ms", 0).set("commit", "");
            return data.json();
        };
        expect(eq(but_times(plain), but_times(shown)));
        (void)at_once.h->step();
        (void)followed.h->step();
        expect(eq(at_once.waiting(), std::size_t{0}));
        expect(followed.waiting() >= 4) << followed.waiting();
        (void)at_once.h->advance(seconds(1));  // its added line written in
        (void)followed.h->step();
        const auto captured = [](App& app) { return app.h->png().value_or(std::vector<std::uint8_t>{}); };
        expect(captured(at_once) == captured(followed)) << "a capture is the newest, whole";
        for (const std::string_view id : {"side/l5", "side/l6"}) expect(eq(followed.told(id), at_once.told(id))) << id;
        const Rect last = at_once.h->bounds("side/l5");
        expect(followed.band(last) != at_once.band(last)) << "the person still sees it as it was";
        const Value changes = *followed.verb("design.changes").data_value();
        expect(changes.get("unshown") && changes.get("unshown")->get("places")->as_int() >= 4) << changes.json();
        (void)followed.h->advance(seconds(10));
        expect(eq(followed.waiting(), std::size_t{0}));
        const Rect whole{0, 0, 320, 240};
        expect(followed.band(whole) == at_once.band(whole)) << "and at the end both show the same";
        // When each was seen, for a record of the work (D-487): told once.
        const auto seen = followed.h->runtime().take_shown_places();
        expect(seen.size() >= 4 && at_once.h->runtime().take_shown_places().empty()) << seen.size();
        expect(std::ranges::all_of(seen, [](const auto& one) { return one.made <= one.began && one.began < one.ended && one.place.starts_with("side/") && !one.who.empty(); }));
        expect(followed.h->runtime().take_shown_places().empty()) << "told once";
    };

    "two change something between two frames: each place is shown as its own author's"_test = [] {
        App app("design-two", lines_page("before"));
        app.followed();
        const auto line = [&](std::string_view agent, int number) {
            const auto of = [&](std::string_view word) { return std::format("\"text\": \"{} {}\"", word, number); };
            const Envelope answer = app.verb("design.edit", Value{}.set("path", "logic/side.stub").set("find", of("before")).set("put", of("after")), agent);
            expect(eq(answer.exit_code().value_or(-1), 0)) << answer.ndjson();
        };
        line("ada", 1);
        line("ben", 5);
        (void)app.h->advance(seconds(10));
        std::map<std::string, std::string> whose;
        for (const auto& shown : app.h->runtime().take_shown_places()) whose[shown.place] = shown.who;
        expect(eq(whose["side/l1"], std::string("agent:ada")) && eq(whose["side/l5"], std::string("agent:ben"))) << whose["side/l1"] << whose["side/l5"];
    };

    "an element that became another kind of its name, followed: one is shown there in the end, and nothing of what it was"_test = [] {
        const std::string button = R"j({"type": "button", "id": "inc", "props": {"text": "+1"}, "on": {"activated": [{"set": "count", "expr": "count + 1"}]}})j";
        std::string other = press_page(true);
        const auto place = other.find(button);
        expect(fatal(place != std::string::npos)) << other;
        other.replace(place, button.size(), R"j({"type": "text", "id": "inc", "props": {"text": "counted elsewhere"}})j");
        App at_once("kind-at-once", press_page(true)), followed("kind-followed", press_page(true));
        followed.followed();
        for (const std::string& page : {other, press_page(true), other}) {
            expect(eq(at_once.whole(page).exit_code().value_or(-1), 0) && eq(followed.whole(page).exit_code().value_or(-1), 0));
            (void)at_once.h->step();
            (void)followed.h->step();
        }
        (void)at_once.h->advance(seconds(10));
        (void)followed.h->advance(seconds(10));
        expect(eq(followed.waiting(), std::size_t{0}));
        const Rect whole{0, 0, 320, 240};
        expect(followed.band(whole) == at_once.band(whole)) << "both show the same";
    };

    "a place the person points at is there within 1.2 s, one pressed within 0.2 s; what nobody needs waits its turn (F8)"_test = [] {
        App at_once("design-need-at-once", lines_page("before")), alone("design-need-alone", lines_page("before")),
            pointed("design-need-pointed", lines_page("before")), pressed("design-need-pressed", lines_page("before"));
        for (App* app : {&alone, &pointed, &pressed}) app->followed();
        for (App* app : {&at_once, &alone, &pointed, &pressed}) {
            (void)app->whole(lines_page("after"));
            (void)app->h->step();
        }
        const Rect last = pointed.h->bounds("side/l5");
        pointed.h->move(App::middle(last));
        (void)alone.h->step();
        (void)pointed.h->advance(seconds(1.2));
        (void)alone.h->advance(seconds(1.2));
        (void)at_once.h->advance(seconds(1.2));
        expect(pointed.band(last) == at_once.band(last)) << "pointed at";
        expect(alone.band(last) != at_once.band(last)) << "nobody there: it waits";
        pressed.h->click(App::middle(last));
        (void)pressed.h->advance(seconds(0.2));
        expect(pressed.band(last) == at_once.band(last)) << "pressed";
        (void)alone.h->advance(seconds(10));
        expect(eq(alone.waiting(), std::size_t{0}));
        expect(alone.verb("design.pace", Value{}.set("newest", true)).exit_code().value_or(-1) == 0);
    };

    "newest now: all that waits is one transition, within a second"_test = [] {
        App app("design-newest", lines_page("before")), at_once("design-newest-at-once", lines_page("before"));
        app.followed();
        (void)app.whole(lines_page("after"));
        (void)at_once.whole(lines_page("after"));
        (void)app.h->step();
        expect(app.waiting() >= 4);
        expect(app.verb("design.pace", Value{}.set("newest", true)).exit_code().value_or(-1) == 0);
        (void)app.h->advance(seconds(1.1));
        (void)at_once.h->advance(seconds(1.1));
        expect(eq(app.waiting(), std::size_t{0}));
        const Rect whole{0, 0, 320, 240};
        expect(app.band(whole) == at_once.band(whole));
    };

    "a press is taken by the element drawn under it, on the newest version; one that is gone is not carried out"_test = [] {
        App app("design-press", press_page(false)), at_once("design-press-at-once", press_page(false)),
            another("design-press-another", press_page(false));
        app.followed();
        another.followed();
        const Point where = App::middle(app.h->bounds("side/inc"));
        for (App* each : {&app, &at_once, &another}) {
            expect(eq(each->whole(press_page(true)).exit_code().value_or(-1), 0));
            (void)each->h->step();
        }
        expect(App::middle(at_once.h->bounds("side/inc")).y > where.y + 8) << at_once.told("side/inc") << where.y << app.told("side/inc");
        expect(app.waiting() >= 1);
        app.h->click(where);
        at_once.h->click(where);
        another.h->runtime().set_input_actor(Actor{"agent", "ben", {}});
        another.h->click(where);  // an agent reads the newest, where the line above is
        another.h->settle();
        app.h->settle();
        at_once.h->settle();
        expect(eq(app.h->text("side/n"), std::string("1 clicks"))) << "the button was drawn there";
        expect(eq(at_once.h->text("side/n"), std::string("0 clicks"))) << "shown at once, the line above it is there";
        expect(eq(another.h->text("side/n"), std::string("0 clicks"))) << "another participant presses on the newest";

        const Point there = App::middle(app.h->bounds("side/inc"));
        expect(eq(app.whole(press_page(true, false), "the count is kept elsewhere now").exit_code().value_or(-1), 0));
        (void)app.h->step();
        const std::string before = app.h->text("side/n");
        app.h->click(there);
        app.h->settle();
        expect(eq(app.h->text("side/n"), before)) << "nothing is carried out";
        expect(std::ranges::any_of(app.h->runtime().agent_notes(),
                                   [](const AgentNote& note) { return note.text == "the count is kept elsewhere now"; }))
            << "and it says why, where it was";
    };

    "design.steps: all tried first, one that does not hold refuses all; then a commit each (D-471)"_test = [] {
        App app("design-steps", lines_page("before"));
        app.followed();
        const auto stretch = [](std::string_view say, std::string_view find, std::string_view put) {
            return Value{}.set("say", say).set("edit", Value{}.set("path", "logic/side.stub").set("find", find).set("put", put));
        };
        const std::string before = app.p->text("logic/side.stub").value_or("");
        const Envelope refused = app.verb("design.steps", Value{}.set("steps", Value(Value::List{stretch("first", "before 1", "one"),
                                                                                                stretch("second", "not there", "two")})));
        expect(refused.exit_code().value_or(-1) != 0 && refused.ndjson().contains("step 2")) << refused.ndjson();
        expect(eq(app.p->text("logic/side.stub").value_or(""), before)) << "nothing was changed";
        const Envelope done = app.verb("design.steps", Value{}.set("steps", Value(Value::List{stretch("first", "before 1", "one"),
                                                                                             stretch("second", "before 2", "two")})));
        expect(fatal(eq(done.exit_code().value_or(-1), 0))) << done.ndjson();
        expect(eq(done.data_value()->get("steps")->list()->size(), std::size_t{2})) << done.ndjson();
        expect(app.p->text("logic/side.stub").value_or("").contains("one") && app.h->text("side/l2") == "two");
        const Value changes = *app.verb("design.changes").data_value();
        expect(fatal(eq(changes.get("steps")->list()->size(), std::size_t{2}))) << changes.json();
        const Value& one = changes.get("steps")->list()->front();
        expect(one.get("say")->as_string() == "first" && !one.get("commit")->is_null()) << one.json();
    };

    "a frame with 200 places waiting and none of them moving costs under 0.2 ms; a moving beat is measured"_test = [] {
        App app("design-many", lines_page("before", 200), {320, 6000});  // all of them on screen
        app.followed();
        // The middle one of `count` frames, in milliseconds.
        const auto frame = [&](int count) {
            std::vector<double> times;
            for (int i = 0; i < count; ++i) {
                const auto from = std::chrono::steady_clock::now();
                (void)app.h->step();
                times.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
            }
            std::ranges::sort(times);
            return times[times.size() / 2];
        };
        const double rest = frame(30);
        (void)app.whole(lines_page("after", 200));
        (void)app.h->step();
        const double moving = frame(15);
        (void)app.h->advance(seconds(0.5));  // the first beat done, the next a second off
        const std::size_t waited = app.waiting();
        const double waiting = frame(15);
        std::println("a frame at rest {:.3f} ms, with {} places waiting {:.3f} ms, while the first beat of them moves {:.3f} ms", rest, waited,
                     waiting, moving);
        expect(waited >= 100) << waited;
        expect(waiting <= 0.2) << waiting;
    };
}};
