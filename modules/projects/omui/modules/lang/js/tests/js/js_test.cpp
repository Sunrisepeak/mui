// openmui in JavaScript, as a TypeScript program compiled to it runs: the
// counter of component-binding §5.2 is the same tree as the document written
// by hand; expressions are the runtime's; loops, verbs and models; errors are
// exceptions with their places; a reload keeps the state.
import std;
import mlibs.stats;
import mcpplibs.os;
import nlohmann.json;
import omui.abi;
import omui.lang;
import omui.lang.js;
import omui.ui.base;
import mlibs.testing;
import mcpplibs.mtest;
import mcpplibs.mtest;
import omui.view;
import omui.player;
import omui.player.cts;
import omui.host.headless;
import omui.semantic;
import omui.cts;
import omui.native;
import omui.native.fuzzy;
import omui.theme;
import omui.theme.default_theme;
import omui.theme.compact;
import mlibs.text.harfbuzz;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace mcpplibs::mtest;
using namespace omui::abi;
namespace lang = omui::lang;
using lang::Json;

namespace {

OmuiString str(std::string_view s) { return {s.data(), s.size()}; }
void collect(void* user, const char* data, std::size_t size) { static_cast<std::string*>(user)->append(data, size); }

struct Runtime {
    OmuiRuntime rt = nullptr;
    double      time = 0;
    int         width = 320, height = 240;
    Runtime() {
        OmuiRuntimeCreateInfo info{};
        info.type = OMUI_STRUCTURE_TYPE_RUNTIME_CREATE_INFO;
        info.spec_version = OMUI_SPEC_VERSION;
        info.headless = 1;
        expect(eq(omuiCreateRuntime(&info, &rt), OMUI_SUCCESS));
    }
    ~Runtime() { (void)omuiDestroyRuntime(rt); }
    // Whether another frame is wanted (something still moves).
    bool frame() {
        OmuiFrameInput in{};
        in.type = OMUI_STRUCTURE_TYPE_FRAME_INPUT;
        in.time = time += 1.0 / 60.0;
        in.width = width;
        in.height = height;
        in.scale = 1;
        OmuiFrameOutput out{};
        out.type = OMUI_STRUCTURE_TYPE_FRAME_OUTPUT;
        (void)omuiFrame(rt, &in, &out);
        return out.animating != 0;
    }
    void settle(const lang::Host& host) {
        int quiet = 0;
        for (int i = 0; i < 5000 && quiet < 3; ++i) {
            frame();
            quiet = host.idle() ? quiet + 1 : 0;
            (void)lang::js::let_page_run();  // the script thread's; on the Web the page's, its microtasks among them
        }
    }
    template <class T>
    T wait(const lang::Host& host, std::future<T> f) {
        while (f.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) {
            frame();
            (void)lang::js::let_page_run();  // the script thread's, or the page's (the Web)
        }
        settle(host);
        return f.get();
    }
    std::string tree(std::string_view slot) {
        std::string out;
        (void)omuiSnapshot(rt, str(std::format(R"j({{"root": "{}"}})j", slot)), collect, &out);
        for (auto line : out | std::views::split('\n')) {
            Json v = Json::parse(std::string_view(line.begin(), line.end()), nullptr, false);
            if (v.is_object() && v.contains("data") && v["data"].contains("nodes")) return v["data"]["nodes"].dump();
        }
        return "<none>";
    }
    std::string name_of(std::string_view id) {
        std::string out;
        (void)omuiSnapshot(rt, str(std::format(R"j({{"root": "{}", "depth": 0}})j", id)), collect, &out);
        for (auto line : out | std::views::split('\n')) {
            Json v = Json::parse(std::string_view(line.begin(), line.end()), nullptr, false);
            if (v.is_object() && v.contains("data") && v["data"].contains("nodes"))
                for (const Json& n : v["data"]["nodes"])
                    if (n["id"] == std::string(id)) return n.value("name", "");
        }
        return "<none>";
    }
    std::int64_t act(std::string_view node, std::string_view action, Json args = Json::object()) {
        std::string out;
        const std::string text = Json{{"node", node}, {"action", action}, {"args", std::move(args)}}.dump();
        return omuiAct(rt, str(text), collect, &out);
    }
};

// A verb of the script, called as the runtime calls it: its data, or what
// went wrong ({"runner-error": …}).
Json invoke(Runtime& r, std::string_view verb, const Json& args) {
    std::string out;
    const std::string a = args.dump();
    (void)omuiInvoke(r.rt, str(verb), str(a), collect, &out);
    Json data = nullptr;
    for (auto line : out | std::views::split('\n')) {
        Json rec = Json::parse(std::string_view(line.begin(), line.end()), nullptr, false);
        if (!rec.is_object()) continue;
        if (rec.value("kind", "") == "error") return Json{{"runner-error", rec.value("code", "") + ": " + rec.value("text", "")}};
        if (rec.value("kind", "") == "data" && rec.contains("data")) data = rec["data"];
    }
    return data;
}

std::string file_text(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

struct Js {
    Runtime&        r;
    lang::Host      host;
    lang::Session   session;
    lang::js::Script script;
    std::vector<std::string> errors;
    explicit Js(Runtime& rt) : r(rt), host(rt.rt), session(host), script(session) {
        script.on_error([this](std::string_view m) { errors.emplace_back(m); });
    }
    lang::Result<void> run(std::string code, std::string name = "main.js") { return r.wait(host, script.run(std::move(code), std::move(name))); }
};

constexpr std::string_view counter_js = R"js(
import { signal, fmt, column, text, button, mount } from "openmui";
const count = signal(0);
export const Counter = () => column({ gap: 8 }, [
  text({ text: fmt("{} clicks", count) }),
  button({ id: "inc", text: "+1", onActivated: () => count.update((v) => v + 1) }),
]);
mount("main", Counter());
)js";

constexpr std::string_view counter_document = R"j({"omui": "0.1", "view": {
  "signals": {"count": {"type": "int", "value": 0}},
  "root": {"type": "column", "props": {"gap": 8}, "children": [
    {"type": "text", "props": {"text": {"expr": "format('{} clicks', count)"}}},
    {"type": "button", "id": "inc", "props": {"text": "+1"}, "on": {"activated": [{"set": "count", "expr": "count + 1"}]}}]}}})j";

