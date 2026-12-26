// The palette of commands from any catalog and keymap@1: every operation of a catalog a command that runs with its
// arguments (by an agent as data, by a person at the field asked one by one), found by words, shown with its keys;
// key bindings as data that read to the same bytes, say where they are wrong and report their conflicts.
import std;
import mlibs.text.harfbuzz;

import omui.ui.base;
import omui.ui.palette;
import meng.agent.control;
import omui.host.headless;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;
namespace cx = meng::agent::control;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

// A catalog as a product writes it (`<product>.ops.xdef.ts`, generated): one of each shape of operation.
constexpr std::array<cx::Parameter, 2> set_ease_params{{{"key", "integer", "which key", false, {}}, {"ease", "string", "hanim's text of the easing", false, {}}}};
constexpr std::array<cx::Parameter, 1> seek_params{{{"time", "seconds", "where to", false, {}}}};
constexpr std::array<cx::Parameter, 2> toggle_params{{{"on", "bool", "whether", false, {}}, {"note", "string", "why", true, {}}}};
constexpr std::array<cx::Parameter, 2> export_params{{{"format", "string", "the file kind", false, "png svg"}, {"path", "string", "where", false, {}}}};
constexpr std::array<cx::Parameter, 1> delete_params{{{"name", "string", "what", false, {}}}};
constexpr std::array<cx::Parameter, 1> publish_params{{{"payload", "json", "what goes out", false, {}}}};
constexpr std::array<cx::Parameter, 1> scale_params{{{"factor", "number", "by how much", false, {}}}};

constexpr std::array<cx::CatalogEntry, 9> catalog{{
    {{"demo.status", openas::Effect::read}, "How the demo is", {}, "", cx::Cost::instant, "", false, false, false, {}, "state health", {}, false},
    {{"demo.set_ease", openas::Effect::reversible}, "Sets the easing after a key", set_ease_params, "", cx::Cost::instant, "set it back", false, true, false, {}, "curve bezier", {}, false},
    {{"demo.seek", openas::Effect::reversible}, "Moves the playhead", seek_params, "", cx::Cost::instant, "seek back", false, true, false, {}, "time", {}, false},
    {{"demo.toggle", openas::Effect::reversible}, "Turns something on or off", toggle_params, "", cx::Cost::instant, "toggle back", false, true, false, {}, "", {}, false},
    {{"demo.export", openas::Effect::reversible}, "Writes the picture to a file", export_params, "", cx::Cost::bounded, "delete the file", false, false, false, {}, "save render", {}, false},
    {{"demo.delete", openas::Effect::irreversible}, "Deletes a thing for good", delete_params, "", cx::Cost::instant, "", false, false, false, {}, "remove", {}, false},
    {{"demo.publish", openas::Effect::external}, "Sends it out of the machine", publish_params, "", cx::Cost::heavy, "", false, false, false, {}, "upload", {}, false},
    {{"demo.scale", openas::Effect::reversible}, "Scales the view", scale_params, "", cx::Cost::instant, "scale back", false, true, false, {}, "zoom", {}, false},
    {{"demo.unlock", openas::Effect::read, true}, "Asks the person at the machine", {}, "", cx::Cost::instant, "", false, false, false, {}, "", {}, false},
}};

struct Recorder {
    std::vector<palette::Call> calls;
    palette::Runner runner() {
        return [this](const palette::Call& call) {
            calls.push_back(call);
            if (call.operation == "demo.seek" && call.args.get("time") && call.args.get("time")->as_double() < 0) return palette::Outcome{false, "time is not before the start: try 0", {}};
            return palette::Outcome{true, "did " + call.operation, Value{}.set("operation", call.operation)};
        };
    }
};