// A TypeScript application in development mode on a headless host, for the designer slot's suite: its scripts run
// on their own thread, waited for; its picture as drawn.
class TypeScriptApp final : public omui::player::cts::Application {
public:
    explicit TypeScriptApp(const std::filesystem::path& dir)
        : host_(omui::HeadlessOptions{.level = omui::HeadlessLevel::pixels, .size = {240, 120}}),
          player_(host_.runtime(), manifest_of(dir), {lang::js::typescript()}, {.design = true}) {
        expect(player_.start().has_value());
    }
    omui::Runtime& runtime() override { return host_.runtime(); }
    omui::player::Player& player() override { return player_; }
    void settle() override {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!player_.idle() && std::chrono::steady_clock::now() < deadline) {
            (void)host_.step();
            (void)lang::js::let_page_run();  // the script thread's
        }
        host_.settle();
    }
    // A frame as a browser has one: the page's tasks first — an edited module settles over a few of them, the page
    // taking turns until it has (page_settled) — then the frame drawn; elsewhere the script thread has run it already.
    void frame() override {
        for (int turn = 0; turn < 100 && !lang::js::page_settled(); ++turn)
            if (!lang::js::let_page_run()) break;
        (void)host_.step();
    }
    std::vector<std::uint8_t> picture() override {
        const auto bytes = host_.pixels().bytes();
        return {bytes.begin(), bytes.end()};
    }

private:
    static omui::player::Manifest manifest_of(const std::filesystem::path& dir) {
        omui::player::Manifest manifest;
        manifest.id = "org.openmui.designer-slot";
        manifest.base = dir;
        manifest.scripts = {{"ts", "app.ts"}};
        return manifest;
    }
    omui::Headless       host_;
    omui::player::Player player_;
};

}  // namespace

static UTest cases{"lang.js", [] {
    omui::register_base_components();
    // The designer slot's suite on TypeScript, with the slot's stand-in as this program's designer (the designer
    // itself is Meng Studio's, and runs the same suite in its own tests).
    omui::player::cts::provide_stand_in();
    omui::player::cts::declare({.make = [](const std::filesystem::path& dir) -> std::unique_ptr<omui::player::cts::Application> {
                                    return std::make_unique<TypeScriptApp>(dir);
                                },
                                .first = "import { text, mount } from \"openmui\";\nmount(\"main\", text({ id: \"title\", text: \"First\" }));\n",
                                .second = "import { text, mount } from \"openmui\";\nmount(\"main\", text({ id: \"title\", text: \"Second, longer\" }));\n",
                                .broken = "import { text, mount } from \"openmui\";\nmount(\"main\", text({ id: \"title\", text: \"First\" ));\n"},
                               {.subject = "omui.player.stand-in"});

    "the counter in JavaScript is the hand-written document's tree, before and after a click (S level)"_test = [] {
        Runtime js_rt, doc_rt;
        Js js(js_rt);
        auto ran = js.run(std::string(counter_js));
        expect(ran.has_value()) << (ran ? "" : ran.error().text());
        expect(eq(omuiMount(doc_rt.rt, str("main"), str(counter_document)), OMUI_SUCCESS));
        doc_rt.frame();
        expect(eq(js_rt.tree("main"), doc_rt.tree("main")));
        for (int i = 0; i < 3; ++i) {
            expect(eq(js_rt.act("main/inc", "activate"), std::int64_t{0}));
            expect(eq(doc_rt.act("main/inc", "activate"), std::int64_t{0}));
        }
        js_rt.settle(js.host);
        doc_rt.frame();
        expect(eq(js_rt.name_of("main/text:0"), std::string("3 clicks")));
        expect(eq(js_rt.tree("main"), doc_rt.tree("main")));
        expect(js.errors.empty()) << (js.errors.empty() ? "" : js.errors[0]);
    };

    "expressions and signals: methods, combinators, mirrored reads"_test = [] {
        Runtime r;
        Js js(r);
        auto ran = js.run(R"js(
import { signal, fmt, call, select, gt, column, text, mount } from "openmui";
const a = signal(6), b = signal(7), name = signal("ada");
mount("main", column([
  text({ id: "sum", text: fmt("{}", a.mul(b).add(1)) }),
  text({ id: "who", text: call("upper", name) }),
  text({ id: "big", text: select(gt(a, 5), "big", "small") }),
  text({ id: "wide", maxWidth: 200, text: "x" }),
]));
if (a.get() !== 6) throw new Error("a is " + a.get());
a.set(1);
if (a.value !== 1) throw new Error("the mirror has it");
)js");
        expect(ran.has_value()) << (ran ? "" : ran.error().text());
        expect(eq(r.name_of("main/sum"), std::string("8")));
        expect(eq(r.name_of("main/who"), std::string("ADA")));
        expect(eq(r.name_of("main/big"), std::string("small")));
    };

    "tr: a message in the person's language, its arguments by name; a key no catalog has is its own message"_test = [] {
        (void)omui::languages().add_messages(*mlibs::i18n::Locale::parse("en"), R"({"$format": "messages@1", "messages": {"greeting": "Hello, {$name}!"}})", "en.messages.xdef.json");
        omui::languages().request({*mlibs::i18n::Locale::parse("en")});
        Runtime r;
        Js js(r);
        auto ran = js.run(R"js(
import { signal, tr, column, text, mount } from "openmui";
const name = signal("Ada");
mount("main", column([
  text({ id: "greeting", text: tr("greeting", { name }) }),
  text({ id: "raw", text: tr("{$n} left", { n: 3 }) }),
]));
name.set("Grace");
)js");
        expect(ran.has_value()) << (ran ? "" : ran.error().text());
        expect(eq(r.name_of("main/greeting"), std::string("Hello, Grace!")));
        expect(eq(r.name_of("main/raw"), std::string("3 left")));
    };

    "loops over a model, handlers with their row, a verb in JavaScript, async handlers"_test = [] {
        Runtime r;
        Js js(r);
        auto ran = js.run(R"js(
import { signal, verb, invoke, model, each, when, not, column, row, text, button, mount } from "openmui";
globalThis.archived = [];
verb("note.archive", { summary: "Archive a note" }, (args) => { archived.push(args.id); return { archived: args.id }; });
const onlyOpen = signal(false);
model("notes").push([{ key: "n1", title: "Milk" }, { key: "n2", title: "Bread" }]);
mount("main", column([
  when(onlyOpen, [text({ id: "filter", text: "open only" })]),
  each("notes", (note) => row([
    text({ text: note.title }),
    button({ id: "archive", text: "Archive", onActivated: async (e) => {
      await Promise.resolve();
      invoke("note.archive", { id: e.rows.row.key });
    } }),
  ])),
]));
globalThis.showFilter = () => onlyOpen.set(true);
)js");
        expect(ran.has_value()) << (ran ? "" : ran.error().text());
        expect(eq(r.name_of("main/n2/text:0"), std::string("Bread")));
        expect(eq(r.act("main/n2/archive", "activate"), std::int64_t{0}));
        r.settle(js.host);
        expect(js.errors.empty()) << (js.errors.empty() ? "" : js.errors[0]);
        auto archived = js.run("if (archived[0] !== 'n2') throw new Error('archived ' + archived);", "check.js");
        expect(archived.has_value()) << (archived ? "" : archived.error().text());
        expect(js.run("showFilter();", "show.js").has_value());
        expect(eq(r.name_of("main/filter"), std::string("open only")));
    };

    "a task to begin with: declared by the script, listed by the runtime; refused with its reason; the same again, nothing"_test = [] {
        Runtime r;
        Js js(r);
        auto ran = js.run(R"js(
import { verb, task, OmuiError } from "openmui";
verb("settings.export", { effect: "read", summary: "The settings as JSON" }, () => ({ dark: true }));
verb("settings.reset", { effect: "irreversible", summary: "Every setting back to its default", answer: "reset" }, () => true);
const first = { summary: "Export the settings, then see what a reset would do", steps: [
  { verb: "settings.export" },
  { node: "main/dark", action: "toggle", args: { on: true } },
  { verb: "settings.reset", dryRun: true },
] };
task("export-the-settings", first);
task("export-the-settings", first);  // a script run again: the same task, nothing changes
globalThis.refusals = [];
for (const [name, options] of [
  ["Export", first],
  ["export-the-settings", { summary: "Another", steps: [{ verb: "settings.export" }] }],
  ["no-such-verb", { summary: "A verb no one registered", steps: [{ verb: "no.such" }] }],
  ["reset-everything", { summary: "Reset, for real", steps: [{ verb: "settings.reset" }] }],
]) {
  try { task(name, options); refusals.push("added " + name); } catch (e) { if (!(e instanceof OmuiError)) throw e; refusals.push(e.message); }
}
)js");
        expect(ran.has_value()) << (ran ? "" : ran.error().text());
        const auto tasks = omui::abi::runtime_of(r.rt)->verbs().tasks();
        expect(fatal(eq(tasks.size(), std::size_t{1})));
        expect(eq(tasks[0].name, std::string("export-the-settings")) && eq(tasks[0].steps.size(), std::size_t{3}));
        expect(eq(tasks[0].steps[0].verb, std::string("settings.export")));
        expect(eq(tasks[0].steps[1].node, std::string("main/dark")) && eq(tasks[0].steps[1].action, std::string("toggle")) &&
               tasks[0].steps[1].args.get("on") && tasks[0].steps[1].args.get("on")->as_bool() && !tasks[0].steps[1].dry_run);
        expect(eq(tasks[0].steps[2].verb, std::string("settings.reset")) && tasks[0].steps[2].dry_run) << "dryRun, the step a dry run";
        // Each refusal in the runtime's words, as the script's exception.
        auto said = js.run(R"js(
const want = ["not a task name", "added already, with other steps", "verb `no.such` is not registered", "make the step a dry run"];
want.forEach((words, at) => { if (!refusals[at].includes(words)) throw new Error(at + ": " + refusals[at]); });
)js", "check.js");
        expect(said.has_value()) << (said ? "" : said.error().text());
    };

    "copy: a press puts text on the person's clipboard (spec §6); nothing is read back"_test = [] {
        Runtime r;
        Js js(r);
        auto ran = js.run(R"js(
import { mount, column, button, copy } from "openmui";
mount("main", column({}, [button({ id: "copy", text: "Copy", onPress: () => copy("omui connect 7KQ2-M9") })]));
)js");
        expect(ran.has_value()) << (ran ? "" : ran.error().text());
        expect(eq(r.act("main/copy", "activate"), std::int64_t{0}));
        r.settle(js.host);
        expect(eq(omui::abi::runtime_of(r.rt)->clipboard_text(), std::string("omui connect 7KQ2-M9")));
        expect(js.errors.empty()) << (js.errors.empty() ? "" : js.errors[0]);
    };

    "linkAgent and agentLink: a press starts the link and gets its code; the link's state a signal the script watches and binds (spec §6)"_test = [] {
        Runtime r;
        omui::Runtime& runtime = *omui::abi::runtime_of(r.rt);
        Js js(r);
        // Where the host cannot link one: no code.
        auto none = js.run(R"js(
import { linkAgent, agentLink } from "openmui";
if (linkAgent() !== "") throw new Error("a code where the host cannot link one");
if (agentLink().get().state !== "unavailable") throw new Error(JSON.stringify(agentLink().get()));
)js", "none.js");
        expect(none.has_value()) << (none ? "" : none.error().text());
        runtime.set_agent_linker({[&] {
                                      runtime.agent_link_changed({"waiting", "ABCD-EFGH", {}, {}, 0});
                                      return std::string("ABCD-EFGH");
                                  },
                                  [] {}});
        auto ran = js.run(R"js(
import { mount, column, button, text, signal, linkAgent, agentLink, fmt } from "openmui";
const link = agentLink();
const code = signal("", "code");
const heard = signal("", "heard");
link.watch((now) => heard.set(now.state + (now.agent ? " " + now.agent : "")));
mount("main", column({}, [
  button({ id: "link", text: "Link", onPress: () => code.set(linkAgent()) }),
  text({ id: "who", text: fmt("{} · omui {} · {}", link.field("agent"), link.field("version"), link.field("platform")) }),
]));
globalThis.state = () => code.get() + "|" + heard.get();
)js");
        expect(ran.has_value()) << (ran ? "" : ran.error().text());
        expect(eq(r.act("main/link", "activate"), std::int64_t{0}));
        r.settle(js.host);
        auto pressed = js.run(R"js(if (globalThis.state() !== "ABCD-EFGH|waiting") throw new Error(globalThis.state());)js", "pressed.js");
        expect(pressed.has_value()) << (pressed ? "" : pressed.error().text());
        omui::AgentLink paired{"paired", "ABCD-EFGH", "Claude Code", {}, 47110};
        paired.version = "0.1.0";
        paired.platform = "linux-x86_64";
        runtime.agent_link_changed(paired);
        r.settle(js.host);
        auto linked = js.run(R"js(if (globalThis.state() !== "ABCD-EFGH|paired Claude Code") throw new Error(globalThis.state());)js", "linked.js");
        expect(linked.has_value()) << (linked ? "" : linked.error().text());
        expect(eq(r.name_of("main/who"), std::string("Claude Code · omui 0.1.0 · linux-x86_64"))) << "bound to the link's fields";
        expect(js.errors.empty()) << (js.errors.empty() ? "" : js.errors[0]);
    };

    "a handler reads the signals as its event left them (a bound field's changed)"_test = [] {
        Runtime r;
        Js js(r);
        auto ran = js.run(R"js(
import { signal, column, textBox, mount } from "openmui";
const query = signal("");
globalThis.seen = [];
mount("main", column([textBox({ id: "q", label: "Search", text: query, onChanged: (e) => seen.push(query.get() + "|" + e.text) })]));
)js");
        expect(ran.has_value()) << (ran ? "" : ran.error().text());
        for (std::string_view v : {"middle", "", "rose"}) {
            expect(eq(r.act("main/q", "set_value", Json{{"value", v}}), std::int64_t{0}));
            r.settle(js.host);
        }
        auto seen = js.run("const want = 'middle|middle,|,rose|rose'; if (seen.join() !== want) throw new Error(seen.join());", "check.js");
        expect(seen.has_value()) << (seen ? "" : seen.error().text());
    };

    "errors are exceptions, with what and where"_test = [] {
        Runtime r;
        Js js(r);
        auto ran = js.run(R"js(
import { mount, invoke, element, OmuiError } from "openmui";
let caught = "";
try { mount("main", element("buton", { id: "x" })); } catch (e) { caught = e.message; if (!(e instanceof OmuiError)) throw e; }
if (!caught.includes("did you mean `button`")) throw new Error(caught);
try { invoke("no.such", {}); throw new Error("no throw"); } catch (e) { if (!e.message.includes("not-found")) throw e; }
)js");
        expect(ran.has_value()) << (ran ? "" : ran.error().text());
        auto syntax = js.run("let x = = 1;", "tally.js");
        expect(!syntax && syntax.error().text().find("tally.js") != std::string::npos) << (syntax ? "" : syntax.error().text());
        auto thrown = js.run("import { mount } from 'openmui'; mount('main', 3);", "bad.js");
        expect(!thrown && thrown.error().text().find("mount(slot, element)") != std::string::npos) << (thrown ? "" : thrown.error().text());
        auto missing = js.run("import { x } from 'left-pad';", "dep.js");
        expect(!missing && missing.error().text().find("no module `left-pad`") != std::string::npos) << (missing ? "" : missing.error().text());
    };

    "native modules: openmui:native/<name>, a promise for an async one, its refusals as OmuiError"_test = [] {
        if (!omui::native::find("fuzzy")) expect(omui::natives::fuzzy::define().has_value()) << "the official native module";
        Runtime r;
        Js js(r);
        auto ran = js.run(R"js(
import { OmuiError, verb } from "openmui";
import { fuzzy, rank, rankSync, match } from "openmui:native/fuzzy";
import fz from "openmui:native/fuzzy";
let outcome = "pending";
verb("t.outcome", () => outcome);
const files = ["src/main.cpp", "my_config.toml", "docs/mcfg.md"];
const now = rankSync("mcfg", files);
if (now[0].text !== "docs/mcfg.md" || now.length !== 2) throw new Error(JSON.stringify(now));
if (match("zz", "foo") !== null || fz.match !== match || fuzzy.rank !== rank) throw new Error("the module's shape");
const p = rank("mcfg", files, 1);
if (!(p instanceof Promise)) throw new Error("an async native answers a promise");
p.then((best) => {
  if (best.length !== 1 || best[0].index !== 2) throw new Error(JSON.stringify(best));
  return rank("q", ["a", 3]);
}).then(() => { outcome = "no rejection"; }, (e) => { outcome = e instanceof OmuiError ? e.message : "not an OmuiError: " + e; });
)js");
        expect(ran.has_value()) << (ran ? "" : ran.error().text());
        int quiet = 0;
        for (int i = 0; i < 20000 && quiet < 3; ++i) {
            r.frame();
            quiet = js.session.idle() ? quiet + 1 : 0;
            (void)lang::js::let_page_run();  // the script thread's; on the Web the page's, its microtasks among them
        }
        const std::string outcome = invoke(r, "t.outcome", Json::object()).get<std::string>();
        expect(outcome.find("invalid-argument") != std::string::npos && outcome.find("`candidates[1]` is the number 3") != std::string::npos) << outcome;
        expect(js.errors.empty()) << (js.errors.empty() ? "" : js.errors[0]);
        auto missing = js.run("import { x } from 'openmui:native/nope';", "nope.js");
        expect(!missing && missing.error().text().find("no native module `nope`") != std::string::npos) << (missing ? "" : missing.error().text());
    };

    "a script destroyed while it loads: its run finishes first, its queued runs are refused, its verbs answer that it is gone"_test = [] {
        // Each verb registration waits on the runtime's thread, which is the
        // one destroying the script: the teardown arrives while the script's
        // code is on the script thread's stack.
        const std::string busy = R"js(import { verb } from "openmui";
for (let i = 0; i < 200; i++) verb("load.v" + (i % 4), { effect: "read" }, () => ({ i: 1 }));
)js";
        for (int round = 0; round < 8; ++round) {
            Runtime r;
            lang::Host host(r.rt);
            lang::Session session(host);
            auto a = std::make_unique<lang::js::Script>(session);
            auto b = std::make_unique<lang::js::Script>(session);
            auto first = a->run(busy, "a.js");
            auto queued_b = b->run(busy, "b.js");
            auto queued_a = a->run(busy, "a2.js");
            std::this_thread::sleep_for(std::chrono::milliseconds(round % 2 ? 2 : 0));
            a.reset();
            b.reset();
            (void)first.get();
            const auto rb = queued_b.get(), ra = queued_a.get();
            // b's run may start while a's teardown waits (b is not destroyed yet); if not, it is refused.
            expect(rb || rb.error().message.contains("gone")) << (rb ? "" : rb.error().message);
            expect(!ra && ra.error().message.contains("gone")) << (ra ? "a's queued run ran after a was destroyed" : ra.error().message);
            const Json answer = invoke(r, "load.v0", Json::object());
            expect(answer.is_null() || answer.contains("runner-error")) << std::format("a verb of a destroyed script answers nothing: {}", answer.dump());
        }
    };

    "an engine closed before its run settles: the close ends, and the run has its answer"_test = [] {
        // On the page a run is settled by the page's import(), after this returns: the engine is closed first. The
        // script's teardown answers the run (gone), and the answer passed on looks no more.
        for (int round = 0; round < 4; ++round) {
            Runtime r;
            auto engine = lang::js::javascript().make(r.rt);
            auto status = engine->run(R"js(import { signal } from "openmui";
const count = signal(1);
)js", "closing.js");
            if (round % 2) (void)r.frame();
            engine.reset();
            expect(status.wait_for(std::chrono::seconds(0)) == std::future_status::ready) << "answered when the engine closed";
        }
    };

    "a reload keeps the state, the nodes, and replaces the handlers"_test = [] {
        Runtime r;
        Js js(r);
        expect(js.run(std::string(counter_js)).has_value());
        expect(eq(r.act("main/inc", "activate"), std::int64_t{0}));
        expect(eq(r.act("main/inc", "activate"), std::int64_t{0}));
        r.settle(js.host);
        std::string next(counter_js);
        next.replace(next.find("{} clicks"), 9, "{} taps");
        next.replace(next.find("v + 1"), 5, "v + 10");
        const auto start = std::chrono::steady_clock::now();
        auto reloaded = r.wait(js.host, js.script.reload(next));
        const auto took = std::chrono::steady_clock::now() - start;
        expect(reloaded.has_value()) << (reloaded ? "" : reloaded.error().text());
        expect(eq(r.name_of("main/text:0"), std::string("2 taps")));
        expect(took < std::chrono::milliseconds(200)) << std::format("{}", std::chrono::duration_cast<std::chrono::milliseconds>(took));
        expect(eq(r.act("main/inc", "activate"), std::int64_t{0}));
        r.settle(js.host);
        expect(eq(r.name_of("main/text:0"), std::string("12 taps")));
    };

    "a reload whose signals became other things: a count kept as a count; one become a name starts from its new value"_test = [] {
        Runtime r;
        Js script(r);
        const std::string before = R"js(
import { signal, fmt, column, text, button, mount } from "openmui";
const clicks = signal(0);
mount("main", column({}, [text({ id: "count", text: fmt("{}", clicks) }), button({ id: "inc", text: "+1", onActivated: () => clicks.update((n) => n + 1) })]));
)js";
        expect(script.run(before).has_value());
        expect(eq(r.act("main/inc", "activate"), std::int64_t{0}));
        r.settle(script.host);
        expect(eq(r.name_of("main/count"), std::string("1")));
        // The same first signal, still a number: kept.
        const std::string counting = R"js(
import { signal, fmt, column, text, mount } from "openmui";
const taps = signal(10);
mount("main", column({}, [text({ id: "count", text: fmt("{} taps", taps) })]));
)js";
        expect(r.wait(script.host, script.script.reload(counting, "main.js")).has_value());
        expect(eq(r.name_of("main/count"), std::string("1 taps"))) << "a count kept";
        // The first signal now a plan's name: it starts from "pro", not from the count.
        const std::string naming = R"js(