// The arguments a command is given, typed as its parameters say, and the words a person types for them.
Value arguments_for(const palette::Command& command) {
    Value args{Value::Map{}};
    for (const palette::Param& param : command.params) {
        if (param.optional) continue;
        if (param.type == "integer") args.set(param.name, std::int64_t{3});
        else if (param.type == "bool") args.set(param.name, true);
        else if (param.type == "number" || param.type == "seconds") args.set(param.name, 1.5);
        else if (param.type == "json") args.set(param.name, Value{}.set("a", 1));
        else args.set(param.name, param.values.empty() ? std::string("value-") + param.name : param.values.back());
    }
    return args;
}

std::vector<std::string> words_for(const palette::Command& command) {
    std::vector<std::string> words;
    for (const palette::Param& param : command.params) {
        if (param.optional) continue;
        if (param.type == "integer") words.emplace_back("3");
        else if (param.type == "bool") words.emplace_back("yes");
        else if (param.type == "number" || param.type == "seconds") words.emplace_back("1.5");
        else if (param.type == "json") words.emplace_back("{\"a\":1}");
        else words.push_back(param.values.empty() ? std::string("value-") + param.name : param.values.back());
    }
    return words;
}

// (What a chord does in a box of commands' keys.)
struct Chords {
    Headless h{[] {
        HeadlessOptions options;
        options.size = {320, 200};
        options.fonts = &fonts();
        return options;
    }()};
    std::vector<std::string> ran, asked;
    Chords(std::string_view set, std::string_view map, Prop<std::vector<std::string>> scopes) {
        h.mount("main", command_keys({.id = "keys", .keymap = std::string(map), .scopes = std::move(scopes), .set = std::string(set),
                                      .on_asked = [this](std::string command) { asked.push_back(command); },
                                      .on_ran = [this](std::string command, bool ok, std::string) { ran.push_back((ok ? "" : "!") + command); }},
                                     {search_box({.id = "words"}), box({.id = "rest", .grow = 1})}));
        h.settle();
    }
};

struct Stage {
    Headless h;
    explicit Stage(std::string_view set, std::string_view map = {}) : h([] {
        HeadlessOptions options;
        options.size = {640, 480};
        options.fonts = &fonts();
        return options;
    }()) {
        Element e = catalog_palette({.id = "commands", .keymap = std::string(map), .set = std::string(set)});
        h.mount("main", std::move(e));
        h.step();
    }
    bool act(std::string_view path, std::string_view action, Value args = {}, std::string answer = {}) {
        Invocation c;
        c.actor = {"agent", "test", {}};
        c.args = std::move(args);
        c.answer = std::move(answer);
        return h.tree().act(path, action, c).exit_code() == std::optional<int>(0);
    }
    std::string failure(std::string_view path, std::string_view action, Value args = {}, std::string answer = {}) {
        Invocation c;
        c.actor = {"agent", "test", {}};
        c.args = std::move(args);
        c.answer = std::move(answer);
        const Envelope answer_given = h.tree().act(path, action, c);
        if (answer_given.exit_code() == std::optional<int>(0)) return {};
        for (const auto& record : answer_given.records())
            if (record.kind == spec::RecordKind::error) return record.json();
        return "failed";
    }
    CatalogPalette& palette_node() { return *h.runtime().component<CatalogPalette>(h.runtime().find("main")); }
    std::optional<spec::SemanticNode> node(std::string_view id) {
        for (const auto& n : h.tree().snapshot({}).nodes)
            if (n.id == id) return n;
        return std::nullopt;
    }
    // A person opens it: its field takes the words.
    bool open() {
        if (!act("main", "show")) return false;
        // Their focus is in it as it opens (the agent's `show` here put only the agent's there, D-419).
        if (const NodeId field = h.runtime().find("main/field"); h.runtime().valid(field)) h.runtime().focus(field);
        h.settle();
        return true;
    }
    void type(std::string_view text) { h.type(text); }
    void enter() { h.key(Key::enter); }
    void escape() { h.key(Key::escape); }
    void wait(seconds time) { h.advance(time); }
};

bool close(const Value& a, const Value& b) { return a.json() == b.json(); }