import { signal, fmt, column, text, mount } from "openmui";
const plan = signal("pro");
mount("main", column({}, [text({ id: "count", text: fmt("plan {}", plan) })]));
)js";
        expect(r.wait(script.host, script.script.reload(naming, "main.js")).has_value());
        expect(eq(r.name_of("main/count"), std::string("plan pro")));
    };

    "a reload waited for on the runtime's thread (Live Design's edit): the state kept, within a frame"_test = [] {
        Runtime r;
        Js js(r);
        expect(js.run(std::string(counter_js)).has_value());
        expect(eq(r.act("main/inc", "activate"), std::int64_t{0}));
        r.settle(js.host);
        std::string next(counter_js);
        next.replace(next.find("{} clicks"), 9, "{} taps");
        // A hundred rounds: the 95th percentile is then the 95th of them, which one stall of a shared machine does not
        // decide (of twenty, it was the second slowest: red 176).
        std::vector<double> took;
        for (int round = 0; round < 100; ++round) {
            const auto start = std::chrono::steady_clock::now();
            auto reloaded = js.script.reload_now(round % 2 ? std::string(counter_js) : next);
            took.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
            expect(reloaded.has_value()) << (reloaded ? "" : reloaded.error().text());
            expect(eq(r.name_of("main/text:0"), std::string(round % 2 ? "1 clicks" : "1 taps"))) << "at once, the count kept";
        }
        std::ranges::sort(took);
        const double p95 = mlibs::stats::quantile(took, 0.95);
        std::println("reload_now: median {:.2f} ms, p95 {:.2f} ms (unoptimised)", mlibs::stats::quantile(took, 0.5), p95);
        expect(p95 < 16.0) << std::format("p95 {:.2f} ms", p95);
        auto broken = js.script.reload_now("mount(\"main\", column({}, [text({ text: undefinedName })]));");
        expect(!broken.has_value()) << "an error is the answer";
    };

    "a module edited (Live Design, a saved file): it alone evaluated again, with its script; the state kept"_test = [] {
        const auto dir = scratch_dir("lang-js-modules");
        std::ofstream(dir / "label.ts", std::ios::binary) << R"ts(
(globalThis as any).labelRuns = ((globalThis as any).labelRuns ?? 0) + 1;
export const label = (n: number): string => `${n} clicks`;
)ts";
        std::ofstream(dir / "other.ts", std::ios::binary) << R"ts(
(globalThis as any).otherRuns = ((globalThis as any).otherRuns ?? 0) + 1;
export const title = "Counter";
)ts";
        const std::string main = R"ts(
import { signal, fmt, column, text, button, mount } from "openmui";
import { label } from "./label";
import { title } from "./other";
const count = signal(0);
const g = globalThis as any;
mount("main", column({}, [
  text({ id: "title", text: title }),
  text({ id: "caption", text: label(2) }),
  text({ id: "runs", text: `${g.labelRuns}/${g.otherRuns}` }),
  text({ id: "count", text: fmt("{}", count) }),
  button({ id: "inc", text: "+1", onActivated: () => count.update((v: number) => v + 1) }),
]));
)ts";
        auto js = mlibs::ts::compile_source(main, mcpplibs::os::fs::utf8(dir / "main.ts"));
        expect(js.has_value()) << (js ? "" : js.error().text());
        if (!js) return;
        Runtime r;
        Js script(r);
        const std::string name = mcpplibs::os::fs::utf8(dir / "main.ts");
        auto ran = script.run(*js, name);
        expect(ran.has_value()) << (ran ? "" : ran.error().text());
        expect(eq(r.name_of("main/caption"), std::string("2 clicks")));
        expect(eq(r.name_of("main/runs"), std::string("1/1")));
        expect(eq(r.act("main/inc", "activate"), std::int64_t{0}));
        r.settle(script.host);
        expect(eq(r.name_of("main/count"), std::string("1")));
        const auto modules = script.script.modules();
        expect(eq(modules.size(), std::size_t{2})) << "both modules it imported by path";
        // An edit to label.ts, not yet in the file: it alone is evaluated again.
        script.script.module_changed(dir / "label.ts", R"ts(
(globalThis as any).labelRuns = ((globalThis as any).labelRuns ?? 0) + 1;
export const label = (n: number): string => `${n} taps`;
)ts");
        auto again = script.script.reload_now(*js, name);
        expect(again.has_value()) << (again ? "" : again.error().text());
        expect(eq(r.name_of("main/caption"), std::string("2 taps")));
        expect(eq(r.name_of("main/runs"), std::string("2/1"))) << "other.ts kept as it was";
        expect(eq(r.name_of("main/count"), std::string("1"))) << "the count kept";
        // Back to the file's text.
        script.script.module_changed(dir / "label.ts");
        expect(script.script.reload_now(*js, name).has_value());
        expect(eq(r.name_of("main/caption"), std::string("2 clicks")));
        expect(eq(r.name_of("main/runs"), std::string("3/1")));
    };

    "development mode: each element knows the line and column of the script that built it, and a line its nodes (Live Design's map)"_test = [] {
        const auto dir = scratch_dir("lang-js-built-at");
        std::ofstream(dir / "parts.ts", std::ios::binary) << R"ts(import { text } from "openmui";
export const caption = (words: string) =>
  text({ id: "caption", text: words });
)ts";
        const std::string main = R"ts(import { column, text, mount } from "openmui";