constexpr std::string_view workbench_keys = R"({"$format":"keymap@1","keymap":{"name":"workbench","bindings":[{"keys":"Mod+Shift+P","command":"demo.status","doc":"Show the state."},{"keys":"Mod+Z","command":"demo.seek","when":"editor"},{"keys":"Alt+Down","command":"demo.scale"}]}}
)";

const Actor person{"person", "user", {}};

}  // namespace

static UTest cases{"ui.palette", [] {

    "every operation of a catalog is a command: its name, summary, parameters, effect and words; a name two sets share is told by its source"_test = [] {
        palette::CommandSet set;
        Recorder recorder;
        set.add_catalog("demo", catalog, recorder.runner());
        expect(set.commands().size() == catalog.size()) << "one each";
        const palette::Command* export_to = set.find("demo.export");
        expect(export_to && export_to->title == "Writes the picture to a file" && export_to->params.size() == 2 && export_to->params[0].values == std::vector<std::string>{"png", "svg"} && export_to->keywords == "save render" && export_to->effect == Effect::reversible) << "its catalog's words";
        expect(set.find("demo.delete")->asks() && set.find("demo.publish")->asks() && !set.find("demo.status")->asks()) << "what cannot be taken back or reaches outside asks";
        expect(set.find("demo.toggle")->params[1].optional && set.find("demo.unlock")->person) << "optional and the person's";
        set.add_catalog("other", std::span(catalog).first(1), recorder.runner());
        expect(set.find("other.demo.status") != nullptr && set.find("demo.status") != nullptr) << "the same name in two sets: the second with its source";
        set.remove("other");
        expect(set.find("other.demo.status") == nullptr && set.commands().size() == catalog.size());
    };

    "found by words: the name, the summary or the catalog's own words, every word, those that begin with the first word first"_test = [] {
        palette::CommandSet set;
        Recorder recorder;
        set.add_catalog("demo", catalog, recorder.runner());
        const auto ids = [&](std::string_view words) {
            std::vector<std::string> out;
            for (const palette::Command* command : set.match(words)) out.push_back(command->id);
            return out;
        };
        expect(ids("").size() == catalog.size() && ids("").front() == "demo.unlock") << "no words: all, the person's own first";
        expect(ids("bezier") == std::vector<std::string>{"demo.set_ease"}) << "a word of the catalog's";
        expect(ids("scales view") == std::vector<std::string>{"demo.scale"}) << "words of the summary";
        expect(ids("playhead moves") == std::vector<std::string>{"demo.seek"} && ids("nothing at all").empty());
        expect(ids("sets the") == std::vector<std::string>{"demo.set_ease"} && ids("se").size() >= 3 && (ids("se").front() == "demo.publish" || ids("se").front() == "demo.set_ease")) << "those whose summary begins with the first word first";
        expect(ids("SAVE") == std::vector<std::string>{"demo.export"}) << "whatever the case";
    };

    "arguments are checked before a runner is given them: missing, of the wrong type, outside a closed set; what asks runs only when answered"_test = [] {
        palette::CommandSet set;
        Recorder recorder;
        set.add_catalog("demo", catalog, recorder.runner());
        const auto missing = set.run(*set.find("demo.set_ease"), Value{}.set("key", 1), "", person);
        expect(!missing.ok && missing.text.contains("needs `ease`") && missing.text.contains("hanim's text")) << missing.text;
        const auto wrong = set.run(*set.find("demo.set_ease"), Value{}.set("key", "one").set("ease", "linear"), "", person);
        expect(!wrong.ok && wrong.text.contains("`key` of `demo.set_ease` is string, not integer")) << wrong.text;
        const auto word = set.run(*set.find("demo.export"), Value{}.set("format", "gif").set("path", "a"), "", person);
        expect(!word.ok && word.text.contains("takes png, svg, not `gif`")) << word.text;
        const auto asks = set.run(*set.find("demo.delete"), Value{}.set("name", "x"), "", person);
        expect(!asks.ok && asks.text.contains("cannot be taken back") && asks.text.contains("\"yes\"")) << asks.text;
        expect(recorder.calls.empty()) << "none reached the runner";
        expect(set.run(*set.find("demo.delete"), Value{}.set("name", "x"), "yes", person).ok && recorder.calls.size() == 1 && recorder.calls[0].answer == "yes") << "answered, it runs";
        expect(set.run(*set.find("demo.toggle"), Value{}.set("on", false), "", person).ok) << "an optional one left out";
        const auto refused = set.run(*set.find("demo.seek"), Value{}.set("time", -1.0), "", person);
        expect(!refused.ok && refused.text.contains("try 0")) << "what the runner refuses is said as it said it";
        const palette::Param seconds{"time", "seconds", "", {}, false}, flag{"on", "bool", "", {}, false}, whole{"key", "integer", "", {}, false}, words{"format", "string", "", {"png", "svg"}, false}, json{"payload", "json", "", {}, false};
        expect(close(*palette::read_argument(seconds, " 2.5 "), Value(2.5)) && !palette::read_argument(seconds, "soon") && !palette::read_argument(seconds, ""));
        expect(close(*palette::read_argument(flag, "Yes"), Value(true)) && close(*palette::read_argument(flag, "off"), Value(false)) && !palette::read_argument(flag, "maybe"));
        expect(close(*palette::read_argument(whole, "42"), Value(std::int64_t{42})) && !palette::read_argument(whole, "4.2"));
        expect(close(*palette::read_argument(words, "SVG"), Value("svg")) && !palette::read_argument(words, "gif") && palette::read_argument(words, "gif").error().contains("png, svg"));
        expect(close(*palette::read_argument(json, "{\"a\": [1, true, \"x\"]}"), Value{}.set("a", Value::List{Value(std::int64_t{1}), Value(true), Value("x")})) && !palette::read_argument(json, "{"));
    };

    "every operation of the catalog is run from the palette by an agent: by its id with its arguments as data, what asks answered"_test = [] {
        Recorder recorder;
        palette::command_set("agent-run").add_catalog("demo", catalog, recorder.runner());
        Stage stage("agent-run");
        std::vector<std::string> told;
        std::size_t ran = 0;
        for (const palette::Command& command : palette::command_set("agent-run").commands()) {
            const Value args = arguments_for(command);
            const std::size_t before = recorder.calls.size();
            if (command.person) {  // the person's: refused to an agent, with the way out, and the runner is given nothing
                expect(stage.failure("main", "run", Value{}.set("command", command.id).set("args", args)).contains("person")) << command.id;
                expect(recorder.calls.size() == before) << command.id;
                continue;
            }
            const bool ok = command.asks() ? stage.act("main", "run_confirmed", Value{}.set("command", command.id).set("args", args), "yes") : stage.act("main", "run", Value{}.set("command", command.id).set("args", args));
            expect(ok) << command.id << " did not run";
            expect(recorder.calls.size() == before + 1) << "one call for " << command.id << ", not " << recorder.calls.size() - before;
            if (!ok || recorder.calls.size() != before + 1) continue;
            ++ran;
            const palette::Call& call = recorder.calls.back();
            expect(call.operation == command.operation && call.source == "demo" && close(call.args, args) && call.answer == (command.asks() ? "yes" : "")) << "the runner was given what was sent: " << command.id;
        }
        expect(ran == catalog.size() - 1) << "every one of " << catalog.size() << " ran but the person's";
        expect(stage.failure("main", "run", Value{}.set("command", "demo.delete").set("args", Value{}.set("name", "x"))).contains("run_confirmed")) << "what asks is run_confirmed's, and the way out is said";
        expect(stage.failure("main", "run", Value{}.set("command", "demo.nothing").set("args", Value{})).contains("the commands are demo.status")) << "an unknown command lists the commands";
        expect(stage.failure("main", "run", Value{}.set("command", "demo.set_ease").set("args", Value{}.set("key", 1))).contains("needs `ease`")) << "and a missing argument is named";
        expect(stage.failure("main", "run_confirmed", Value{}.set("command", "demo.delete").set("args", Value{}.set("name", "x"))).contains("answer")) << "run_confirmed itself wants the answer";
    };

    "every operation of the catalog is run by a person at the field: found by typing its name, its arguments asked for one by one, a last Enter for what asks"_test = [] {
        Recorder recorder;
        palette::command_set("person-run").add_catalog("demo", catalog, recorder.runner());
        Stage stage("person-run");
        std::size_t ran = 0;
        for (const palette::Command& command : palette::command_set("person-run").commands()) {
            expect(stage.open()) << "opened";
            stage.type(command.operation);
            expect(stage.palette_node().listed() == std::vector<std::string>{command.id}) << "found by its name: " << command.id;
            const std::size_t before = recorder.calls.size();
            stage.enter();
            for (const palette::Param& param : command.params) {
                expect(stage.palette_node().step() == CatalogPalette::Step::asking) << "asking for an argument of " << command.id;
                if (!param.optional) stage.type(words_for(command)[static_cast<std::size_t>(std::ranges::count_if(std::span(command.params).first(static_cast<std::size_t>(&param - command.params.data())), [](const palette::Param& before) { return !before.optional; }))]);
                stage.enter();  // an optional one is skipped by Enter
            }
            if (command.asks()) {
                expect(stage.palette_node().step() == CatalogPalette::Step::confirming && recorder.calls.size() == before) << "a last Enter for " << command.id;
                stage.enter();
            }
            if (recorder.calls.size() != before + 1) {
                expect(false) << "did not run: " << command.id << " " << stage.palette_node().outcome();
                stage.act("main", "dismiss");
                continue;
            }
            ++ran;
            const palette::Call& call = recorder.calls.back();
            expect(call.operation == command.operation && close(call.args, arguments_for(command)) && call.answer == (command.asks() ? "yes" : "")) << "the same call as an agent's: " << command.id;
            expect(!stage.palette_node().props.open) << "the palette closes";
        }
        expect(ran == catalog.size()) << "every one of " << catalog.size();
    };

    "at the field: a word outside a closed set or a number that is not one is said and asked again; Escape goes back; Enter on a closed set's word takes it"_test = [] {
        Recorder recorder;
        palette::command_set("asking").add_catalog("demo", catalog, recorder.runner());
        Stage stage("asking");
        expect(stage.open());
        stage.type("demo.export");
        stage.enter();
        expect(stage.palette_node().listed() == std::vector<std::string>{"png", "svg"}) << "a closed set's words are listed";
        stage.type("gif");
        stage.enter();
        expect(stage.palette_node().outcome().contains("takes png, svg") && stage.palette_node().step() == CatalogPalette::Step::asking) << stage.palette_node().outcome();
        // One control, one participant (D-419): the person typed into the palette a moment ago, so an agent's action on
        // it waits out that second.
        stage.wait(seconds(1.1));
        expect(stage.act("main", "next")) << "choose the second word";
        expect(stage.act("main", "reply", Value{}.set("text", ""))) << "nothing typed: the chosen word";
        stage.type("out.svg");
        stage.enter();
        expect(recorder.calls.size() == 1 && recorder.calls[0].args.get("format")->as_string() == "svg" && recorder.calls[0].args.get("path")->as_string() == "out.svg") << "the chosen word, then the typed path: " << stage.palette_node().outcome() << " step " << static_cast<int>(stage.palette_node().step()) << " calls " << recorder.calls.size() << (recorder.calls.empty() ? std::string{} : " args " + recorder.calls[0].args.json());
        expect(stage.open());
        stage.type("demo.seek");
        stage.enter();
        stage.type("soon");
        stage.enter();
        expect(stage.palette_node().outcome().contains("is a number")) << stage.palette_node().outcome();
        stage.escape();
        expect(stage.palette_node().step() == CatalogPalette::Step::choosing && stage.palette_node().props.open) << "Escape: back to the commands: " << stage.palette_node().outcome() << " step " << static_cast<int>(stage.palette_node().step()) << " open " << stage.palette_node().props.open;
        stage.escape();
        expect(!stage.palette_node().props.open) << "and again: closed";
        stage.h.settle();
        expect(!stage.h.runtime().valid(stage.h.runtime().focused())) << "no focus is left in what is closed: " << stage.h.runtime().path(stage.h.runtime().focused());
        expect(recorder.calls.size() == 1) << "nothing more ran";
    };

    "each command is an item of its own: its words, its effect and parameters, its keys; `activate` runs one that asks nothing, `run` the others"_test = [] {
        Recorder recorder;
        palette::command_set("items").add_catalog("demo", catalog, recorder.runner());
        palette::keymap("items-keys") = *palette::Keymap::read(workbench_keys, "workbench");
        Stage stage("items", "items-keys");
        expect(stage.act("main", "show"));
        const auto status = stage.node("main/demo.status");
        expect(status && status->role == Role::option && status->name == "How the demo is" && status->description.contains("keys Mod+Shift+P") && status->action("activate")) << (status ? status->description : "none");
        const auto set_ease = stage.node("main/demo.set_ease");
        expect(set_ease && set_ease->description.contains("takes key (integer), ease (string)") && set_ease->description.contains("reversible") && set_ease->action("run") && !set_ease->action("run_confirmed")) << (set_ease ? set_ease->description : "none");
        const auto removal = stage.node("main/demo.delete");
        expect(removal && removal->action("run_confirmed") && removal->action("run_confirmed")->effect == Effect::irreversible == false && !removal->action("run")) << "what asks offers the confirmed run";
        expect(stage.act("main/demo.status", "activate") && recorder.calls.size() == 1) << "activated";
        expect(!stage.failure("main/demo.set_ease", "activate").empty() && recorder.calls.size() == 1) << "one with arguments is not run by activating";
        expect(stage.act("main/demo.set_ease", "run", Value{}.set("args", Value{}.set("key", 2).set("ease", "linear"))) && recorder.calls.size() == 2 && recorder.calls[1].operation == "demo.set_ease");
        expect(stage.act("main/demo.delete", "run_confirmed", Value{}.set("args", Value{}.set("name", "n")), "yes") && recorder.calls.size() == 3 && recorder.calls[2].answer == "yes");
    };

    "keymap@1: bindings as data that read to the same bytes; what is wrong is said with its place"_test = [] {
        const auto keys = palette::Keymap::read(workbench_keys, "workbench.keymap.xdef.json");
        expect(keys.has_value() && keys->name() == "workbench" && keys->bindings().size() == 3) << "three bindings";
        expect(eq(keys->write(), std::string(workbench_keys))) << "written as it was read";
        expect(keys->bindings()[0].chord == *parse_chord("Ctrl+Shift+P") && keys->bindings()[1].when == "editor" && keys->bindings()[2].at == "/keymap/bindings/2") << "chords read, `Mod` for the platform, the place kept";
        const auto wrong_format = palette::Keymap::read(R"({"$format":"keymap@2","keymap":{"bindings":[]}})");
        expect(!wrong_format && wrong_format.error()[0].contains("keymap@1")) << wrong_format.error()[0];
        const auto bad = palette::Keymap::read(R"({"$format":"keymap@1","keymap":{"bindings":[{"keys":"Ctrl+Bogus","command":"a"},{"keys":"Mod+K"},{"keys":"Mod+J","command":"b","wen":"x"}]}})", "bad.keymap.xdef.json");
        expect(!bad && bad.error().size() == 3) << (bad ? "read" : std::to_string(bad.error().size()) + " problems");
        if (!bad) {
            expect(bad.error()[0].contains("bad.keymap.xdef.json") && bad.error()[0].contains("/keymap/bindings/0/keys") && bad.error()[0].contains("`Ctrl+Bogus` is not a chord")) << bad.error()[0];
            expect(bad.error()[1].contains("/keymap/bindings/1") && bad.error()[1].contains("`command`")) << bad.error()[1];
            expect(bad.error()[2].contains("a binding has no key `wen`") && bad.error()[2].contains("did you mean `when`?")) << bad.error()[2];
        }
        expect(!palette::Keymap::read("{not json"));
    };

    "keymap@1: a conflict is reported, not resolved; scopes and overlays"_test = [] {
        auto keys = *palette::Keymap::read(R"({"$format":"keymap@1","keymap":{"name":"clash","bindings":[
            {"keys":"Mod+K","command":"demo.seek"},
            {"keys":"Ctrl+K","command":"demo.scale"},
            {"keys":"Mod+K","command":"demo.status","when":"editor"},
            {"keys":"Alt+Left","command":"demo.status","when":"editor"},
            {"keys":"Alt+Left","command":"demo.toggle","when":"editor"},
            {"keys":"Alt+Left","command":"demo.export"}]}})");
        const auto conflicts = keys.conflicts();
        expect(conflicts.size() == 2) << conflicts.size() << " conflicts";
        if (conflicts.size() == 2) {
            expect(conflicts[0].commands == std::vector<std::string>{"demo.seek", "demo.scale"} && conflicts[0].when.empty() && conflicts[0].at == std::vector<std::string>{"/keymap/bindings/0", "/keymap/bindings/1"}) << "Mod+K and Ctrl+K are one chord here, both for everywhere";
            expect(conflicts[1].commands == std::vector<std::string>{"demo.status", "demo.toggle"} && conflicts[1].when == "editor" && conflicts[1].keys == "Alt+Left") << "the same chord in one scope; the one for everywhere is not in it";
        }
        const std::vector<std::string> editor{"editor"}, none;
        expect(keys.find(Key::k, Modifier::ctrl, editor)->command == "demo.status") << "the scope's binding before the one for everywhere";
        expect(keys.find(Key::k, Modifier::ctrl, none)->command == "demo.seek") << "elsewhere the first of those for everywhere";
        expect(keys.find(Key::j, Modifier::ctrl, none) == nullptr) << "none";
        expect(keys.keys_of("demo.status") == std::vector<std::string>{"Mod+K", "Alt+Left"});
        palette::Keymap mine;
        expect(mine.add("Mod+K", "demo.unlock") && !mine.add("Ctrl+Nope", "x") && !mine.add("Mod+L", ""));
        const palette::Keymap merged = keys.overlaid(mine);
        expect(merged.bindings().size() == 5 && merged.find(Key::k, Modifier::ctrl, none)->command == "demo.unlock") << "a person's own key replaces the one of its chord and scope";
        expect(merged.conflicts().size() == 1) << "and the clash it cleared is gone";
    };

    "command_keys: a chord nothing took runs its command, with the focus in the box or nowhere; one that wants arguments is told; a scope's binding holds in it alone; a text box keeps its own"_test = [] {
        Recorder recorder;
        palette::command_set("chords").add_catalog("demo", catalog, recorder.runner());
        palette::keymap("chords") = *palette::Keymap::read(R"({"$format":"keymap@1","keymap":{"bindings":[
            {"keys":"Mod+J","command":"demo.status"},{"keys":"Alt+Down","command":"demo.scale"},{"keys":"Mod+J","command":"demo.unlock","when":"editor"},{"keys":"Mod+A","command":"demo.status"}]}})");
        auto scopes = signal(std::vector<std::string>{});
        Chords chords("chords", "chords", scopes);
        using Told = std::vector<std::string>;
        chords.h.key(Key::j, Modifiers{Modifier::ctrl});
        chords.h.settle();
        expect(chords.ran == Told{"demo.status"} && recorder.calls.size() == 1) << "with nothing focused";
        expect(chords.h.click("main/words"));
        chords.h.settle();
        chords.h.key(Key::j, Modifiers{Modifier::ctrl});
        chords.h.key(Key::a, Modifiers{Modifier::ctrl});
        chords.h.settle();
        expect(chords.ran == Told{"demo.status", "demo.status"}) << "with the focus in it; the text box selects its own";
        chords.h.key(Key::down, Modifiers{Modifier::alt});
        chords.h.settle();
        expect(chords.asked == Told{"demo.scale"} && recorder.calls.size() == 2) << "it wants a factor: told, not run";
        scopes.set({"editor"});
        chords.h.settle();
        chords.h.key(Key::j, Modifiers{Modifier::ctrl});
        chords.h.settle();
        expect(chords.ran.back() == "demo.unlock") << "the scope's before the one for everywhere";
        chords.h.key(Key::k, Modifiers{Modifier::ctrl});
        chords.h.settle();
        expect(chords.ran.size() == 3 && chords.asked.size() == 1) << "an unbound chord: nothing";
        expect(recorder.calls.back().actor.kind == "person") << "a chord runs as who pressed it";
        // An agent's chord runs as the agent: what is the person's is refused to it, the rest says who asks.
        const auto by_agent = [&](Key code) {
            KeyEvent e;
            e.kind = KeyKind::down, e.key = code, e.mods = Modifiers{Modifier::ctrl};
            const std::vector<InputEvent> events{e};
            const std::array<InputAttribution, 1> theirs{{{0, 1, {"agent", "ada", {}}, {}, InputFrom::virtual_devices}}};
            (void)chords.h.runtime().frame({.events = events, .attribution = theirs});
            chords.h.settle();
        };
        const std::size_t before = recorder.calls.size();
        by_agent(Key::j);  // demo.unlock, the person's
        expect(recorder.calls.size() == before && chords.ran.back() == "!demo.unlock");
        scopes.set({});
        chords.h.settle();
        by_agent(Key::j);  // demo.status
        expect(recorder.calls.size() == before + 1 && recorder.calls.back().actor.kind == "agent" && recorder.calls.back().actor.name == "ada");
    };

    "the palette shows each command's keys, and says a keymap's conflicts to people and agents"_test = [] {
        Recorder recorder;
        palette::command_set("keyed").add_catalog("demo", catalog, recorder.runner());
        palette::keymap("keyed-map") = *palette::Keymap::read(R"({"$format":"keymap@1","keymap":{"bindings":[{"keys":"Mod+K","command":"demo.seek"},{"keys":"Ctrl+K","command":"demo.scale"}]}})");
        Stage stage("keyed", "keyed-map");
        expect(stage.act("main", "show"));
        const auto root = stage.node("main");
        expect(root && root->description.contains("1 conflict") && root->description.contains("Mod+K is bound to demo.seek, demo.scale")) << (root ? root->description : "none");
        expect(root && root->value.get("conflicts") && root->value.get("conflicts")->list()->size() == 1);
        expect(stage.palette_node().conflicts().size() == 1);
        expect(stage.node("main/demo.seek")->description.contains("keys Mod+K")) << "the keys beside the command";
    };

    "pinned: the palette over the window with commands and their keys"_test = [] {
        Recorder recorder;
        palette::command_set("pinned").add_catalog("demo", catalog, recorder.runner());
        palette::keymap("pinned-map") = *palette::Keymap::read(workbench_keys);
        Stage stage("pinned", "pinned-map");
        expect(stage.open() && stage.act("main", "next"));
        stage.h.settle();
        // The field's caret blinks by fading, on the window's clock: the picture is the one it stands in, between two fades.
        const auto shown = [&] {
            Hash hash;
            const auto& px = stage.h.pixels();
            for (int y = 0; y < px.height(); ++y) hash.bytes(std::as_bytes(std::span(px.row(y), static_cast<std::size_t>(px.width()))));
            return std::stoull(hash.hex(), nullptr, 16);
        };
        std::uint64_t pixels = shown();
        for (int still = 0; still < 8;) {
            (void)stage.h.step();
            const std::uint64_t next = shown();
            still = next == pixels ? still + 1 : 0;
            pixels = next;
        }
        expect(stage.h.save_png(scratch_dir("ui-palette") / "palette.png").has_value());
        std::println("    palette {:016x}", pixels);
        expect(eq(pixels, std::uint64_t{0x2bc276d13d1c5bdf}));  // pinned on GCC here; the matrix checks the other compilers
    };
}};