import { caption } from "./parts";
const title: string = "Counter";
mount("main", column({ gap: 8 }, [
  text({ id: "title", text: title }),
  caption("two"),
]));
)ts";
        const auto file = dir / "main.ts";
        auto js = mlibs::ts::compile_source(main, mcpplibs::os::fs::utf8(file));
        expect(js.has_value()) << (js ? "" : js.error().text());
        if (!js) return;
        Runtime r;
        Js script(r);
        script.script.keep_built_at(true);
        auto ran = script.run(*js, mcpplibs::os::fs::generic_utf8(file));
        expect(ran.has_value()) << (ran ? "" : ran.error().text());
        omui::Runtime& view = *omui::abi::runtime_of(r.rt);
        const auto built_at = [&](std::string_view id) { return std::string(view.built_at(view.reveal(id))); };
        // A place is named with `/` on every system, as the designer asks for it.
        const std::string main_file = mcpplibs::os::fs::generic_utf8(file), parts_file = mcpplibs::os::fs::generic_utf8((dir / "parts.ts").lexically_normal());
        // Where the builder call is written: its callee's first character — a call over several lines too
        // (QuickJS places a call at the last position its arguments recorded: inside the last child).
        expect(eq(built_at("main/title"), main_file + ":5:3"));
        expect(eq(built_at("main/caption"), parts_file + ":3:3")) << " — in the module that built it";
        const auto at = [&](const std::string& in, std::uint32_t line) {
            std::vector<std::string> ids;
            for (const omui::NodeId node : view.built_on(in, line)) ids.push_back(view.path(node));
            return ids;
        };
        expect(at(main_file, 5) == std::vector<std::string>{"main/title"});
        expect(eq(at(main_file, 4).size(), std::size_t{1})) << "the column, written over four lines from line 4";
        expect(at(parts_file, 3) == std::vector<std::string>{"main/caption"});
        expect(at(main_file, 3).empty()) << "a line that built nothing";
        // Off (out of development mode), nothing is kept.
        Runtime plain;
        Js quiet(plain);
        expect(quiet.run(*js, mcpplibs::os::fs::utf8(file)).has_value());
        omui::Runtime& plain_view = *omui::abi::runtime_of(plain.rt);
        expect(plain_view.built_at(plain_view.reveal("main/title")).empty());
    };

    "Live Design's structured operations edit the TypeScript where each node was built: set, insert, remove — then commit writes it"_test = [] {
        // The language's own: where each node was built, and its editor's set, insert and remove on that call — run
        // through the player's sources as any designer runs them (the slot's stand-in is this program's designer).
        const auto dir = scratch_dir("lang-js-structured");
        const std::string source = R"ts(import { column, text, button, mount } from "openmui";
const title: string = "Settings";
mount("main", column({ gap: 8 }, [
  text({ id: "title", text: title }),
  button({ id: "save", text: "Save" }),
  text({ id: "note", text: "Changes apply at once" }),
]));
)ts";
        std::ofstream(dir / "app.ts", std::ios::binary) << source;
        Runtime r;
        omui::Runtime& view = *omui::abi::runtime_of(r.rt);
        omui::player::Manifest manifest;
        manifest.id = "org.openmui.structured";
        manifest.base = dir;
        manifest.scripts = {{"ts", "app.ts"}};
        omui::player::Player app(view, manifest, {lang::js::typescript()}, {.design = true});
        auto started = app.start();
        expect(started.has_value()) << (started ? "" : started.error());
        const auto settle = [&] {
            for (int frame = 0, quiet = 0; frame < 5000 && quiet < 3; ++frame) {
                const bool moving = r.frame();
                quiet = app.idle() && !moving ? quiet + 1 : 0;
                (void)lang::js::let_page_run();  // the script thread's; on the Web the page's, its microtasks among them
            }
        };
        settle();
        expect(eq(r.name_of("main/save"), std::string("Save")));
        const auto text_of = [&] { return app.text("app.ts").value_or(""); };
        // Where a node was built: its builder call's line and column (file:line:column).
        const auto place = [&](omui::NodeId node) {
            const std::string_view built = view.built_at(node);
            const auto column_at = built.rfind(':'), line_at = column_at == std::string_view::npos ? column_at : built.rfind(':', column_at - 1);
            std::size_t line = 0, column = 0;
            if (line_at != std::string_view::npos) {
                (void)std::from_chars(built.data() + line_at + 1, built.data() + column_at, line);
                (void)std::from_chars(built.data() + column_at + 1, built.data() + built.size(), column);
            }
            return std::pair{line, column};
        };
        const omui::player::Language* typescript = app.language_of("app.ts");
        expect(fatal(typescript != nullptr && typescript->edit.set && typescript->edit.insert && typescript->edit.remove)) << "TypeScript edits its builder calls";
        // The language's new text, run as an edit runs (the file untouched).
        const auto run = [&](std::expected<std::string, omui::Failure> text) {
            expect(text.has_value()) << (text ? "" : text.error().message);
            if (!text) return;
            const auto done = app.edit("app.ts", *text);
            expect(done.has_value()) << (done ? "" : done.error().message);
            settle();
        };

        // Where the save button was built, then a property set there.
        const auto [save_line, save_column] = place(view.reveal("main/save"));
        expect(eq(save_line, std::size_t{5})) << view.built_at(view.reveal("main/save"));
        run(typescript->edit.set(text_of(), save_line, save_column, "text", R"("Save all")"));
        expect(eq(r.name_of("main/save"), std::string("Save all"))) << "run at once";
        expect(text_of().contains(R"(  button({ id: "save", text: "Save all" }),)")) << text_of();
        // A child inserted after the title into the column (its call on line 3), laid out as its siblings; the note removed with its line.
        const auto [column_line, column_column] = place(view.parent(view.reveal("main/title")));
        expect(eq(column_line, std::size_t{3})) << "the column, built on line 3";
        run(typescript->edit.insert(text_of(), column_line, column_column, R"(text({ id: "hint", text: "Saved on every change" }))", 1));
        expect(eq(r.name_of("main/hint"), std::string("Saved on every change")));
        expect(text_of().contains("  text({ id: \"title\", text: title }),\n  text({ id: \"hint\", text: \"Saved on every change\" }),\n  button(")) << text_of();
        const auto [note_line, note_column] = place(view.reveal("main/note"));
        run(typescript->edit.remove(text_of(), note_line, note_column));
        expect(eq(r.name_of("main/note"), std::string("<none>")));
        expect(!text_of().contains("Changes apply at once") && text_of().contains("Save all\" }),\n]));")) << text_of();
        // The file is untouched until commit writes it — the TypeScript the one source.
        expect(eq(file_text(dir / "app.ts"), source));
        const auto committed = app.commit_edits();
        expect(committed.has_value()) << (committed ? "" : committed.error().message);
        expect(eq(file_text(dir / "app.ts"), text_of()));
        auto checked = mlibs::ts::compile(dir / "app.ts");
        expect(checked.has_value()) << (checked ? "" : checked.error().text()) << " — what was written still compiles";
    };

    "a stand-in (Live Design's previews): the application again, headless, running texts it has not taken"_test = [] {
        const auto dir = scratch_dir("lang-js-stand-in");
        const std::string source = R"ts(import { column, text, mount } from "openmui";
mount("main", column({ gap: 8 }, [
  text({ id: "title", text: "Settings" }),
]));
)ts";
        std::ofstream(dir / "app.ts", std::ios::binary) << source;
        omui::player::Manifest manifest;
        manifest.id = "org.openmui.stand-in";
        manifest.base = dir;
        manifest.scripts = {{"ts", "app.ts"}};
        omui::Headless twin(omui::HeadlessOptions{.level = omui::HeadlessLevel::pixels, .size = {320, 240}});
        omui::player::Player shown(twin.runtime(), manifest, {lang::js::typescript()}, {});
        // Its scripts run on a thread of their own: waited for by time (a few frames
        // pass before QuickJS has begun), its frames stepped meanwhile.
        const auto settle = [&] {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
            while (!shown.idle() && std::chrono::steady_clock::now() < deadline) {
                (void)twin.step();
                (void)lang::js::let_page_run();  // the script thread's; on the Web the page's
            }
            twin.settle();
        };
        expect(shown.start().has_value());
        settle();
        const auto title = [&] {
            const auto node = omui::semantic::Tree(twin.runtime()).snapshot({.root = "main/title"});
            return node.nodes.empty() ? std::string("<none>") : node.nodes.front().name;
        };
        expect(eq(title(), std::string("Settings")));
        std::string next = source;
        next.replace(next.find("\"Settings\""), 10, "\"Preferences\"");
        auto ran = shown.show({{"app.ts", next}});
        expect(ran.has_value()) << (ran ? "" : ran.error());
        settle();
        expect(eq(title(), std::string("Preferences"))) << "the texts it was given";
    };

    "TypeScript: its types blanked in this process; its own modules imported by path, their types blanked too"_test = [] {
        const auto dir = scratch_dir("lang-js-ts");
        std::ofstream(dir / "label.ts", std::ios::binary) << R"ts(
export const label = (n: number): string => `${n} clicks`;
)ts";
        std::ofstream(dir / "main.ts", std::ios::binary) << R"ts(
import { signal, fmt, column, text, button, mount, type Signal } from "openmui";
import { label } from "./label";
interface Counter { count: Signal; }
const state: Counter = { count: signal(0) };
mount("main", column({ gap: 8 }, [
  text({ id: "caption", text: label(3) }),
  text({ text: fmt("{} clicks", state.count) }),
  button({ id: "inc", text: "+1", onActivated: (): void => state.count.update((v: number) => v + 1) }),
]));
)ts";
        auto js = mlibs::ts::compile(dir / "main.ts");
        expect(js.has_value()) << (js ? "" : js.error().text());
        if (!js) return;
        expect(js->find("from \"openmui\"") != std::string::npos && js->find("interface") == std::string::npos) << *js;
        expect(eq(std::ranges::count(*js, '\n'), std::ranges::count(file_text(dir / "main.ts"), '\n'))) << "the lines are the source's";
        Runtime r;
        Js script(r);
        auto ran = script.run(*js, mcpplibs::os::fs::utf8(dir / "main.ts"));
        expect(ran.has_value()) << (ran ? "" : ran.error().text());
        expect(eq(r.name_of("main/caption"), std::string("3 clicks")));
        expect(eq(r.act("main/inc", "activate"), std::int64_t{0}));
        r.settle(script.host);
        expect(eq(r.name_of("main/text:1"), std::string("1 clicks")));
        auto broken = mlibs::ts::compile(dir / "missing.ts");
        expect(!broken && !broken.error().text().empty());
    };

    "TypeScript from an editor's text: transformed, its types gone, openmui an import; an error names the line"_test = [] {
        auto js = mlibs::ts::compile_source(R"ts(
import { verb } from "openmui";
const half: number = 110;
verb("gift.wide", { effect: "read" }, (): { half: number } => ({ half }));
)ts", "wide.ts");
        expect(js.has_value()) << (js ? "" : js.error().text());
        if (!js) return;
        expect(js->find("from \"openmui\"") != std::string::npos && js->find(": number") == std::string::npos) << *js;
        auto broken = mlibs::ts::compile_source("const x: number = ;\n", "broken.ts");
        expect(!broken && broken.error().message.starts_with("broken.ts:1:19: ")) << (broken ? *broken : broken.error().text());
    };

    "CTS level S: every scenario records its pinned trace (spec/conformance/S, tests/cts.js)"_test = [] {
        // The shaper its layouts measure with, the program's root's to install (installed already: nothing changes):
        // run alone, no earlier case's host has installed it.
        expect(mlibs::text::harfbuzz::install().has_value()) << "the text shaper";
        if (!omui::native::find("fuzzy")) expect(omui::natives::fuzzy::define().has_value()) << "the official native module";
        expect(omui::themes::add_default().has_value() && omui::themes::add_compact().has_value()) << "the official themes";
        const std::string runner = file_text(std::filesystem::path(std::source_location::current().file_name()).parent_path().parent_path() / "cts.js");
        const auto declared = omui::cts::conform([&](const omui::cts::Scenario& scenario) -> Json {
            Runtime r;
            r.height = 480;  // the scenarios' viewport: 320 × 480
            Js js(r);
            auto ran = js.run(runner, "cts.js");
            expect(ran.has_value()) << (ran ? "" : ran.error().text());
            if (!ran) return Json::array();
            const Json trace = omui::cts::run(
                scenario, [&](std::string_view verb, const Json& args) { return invoke(r, verb, args); },
                [&] {
                    // Until the session is idle: an async native's answer is in flight too.
                    int quiet = 0;
                    for (int i = 0; i < 20000 && quiet < 3; ++i) {
                        // And until what the interface shows has settled too.
                        const bool moving = r.frame();
                        quiet = js.session.idle() && !moving ? quiet + 1 : 0;
                        (void)lang::js::let_page_run();  // the script thread's; on the Web the page's, its microtasks among them
                    }
                });
            expect(js.errors.empty()) << (js.errors.empty() ? "" : scenario.name + ": " + js.errors[0]);
            return trace;
        }, {.subject = "javascript"});
        expect(declared.has_value() && *declared >= 3u) << (declared ? "fewer than three scenarios" : declared.error().text());
    };

    "the TypeScript API over the registered components (design.api, D-145): the module's functions and every builder with its props and handlers"_test = [] {
        Runtime r;
        std::string catalog;
        (void)omuiCatalog(r.rt, collect, &catalog);
        const auto api = lang::js::typescript().describe(catalog);
        expect(api.contains("signal(initial, key?)") && api.contains("mount(slot, element)")) << api.substr(0, 400);
        // Each builder as the type checker reads it: the one declaration writer's text (omui.lang.ts:declare).
        expect(api.contains("export declare function button(props?: ButtonProps, children?: Children): View;") &&
               api.contains("onActivated?: Handler")) << api;
        expect(api.contains("export declare function textBox(")) << "builders in camel case";
    };
}};
