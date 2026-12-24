// The MCP server as an agent's client sees it: JSON-RPC lines in, lines out,
// against a running application (a headless H3 session on this thread, the
// server on another, over the real endpoint). An irreversible action is put
// to the person — refused to a client that cannot ask, asked by elicitation
// of one that can — and never done on the agent's word alone.
import std;
import omui.core;
import omui.mcp;
import omui.agent;
import omui.host.headless;
import omui.ui.base;
import meng.agent;
import openlifa.openas;
import mlibs.testing;
import mcpplibs.mtest;
import mlibs.base64;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;

namespace {

// The listing of verbs a tool above omui carries (as Meng Studio's `mstudio mcp` carries its designer's): two of them.
Value carried() {
    return parse_json(R"({"kind": "omui.ops", "version": 1, "product": "design", "tools": [
      {"name": "design.sources", "description": "The scripts and the text each runs", "effect": "read", "person": false, "delegated": false, "cost": "instant", "undo": "",
       "inputSchema": {"type": "object", "properties": {}, "required": []}},
      {"name": "design.edit", "description": "New text for a script, run at once", "effect": "reversible", "person": false, "delegated": false, "cost": "frame",
       "undo": "design.discard", "inputSchema": {"type": "object", "properties": {"path": {"type": "string"}, "text": {"type": "string"}}, "required": ["path", "text"]}}]})")
        .value();
}

std::string request(std::int64_t id, std::string_view method, Value params = Value(Value::Map{})) {
    Value v;
    v.set("jsonrpc", "2.0").set("id", id).set("method", method).set("params", std::move(params));
    return v.json();
}

std::string call(std::int64_t id, std::string_view tool, Value args = Value(Value::Map{})) {
    return request(id, "tools/call", Value{}.set("name", tool).set("arguments", std::move(args)));
}

std::string initialize(std::int64_t id, bool elicitation) {
    Value caps = Value(Value::Map{});
    if (elicitation) caps.set("elicitation", Value(Value::Map{}));
    Value p;
    p.set("protocolVersion", "2025-06-18").set("capabilities", std::move(caps)).set("clientInfo", Value{}.set("name", "Claude Code").set("version", "2"));
    return request(id, "initialize", std::move(p));
}

// A client: lines to send, what came back; a request the server makes (an
// elicitation) answered by `answer`.
struct Client final : mcp::Transport {
    std::deque<std::string>                           in;
    std::vector<Value>                                out;
    std::function<std::optional<Value>(const Value&)> answer;
    std::mutex                                        lock;

    std::optional<std::string> read() override {
        std::scoped_lock g(lock);
        if (in.empty()) return std::nullopt;
        std::string l = std::move(in.front());
        in.pop_front();
        return l;
    }
    void write(std::string_view line) override {
        auto v = parse_json(line);
        expect(v.has_value()) << std::string(line);
        if (!v) return;
        std::scoped_lock g(lock);
        out.push_back(*v);
        if (v->get("method") && v->get("id") && answer)
            if (auto reply = answer(*v)) {
                Value r;
                r.set("jsonrpc", "2.0").set("id", *v->get("id")).set("result", std::move(*reply));
                in.push_front(r.json());
            }
    }
    // The response to request `id`.
    const Value* reply(std::int64_t id) const {
        for (const Value& v : out)
            if (!v.get("method") && v.get("id") && v.get("id")->as_int(-1) == id) return &v;
        return nullptr;
    }
    std::string text(std::int64_t id) const {
        const Value* r = reply(id);
        const Value* res = r ? r->get("result") : nullptr;
        const Value* c = res ? res->get("content") : nullptr;
        return c && c->list() && !c->list()->empty() ? std::string(c->list()->front().get("text")->as_string()) : std::string();
    }
    bool error(std::int64_t id) const {
        const Value* r = reply(id);
        const Value* res = r ? r->get("result") : nullptr;
        return res && res->get("isError") && res->get("isError")->as_bool();
    }
};

// Serves `client` on a thread while the application runs frames here.
void serve(Headless& h, mcp::Server& server, Client& client) {
    std::atomic<bool> done{false};
    std::jthread t([&] {
        server.serve(client);
        done = true;
    });
    for (int i = 0; i < 10000 && !done; ++i) {
        h.step();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    t.join();
}

// A subject beside the window: a letter, written by its own operation.
struct Letter final : meng::agent::Subject {
    std::string text = "Dear Ada";
    [[nodiscard]] std::string_view name() const noexcept override { return "letter"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "test.letter@0.1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override {
        static constexpr std::array<std::string_view, 1> written{R"({"op":"letter.write","text":"Dear Ada"})"};
        static const std::array<meng::agent::control::CatalogEntry, 1> listed{
            {{{"letter.write", openas::Effect::reversible, false}, "Write the letter", {}, "json", meng::agent::control::Cost::instant, "the text before", false, false, false, written}}};
        return listed;
    }
    void operate(std::string_view, const meng::agent::Request& request, meng::agent::Answer& answer) override {
        text = std::string(request["text"].text().value_or(""));
        answer.data("{}");
        answer.result();
    }
};

struct Notes {
    Headless h;
    int      deleted = 0;
    bool     pinned = false;

    explicit Notes(const std::filesystem::path& dir) : h([&] {
          // This program makes its own host: it is its root, and installs the agent surface (K6) — without it no
          // endpoint is served, and the cases against a running application skip.
          omui::agent::install();
          HeadlessOptions o;
          o.level = HeadlessLevel::session;
          o.size = {320, 160};
          o.app = "org.openmui.test-notes";
          o.endpoint_directory = dir;
          return o;
      }()) {
        (void)h.runtime().verbs().add({"notes.delete", "Delete every note", Effect::irreversible, "yes", {}}, [this](const Value&) -> VerbResult {
            ++deleted;
            return Value{};
        });
        (void)h.runtime().verbs().add({"notes.pin", "Pin the first note", Effect::reversible, "", {}}, [this](const Value&) -> VerbResult {
            pinned = true;
            return Value{}.set("pinned", 1);
        });
        h.mount("notes", column({.padding = 8, .gap = 4}, {
                                     text({.id = "title", .text = "Notes"}),
                                     box({.id = "delete", .width = 80, .height = 24, .background = "danger", .label = "Delete all"})
                                         .prop("verb", Source{Value("notes.delete"), {}, {}}),
                                 }));
        h.step();
    }
};

}  // namespace

UTest cases{"mcp", [] {

    "the protocol: initialize (the version asked for, the client named), tools, ping, and errors as JSON-RPC's"_test = [] {
        mcp::Server server({.directory = scratch_dir("mcp-empty"), .verbs = {carried()}, .every_tool = true});
        Client c;
        Value p;
        p.set("protocolVersion", "2025-03-26").set("capabilities", Value(Value::Map{})).set("clientInfo", Value{}.set("name", "Claude Code"));
        c.in = {request(1, "initialize", std::move(p)),
                R"({"jsonrpc":"2.0","method":"notifications/initialized"})",
                request(2, "tools/list"),
                request(3, "ping"),
                request(4, "frobnicate"),
                "{not json",
                call(5, "ui_nothing"),
                call(6, "ui_apps"),
                call(7, "ui_snapshot")};
        server.serve(c);
        const Value* init = c.reply(1);
        expect(init && init->get("result")) << "initialize answered";
        if (init && init->get("result")) {
            const Value& r = *init->get("result");
            expect(eq(std::string(r.get("protocolVersion")->as_string()), std::string("2025-03-26")));
            expect(r.get("capabilities")->get("tools") != nullptr) << "it offers tools";
            expect(eq(std::string(r.get("serverInfo")->get("name")->as_string()), std::string("openmui")));
        }
        const Value* tools = c.reply(2) ? c.reply(2)->get("result")->get("tools") : nullptr;
        expect(tools && tools->list() && tools->list()->size() == 41) << "twenty ui_* tools (ui_apps and nineteen of the protocol's operations), the two carried verbs, runtime generation's sixteen and the tasks' three (nothing runs: all listed)";
        if (tools && tools->list()) {
            std::set<std::string> names;
            for (const Value& t : *tools->list()) {
                names.insert(std::string(t.get("name")->as_string()));
                expect(t.get("inputSchema") && t.get("inputSchema")->get("type")->as_string() == "object") << "an object schema";
            }
            expect((names == std::set<std::string>{"ui_apps", "ui_snapshot", "ui_find", "ui_act", "ui_invoke", "ui_undo", "ui_transaction", "ui_preview",
                                                  "ui_wait", "ui_capture", "ui_drew", "ui_intend", "ui_input", "ui_clock", "ui_describe", "ui_redo",
                                                  "ui_timeline", "ui_explain", "ui_reload", "ui_record", "design_sources", "design_edit",
                                                  "generate_surfaces", "generate_draft", "generate_preview", "generate_commit", "generate_restore",
                                                  "generate_versions", "generate_drafts", "generate_discard", "generate_a2ui", "generate_actions", "generate_keep", "generate_pieces", "generate_forget", "generate_export", "generate_import", "generate_replay", "job_list", "job_status", "job_cancel"}));
            // The hints are the catalog's effects (omui.ops.xdef.ts): reads, changes, and what runs what it names.
            const auto hint = [&](std::string_view tool, std::string_view key) {
                for (const Value& t : *tools->list())
                    if (t.get("name")->as_string() == tool) return t.get("annotations")->get(key)->as_bool();
                return false;
            };
            expect(hint("ui_snapshot", "readOnlyHint") && hint("ui_capture", "readOnlyHint") && hint("ui_describe", "readOnlyHint") && hint("ui_intend", "readOnlyHint")) << "reads";
            expect(!hint("ui_clock", "readOnlyHint") && !hint("ui_clock", "destructiveHint") && !hint("ui_input", "readOnlyHint")) << "reversible";
            expect(!hint("ui_act", "readOnlyHint") && hint("ui_act", "destructiveHint") && hint("ui_invoke", "destructiveHint")) << "delegated: at most irreversible";
            // A carried listing's, from its effects (Meng Studio's designer's, under `mstudio mcp`): an edit takes the script's path and text, and is undone.
            expect(hint("design_sources", "readOnlyHint") && !hint("design_edit", "readOnlyHint") && !hint("design_edit", "destructiveHint")) << "design: reads and edits";
            for (const Value& t : *tools->list())
                if (t.get("name")->as_string() == "design_edit") {
                    const Value* properties = t.get("inputSchema")->get("properties");
                    expect(properties->get("path") && properties->get("text") && properties->get("app")) << t.json();
                    expect(t.get("description")->as_string().contains("the application's verb design.edit")) << t.json();
                }
        }
        expect(c.reply(3) && c.reply(3)->get("result")) << "ping";
        expect(c.reply(4) && c.reply(4)->get("error")->get("code")->as_int() == -32601) << "an unknown method";
        expect(std::ranges::any_of(c.out, [](const Value& v) { return v.get("error") && v.get("error")->get("code")->as_int() == -32700; })) << "not JSON";
        expect(c.reply(5) && c.reply(5)->get("error")->get("code")->as_int() == -32602) << "an unknown tool";
        expect(!c.error(6) && c.text(6).contains("no openmui application is running")) << c.text(6);
        expect(c.error(7) && c.text(7).contains("no openmui application is running")) << c.text(7);
        expect(eq(c.out.size(), std::size_t{8}));  // the notification is not answered
    };

    "tools/list leaves out the listings' tools no running application offers: an application without its designer gets no design_* (W4)"_test = [] {
        const auto dir = scratch_dir("mcp-offered");
        Notes notes(dir);
        if (!notes.h.endpoint()) {
            std::println("    skipped: local endpoints are not supported here");
            return;
        }
        mcp::Server server({.directory = dir, .verbs = {carried()}, .every_tool = true});
        Client c;
        c.in = {initialize(1, false), request(2, "tools/list"), call(3, "design_sources")};
        serve(notes.h, server, c);
        const Value* tools = c.reply(2) ? c.reply(2)->get("result")->get("tools") : nullptr;
        expect(tools && tools->list() && tools->list()->size() == 20) << (tools ? tools->json() : std::string("<none>"));
        expect(eq(server.tools().size(), std::size_t{41})) << "every tool still known";
        expect(c.reply(3) && c.error(3)) << "a tool not listed answers as a verb the application lacks";
    };

    "lean by default (C7): the few tools most tasks use, and find finding the rest by intent and running them"_test = [] {
        const auto dir = scratch_dir("mcp-lean");
        Notes notes(dir);
        if (!notes.h.endpoint()) return;
        auto volume = signal(30.0);
        notes.h.mount("prefs", column({.gap = 4}, {slider({.id = "volume", .label = "Volume", .step = 5.0, .value = volume, .width = 120})}));
        notes.h.step();
        mcp::Server server({.directory = dir});
        Client c;
        c.in = {initialize(1, false),
                request(2, "tools/list"),
                call(3, "find", Value{}.set("q", "pause the time and step one frame of the animation")),
                call(4, "find", Value{}.set("q", "why did nothing happen when I pressed it")),
                call(5, "find", Value{}.set("tool", "ui_describe")),
                call(6, "find"),
                call(7, "find", Value{}.set("tool", "ui_nothing")),
                call(8, "ui_clock"),
                // several in order in one call, checked by what must hold after; the first that fails ends them
                call(9, "ui_act", Value{}.set("steps", Value(Value::List{Value{}.set("node", "prefs/volume").set("action", "set_value").set("args", Value{}.set("value", 40.0)),
                                                                   Value{}.set("node", "prefs/volume").set("action", "set_value").set("args", Value{}.set("value", 50.0))}))
                                     .set("expect", Value(Value::List{Value{}.set("q", Value{}.set("id", "prefs/volume").set("value", 50))}))),
                call(10, "ui_act", Value{}.set("steps", Value(Value::List{Value{}.set("node", "prefs/volume").set("action", "set_value").set("args", Value{}.set("value", 55.0)),
                                                                    Value{}.set("node", "prefs/nothing").set("action", "activate")})))};
        serve(notes.h, server, c);
        const Value* init = c.reply(1) ? c.reply(1)->get("result") : nullptr;
        expect(init && init->get("instructions") && init->get("instructions")->as_string().contains("find (`q`) finds the rest")) << (init ? init->json() : std::string());
        const Value* tools = c.reply(2) ? c.reply(2)->get("result")->get("tools") : nullptr;
        std::set<std::string> names;
        if (tools && tools->list())
            for (const Value& listed : *tools->list()) names.insert(std::string(listed.get("name")->as_string()));
        expect((names == std::set<std::string>{"ui_apps", "ui_snapshot", "ui_find", "ui_act", "ui_invoke", "ui_transaction", "ui_preview", "ui_wait", "ui_capture", "ui_undo", "find"}))
            << (tools ? tools->json() : std::string("<none>"));
        expect(!c.error(3) && c.text(3).starts_with("- ui_clock") && c.text(3).contains("args: ")) << c.text(3);
        expect(!c.error(4) && c.text(4).starts_with("- ui_explain")) << c.text(4);
        expect(!c.error(5) && c.text(5).contains("- notes.pin (")) << "run by name: " << c.text(5);
        expect(!c.error(6) && c.text(6).contains("ui_explain") && !c.text(6).contains("ui_preview") && !c.text(6).contains("design_edit")) << "the names, what runs offers: " << c.text(6);
        expect(c.error(7) && c.text(7).contains("find with `q`")) << c.text(7);
        expect(c.reply(8) && !c.error(8)) << "a tool not listed still answers by name";
        expect(!c.error(9) && c.text(9).starts_with("done: 2 steps in order, 1 expectation held") && c.text(9).contains("~ prefs/volume value: 30 → 50")) << c.text(9);
        expect(c.error(10) && c.text(10).contains("the 1 step before it stays done") && volume.peek() == 55) << c.text(10);
        expect(init && init->get("instructions")->as_string().contains("Its tree now") && init->get("instructions")->as_string().contains("prefs/volume")) << "the whole tree, when it fits";
    };

    "an application's own subjects: said at the start, found by intent with their requests, asked as they are written; a wrong request is answered with what to send"_test = [] {
        const auto dir = scratch_dir("mcp-subjects");
        Letter letter;
        Notes notes(dir);
        if (!notes.h.endpoint()) return;
        notes.h.runtime().add_subject(letter);
        notes.h.step();
        mcp::Server server({.directory = dir});
        Client c;
        c.in = {initialize(1, false),
                request(2, "tools/list"),
                call(3, "find", Value{}.set("q", "write the letter anew")),
                call(4, "ask", Value{}.set("request", Value{}.set("op", "letter.write").set("text", "Dear Bo"))),
                call(5, "ask", Value{}.set("request", Value{}.set("op", "letter.burn"))),
                call(6, "ask", Value{}.set("text", "Dear Cy"))};
        serve(notes.h, server, c);
        const Value* init = c.reply(1) ? c.reply(1)->get("result") : nullptr;
        expect(init && init->get("instructions") && init->get("instructions")->as_string().contains("its subjects (letter)")) << (init ? init->json() : std::string());
        expect(c.reply(2) && c.reply(2)->json().contains(R"("name":"ask")")) << "listed where there is something to ask";
        expect(!c.error(3) && c.text(3).starts_with("- letter.write (letter)") && c.text(3).contains(R"(ask {"op":"letter.write")")) << c.text(3);
        expect(!c.error(4) && letter.text == "Dear Bo") << c.text(4);
        expect(c.error(5) && letter.text == "Dear Bo" && c.text(5).contains("ask {")) << "what to send instead: " << c.text(5);
        expect(c.error(6) && c.text(6).contains("find (`q`")) << c.text(6);
        notes.h.runtime().remove_subject(letter);
    };

    "against a running application: apps, the tree, find, a verb, wait, capture — and an irreversible action refused to a client that cannot ask"_test = [] {
        const auto dir = scratch_dir("mcp-app");
        Notes notes(dir);
        if (!notes.h.endpoint()) {
            std::println("    skipped: local endpoints are not supported here");
            return;
        }
        std::vector<Value> journal;
        mcp::Server server({.directory = dir, .journal = [&](const Value& e) { journal.push_back(e); }});
        Client c;
        c.in = {initialize(1, false),
                call(2, "ui_apps"),
                call(3, "ui_snapshot", Value{}.set("interactive", true)),
                call(4, "ui_find", Value{}.set("q", Value{}.set("name", "Delete*"))),
                call(5, "ui_act", Value{}.set("node", "notes/delete").set("action", "activate")),
                call(6, "ui_invoke", Value{}.set("verb", "notes.pin")),
                call(7, "ui_wait", Value{}.set("settled", true).set("timeout", 2)),
                call(8, "ui_capture", Value{}.set("node", "notes/delete")),
                call(9, "ui_snapshot", Value{}.set("app", "org.openmui.test-notes").set("root", "notes/nowhere")),
                call(10, "ui_act", Value{}.set("node", "notes/delete")),
                call(11, "ui_describe")};
        serve(notes.h, server, c);
        // Said at connect (C7): the one running application's interactive outline and its verbs, before any tool.
        const Value* result = c.reply(1) ? c.reply(1)->get("result") : nullptr;
        const std::string said = result && result->get("instructions") ? std::string(result->get("instructions")->as_string()) : std::string();
        expect(said.contains("org.openmui.test-notes") && said.contains("notes/delete") && said.contains("(irreversible)") && said.contains("- notes.pin ("))
            << said;
        expect(!c.error(11) && c.text(11).contains("- notes.pin (")) << c.text(11);
        expect(c.text(2).contains("org.openmui.test-notes")) << c.text(2);
        expect(c.text(3).contains("notes/delete") && c.text(3).contains("(irreversible)") && !c.text(3).contains("notes/title")) << c.text(3);
        expect(c.text(4).starts_with("1 found") && c.text(4).contains("\"Delete all\"")) << c.text(4);
        expect(c.error(5) && c.text(5).contains("needs the user's confirmation") && c.text(5).contains("\"answer\": \"yes\"")) << c.text(5);
        expect(eq(notes.deleted, 0));
        expect(!c.error(6) && notes.pinned && c.text(6).contains("\"pinned\":1")) << c.text(6);
        expect(c.text(6).contains("no semantic change")) << "what the step changed comes back with it: " + c.text(6);
        expect(!c.error(7)) << c.text(7);
        const Value* shot = c.reply(8) ? c.reply(8)->get("result")->get("content") : nullptr;
        expect(shot && shot->list() && shot->list()->size() == 2) << "a text and an image";
        if (shot && shot->list() && shot->list()->size() == 2) {
            const Value& image = (*shot->list())[1];
            expect(image.get("type")->as_string() == "image" && image.get("mimeType")->as_string() == "image/png");
            expect(image.get("data")->as_string().starts_with("iVBORw0KGgo")) << "a PNG, in base64";
        }
        expect(c.error(9) && c.text(9).contains("no node")) << c.text(9);
        expect(c.error(10) && c.text(10).contains("needs `node` and `action`")) << c.text(10);
        // The agent as the client named itself.
        expect(!journal.empty() && journal.front().get("actor")->as_string() == "agent:claude-code");
        const auto actions = notes.h.runtime().action_journal();
        expect(!actions.empty() && actions.back().actor == "agent:claude-code") << (actions.empty() ? "" : actions.back().actor);
    };

    "input as a person gives it: a click through hit testing, what it hit and did, as the agent's"_test = [] {
        const auto dir = scratch_dir("mcp-input");
        int pressed = 0;
        Headless h([&] {
            HeadlessOptions o;
            o.level = HeadlessLevel::session;
            o.size = {200, 80};
            o.app = "org.openmui.test-input";
            o.endpoint_directory = dir;
            o.agent_input = true;
            return o;
        }());
        if (!h.endpoint()) return;
        h.mount("main", column({.padding = 8}, {box({.id = "go", .width = 80, .height = 24, .label = "Go",
                                                     .on = {{"press", [&](const Value&) { ++pressed; }}}})}));
        h.step();
        mcp::Server server({.directory = dir});
        Client c;
        c.in = {initialize(1, false),
                call(2, "ui_input", Value{}.set("events", Value(Value::List{Value{}.set("type", "click").set("node", "main/go")}))),
                call(3, "ui_input", Value{}.set("events", Value(Value::List{Value{}.set("type", "click").set("x", 190).set("y", 70)}))),
                call(4, "ui_input", Value{}.set("events", Value(Value::List{Value{}.set("type", "fly")}))),
                call(5, "ui_clock", Value{}.set("action", "pause"))};
        serve(h, server, c);
        expect(!c.error(2) && c.text(2).contains("pressed at") && c.text(2).contains("main/go button \"Go\"") &&
                  c.text(2).contains("action: activate on main/go by agent:claude-code;via=service:input")) << c.text(2);
        expect(eq(pressed, 1));
        expect(!c.error(3) && c.text(3).contains("no action was journaled")) << c.text(3);
        expect(c.error(4) && c.text(4).contains("not an input event")) << c.text(4);
        expect(!c.error(5) && c.text(5).contains("\"paused\":true")) << c.text(5);
    };

    "the other ways (D-142): the same application as computer use and an accessibility tree offer it — devices, a picture, refs; no operations"_test = [] {
        expect(mcp::way_named("a11y-tree") == mcp::Way::accessibility_tree && mcp::way_named("screenshot") == mcp::Way::screenshot && !mcp::way_named("pixels"));
        const auto dir = scratch_dir("mcp-ways");
        int pressed = 0;
        Headless h([&] {
            HeadlessOptions o;
            o.level = HeadlessLevel::session;
            o.size = {200, 80};
            o.app = "org.openmui.test-ways";
            o.endpoint_directory = dir;
            o.agent_input = true;
            return o;
        }());
        if (!h.endpoint()) return;
        h.mount("main", column({.padding = 8}, {box({.id = "go", .width = 80, .height = 24, .label = "Go", .on = {{"press", [&](const Value&) { ++pressed; }}}})}));
        h.step();
        const auto names = [](const Value::List& tools) {
            std::set<std::string> out;
            for (const Value& tool : tools) out.insert(std::string(tool.get("name")->as_string()));
            return out;
        };
        const std::set<std::string> devices{"screenshot", "click", "double_click", "drag", "type", "key", "scroll"};
        expect(names(mcp::Server({.way = mcp::Way::screenshot, .directory = dir}).tools()) == devices) << "computer use: a picture and devices";
        mcp::Server server({.way = mcp::Way::accessibility_tree, .directory = dir});
        auto with_tree = devices;
        with_tree.insert({"accessibility_tree", "click_ref"});
        expect(names(server.tools()) == with_tree) << "and the tree, by ref";
        Client c;
        c.in = {initialize(1, false), call(2, "accessibility_tree"), call(3, "click_ref", Value{}.set("ref", "main/go")), call(4, "screenshot"),
                call(5, "ui_snapshot"), call(6, "click")};
        serve(h, server, c);
        const Value* init = c.reply(1) ? c.reply(1)->get("result") : nullptr;
        expect(init && !init->get("instructions")) << "nothing said of the application beyond the tools";
        expect(!c.error(2) && c.text(2).contains("\"ref\":\"main/go\"") && c.text(2).contains("\"role\":\"button\"") && c.text(2).contains("\"name\":\"Go\"") &&
               c.text(2).contains("\"bounds\"") && !c.text(2).contains("\"actions\"")) << c.text(2);
        expect(!c.error(3) && c.text(3) == "done" && pressed == 1) << c.text(3);
        const Value* shot = c.reply(4) ? c.reply(4)->get("result")->get("content") : nullptr;
        expect(shot && shot->list() && shot->list()->size() == 2 && (*shot->list())[1].get("data")->as_string().starts_with("iVBORw0KGgo")) << "a PNG";
        expect(c.reply(5) && c.reply(5)->get("error")) << "no semantic tools on this way";
        expect(c.error(6) && c.text(6).contains("needs `x`")) << c.text(6);
    };

    "a client that can ask: the person allows — done, with the person in the actor; declines — nothing done"_test = [] {
        const auto dir = scratch_dir("mcp-elicit");
        Notes notes(dir);
        if (!notes.h.endpoint()) return;
        mcp::Server server({.directory = dir});
        Client c;
        std::vector<std::string> asked;
        int answers = 0;
        c.answer = [&](const Value& req) -> std::optional<Value> {
            if (req.get("method")->as_string() != "elicitation/create") return std::nullopt;
            asked.emplace_back(req.get("params")->get("message")->as_string());
            const bool allow = answers++ == 0;  // yes, then no
            return Value{}.set("action", "accept").set("content", Value{}.set("allow", allow));
        };
        c.in = {initialize(1, true),
                call(2, "ui_act", Value{}.set("node", "notes/delete").set("action", "activate")),
                call(3, "ui_act", Value{}.set("node", "notes/delete").set("action", "activate"))};
        serve(notes.h, server, c);
        expect(eq(asked.size(), std::size_t{2}));
        if (!asked.empty()) expect(asked[0].contains("agent:claude-code wants to") && asked[0].contains("irreversible")) << asked[0];
        expect(!c.error(2) && c.text(2).starts_with("done")) << c.text(2);
        expect(c.error(3) && c.text(3).contains("the user declined")) << c.text(3);
        expect(eq(notes.deleted, 1));
        const auto actions = notes.h.runtime().action_journal();
        const bool by_person = std::ranges::any_of(actions, [](const auto& a) { return a.actor == "agent:claude-code;via=person:user"; });
        expect(by_person) << "the person's yes is in the actor";
    };

    "dry runs, undo and transactions (S-12, S-13): planned, done, taken back"_test = [] {
        const auto dir = scratch_dir("mcp-undo");
        Notes notes(dir);
        if (!notes.h.endpoint()) return;
        auto pinned = signal(false);
        auto volume = signal(30.0);
        notes.h.mount("prefs", column({.gap = 4}, {toggle({.id = "pinned", .checked = pinned, .label = "Pinned"}),
                                                    slider({.id = "volume", .label = "Volume", .step = 5.0, .value = volume, .width = 120})}));
        notes.h.step();
        mcp::Server server({.directory = dir});
        Client c;
        const Value steps = Value(Value::List{Value{}.set("node", "prefs/pinned").set("action", "toggle"),
                                              Value{}.set("node", "prefs/volume").set("action", "set_value").set("args", Value{}.set("value", 60.0)),
                                              Value{}.set("node", "prefs/volume").set("action", "set_value").set("args", Value{}.set("value", "loud"))});
        c.in = {initialize(1, false),
                call(2, "ui_act", Value{}.set("node", "prefs/pinned").set("action", "toggle").set("dry_run", true)),
                call(3, "ui_act", Value{}.set("node", "prefs/pinned").set("action", "toggle")),
                call(4, "ui_undo", Value{}.set("dry_run", true)),
                call(5, "ui_undo"),
                call(6, "ui_redo"),
                call(7, "ui_transaction", Value{}.set("steps", steps).set("dry_run", true)),
                call(8, "ui_transaction", Value{}.set("steps", steps)),
                call(9, "ui_transaction", Value{}.set("steps", Value(Value::List{(*steps.list())[0], (*steps.list())[1]})).set("label", "quiet")),
                call(10, "ui_act", Value{}.set("node", "notes/delete").set("action", "activate").set("dry_run", true)),
                // the steps and their check in one call (C7): held, done with what changed; not held, nothing stays
                call(11, "ui_transaction", Value{}.set("steps", Value(Value::List{Value{}.set("node", "prefs/volume").set("action", "set_value").set("args", Value{}.set("value", 80.0))}))
                                              .set("expect", Value(Value::List{Value{}.set("q", Value{}.set("id", "prefs/volume").set("value", 80.0))})).set("label", "checked")),
                call(12, "ui_transaction", Value{}.set("steps", Value(Value::List{Value{}.set("node", "prefs/volume").set("action", "set_value").set("args", Value{}.set("value", 90.0))}))
                                              .set("expect", Value(Value::List{Value{}.set("q", Value{}.set("id", "prefs/volume").set("value", 95.0))})))};
        serve(notes.h, server, c);
        expect(!c.error(2) && c.text(2).contains("it would run (reversible); value false → true; it can be undone")) << c.text(2);
        expect(!c.error(3)) << c.text(3);
        expect(!c.error(4) && c.text(4).contains("it would undo toggle on 'prefs/pinned'")) << c.text(4);
        expect(!c.error(5) && c.text(5).starts_with("undone: toggle on 'prefs/pinned'")) << c.text(5);
        expect(!c.error(6) && c.text(6).starts_with("redone")) << c.text(6);
        expect(!c.error(7) && c.text(7).starts_with("dry run: 3 steps — it would fail (reversible)") && c.text(7).contains("- set_value on prefs/volume: it would fail: ")) << c.text(7);
        expect(c.error(8) && c.text(8).contains("step 3") && c.text(8).contains("nothing of it stays")) << c.text(8);
        expect(!c.error(9) && c.text(9).contains("as one step (quiet)")) << c.text(9);
        expect(!c.error(10) && c.text(10).contains("confirmation") && notes.deleted == 0) << c.text(10);
        expect(!c.error(11) && c.text(11).contains("as one step (checked), 1 expectation held") && c.text(11).contains("~ prefs/volume value: 60 → 80")) << c.text(11);
        expect(c.error(12) && c.text(12).contains("expectation 1") && c.text(12).contains("was taken back")) << c.text(12);
        expect(!pinned.peek() && volume.peek() == 80) << std::format("{} {}", pinned.peek(), volume.peek());
        const History h = notes.h.runtime().history(notes.h.runtime().root());
        expect(h.undo.size() >= 2 && h.undo.back().label == "checked" && h.undo[h.undo.size() - 2].label == "quiet" && h.undo[h.undo.size() - 2].steps == 2);
    };

    "shown before it is allowed (Part 2 A): the picture before and after, the changes, the step that asks the person not done — nothing stays"_test = [] {
        const auto dir = scratch_dir("mcp-preview");
        Notes notes(dir);
        if (!notes.h.endpoint()) return;
        auto pinned = signal(false);
        auto volume = signal(30.0);
        notes.h.mount("prefs", column({.gap = 4}, {toggle({.id = "pinned", .checked = pinned, .label = "Pinned"}),
                                                    slider({.id = "volume", .label = "Volume", .step = 5.0, .value = volume, .width = 120})}));
        notes.h.step();
        const std::size_t journaled = notes.h.runtime().action_journal().size();
        const auto level = notes.h.runtime().motion_level();
        mcp::Server server({.directory = dir});
        Client c;
        const Value steps = Value(Value::List{Value{}.set("node", "prefs/pinned").set("action", "toggle"),
                                              Value{}.set("node", "prefs/volume").set("action", "set_value").set("args", Value{}.set("value", 60.0)),
                                              Value{}.set("node", "notes/delete").set("action", "activate")});
        c.in = {initialize(1, false), call(2, "ui_preview", Value{}.set("steps", steps)),
                call(3, "ui_preview", Value{}.set("steps", Value(Value::List{Value{}.set("node", "prefs/nothing").set("action", "toggle")})))};
        serve(notes.h, server, c);
        const std::string text = c.text(2);
        expect(!c.error(2) && text.contains("the interface is as it was")) << text;
        expect(text.contains("changed prefs/pinned") && text.contains("\"checked\"") && text.contains("changed prefs/volume") && text.contains("60")) << "the changes the steps make, as a reader reads them: " + text;
        expect(text.contains("not done (asks the person): activate on notes/delete (irreversible)")) << text;
        const Value* r = c.reply(2);
        const Value* content = r && r->get("result") ? r->get("result")->get("content") : nullptr;
        expect(content && content->list() && content->list()->size() == 3) << "the words, then the picture before and the picture after";
        if (content && content->list() && content->list()->size() == 3) {
            expect((*content->list())[1].get("data")->as_string() != (*content->list())[2].get("data")->as_string()) << "the pictures differ: the change is seen";
            // Kept to look at: what the person is shown.
            for (std::size_t i : {1u, 2u})
                if (auto png = mlibs::base64::decode((*content->list())[i].get("data")->as_string()))
                    std::ofstream(dir / (i == 1 ? "before.png" : "after.png"), std::ios::binary)
                        .write(reinterpret_cast<const char*>(png->data()), static_cast<std::streamsize>(png->size()));
        }
        // Nothing stays: not the values, not the verb, no journal entry, no history, the motion level as it was.
        expect(!pinned.peek() && volume.peek() == 30 && notes.deleted == 0) << std::format("{} {} {}", pinned.peek(), volume.peek(), notes.deleted);
        expect(eq(notes.h.runtime().action_journal().size(), journaled));
        expect(notes.h.runtime().history(notes.h.runtime().root()).undo.empty()) << "no step of history";
        expect(notes.h.runtime().motion_level() == level && !notes.h.runtime().previewing());
        expect(c.error(3) && c.text(3).contains("nothing was done")) << c.text(3);
    };

    "what drew a pixel (Part 2 B): the node, the nodes it sits in, and the line of the program that built each"_test = [] {
        const auto dir = scratch_dir("mcp-drew");
        Notes notes(dir);
        if (!notes.h.endpoint()) return;
        const Rect box = notes.h.runtime().screen_bounds(notes.h.runtime().find("notes/delete"));
        mcp::Server server({.directory = dir});
        Client c;
        c.in = {initialize(1, false),
                call(2, "ui_drew", Value{}.set("at", Value(Value::List{Value(box.x + box.width / 2), Value(box.y + box.height / 2)}))),
                call(3, "ui_drew", Value{}.set("at", Value(Value::List{Value(310.0), Value(150.0)})))};
        serve(notes.h, server, c);
        const std::string text = c.text(2);
        expect(!c.error(2) && text.starts_with("notes/delete drew")) << text;
        expect(text.contains("built at") && text.contains("mcp_test.cpp:")) << "the line of this test that built the box: " + text;
        expect(!c.error(3) && c.text(3).contains("background")) << c.text(3);
    };

    "saying what it is about to do (openas §4.4) and handing back (§5.3): the note the person's screen shows, as the agent's; nothing changes"_test = [] {
        const auto dir = scratch_dir("mcp-intend");
        Notes notes(dir);
        if (!notes.h.endpoint()) return;
        const auto journaled = notes.h.runtime().action_journal().size();
        mcp::Server server({.directory = dir, .actor = "agent:guide"});
        Client c;
        c.in = {initialize(1, false), call(2, "ui_intend", Value{}.set("text", "Pin the first note, then delete the old ones").set("node", "notes/pin")),
                call(3, "ui_intend", Value{}), call(4, "ui_intend", Value{}.set("text", "Pinned one; two old notes left: are they yours?").set("hands_back", true)),
                call(5, "ui_intend", Value{}.set("text", ""))};
        serve(notes.h, server, c);
        expect(!c.error(2) && c.text(2).contains("said")) << c.text(2);
        expect(c.error(3)) << "text is needed";
        expect(!c.error(4) && c.text(4).contains("handed back")) << c.text(4);
        expect(!c.error(5) && c.text(5).contains("withdrawn")) << c.text(5);
        expect(notes.h.runtime().agent_notes().empty()) << "withdrawn at the end";
        expect(eq(notes.h.runtime().action_journal().size(), journaled));
    };

    "an application's verbs as tools from its listing (ops-gen): schemas, hints, invoked, confirmed by the person"_test = [] {
        const auto dir = scratch_dir("mcp-listing");
        // A listing as ops-gen writes one for the notes' verbs.
        const auto file = dir / "notes.ops.json";
        {
            std::ofstream out(file, std::ios::binary);
            out << R"({"kind": "omui.ops", "version": 1, "product": "notes", "doc": "Notes", "tools": [
  {"name": "notes.pin", "description": "Pin the first note", "effect": "reversible", "person": false, "delegated": false, "cost": "instant",
   "undo": "notes.unpin", "undoable": false, "cancellable": false, "result": "", "inputSchema": {"type": "object", "properties": {}, "required": []}},
  {"name": "notes.delete", "description": "Delete every note", "effect": "irreversible", "person": false, "delegated": false, "cost": "instant",
   "undo": "none: gone", "undoable": false, "cancellable": false, "result": "", "inputSchema": {"type": "object", "properties": {}, "required": []}}
], "tiers": []})";
        }
        auto listing = mcp::read_listing(file);
        expect(listing.has_value()) << (listing ? "" : listing.error());
        if (!listing) return;
        {
            std::ofstream out(dir / "ui.ops.json", std::ios::binary);
            out << R"({"kind": "omui.ops", "tools": [{"name": "ui.snapshot"}]})";
        }
        const auto own = mcp::read_listing(dir / "ui.ops.json");
        expect(!own && own.error().contains("ui_* tools already")) << (own ? "accepted" : own.error());
        expect(!mcp::read_listing(dir / "nothing.ops.json")) << "a file that is not there";
        Notes notes(dir);
        if (!notes.h.endpoint()) return;
        mcp::Server server({.directory = dir, .listings = {*listing}});
        Client c;
        c.in = {initialize(1, false), request(2, "tools/list"), call(3, "notes_pin"), call(4, "notes_delete")};
        serve(notes.h, server, c);
        const Value* tools = c.reply(2) ? c.reply(2)->get("result")->get("tools") : nullptr;
        expect(tools && tools->list() && tools->list()->size() == 13) << "the ten everyday tools, the two listed (asked for: listed even when lean) and find";
        if (tools && tools->list() && tools->list()->size() == 13) {
            const Value& pin = (*tools->list())[10];
            const Value& del = (*tools->list())[11];
            expect(pin.get("name")->as_string() == "notes_pin" && pin.get("title")->as_string() == "notes.pin") << pin.json();
            expect(pin.get("inputSchema")->get("properties")->get("app") != nullptr) << "a call may name its application";
            expect(!pin.get("annotations")->get("readOnlyHint")->as_bool() && !pin.get("annotations")->get("destructiveHint")->as_bool()) << pin.json();
            expect(del.get("annotations")->get("destructiveHint")->as_bool() && std::string(del.get("description")->as_string()).contains("irreversible")) << del.json();
        }
        expect(!c.error(3) && notes.pinned) << c.text(3);
        expect(c.error(4) && c.text(4).contains("needs the user's confirmation") && notes.deleted == 0) << c.text(4);
    };

    "the outline: one node a line, children under their parent, states, values, effects and bounds"_test = [] {
        auto node = [](std::string id, std::string role, Value extra = Value(Value::Map{})) {
            Value v = std::move(extra);
            v.set("id", id).set("role", role);
            return v;
        };
        Value::List nodes{
            node("main", "group", Value{}.set("children", Value(Value::List{Value("main/save"), Value("main/dark")}))),
            node("main/save", "button",
                 Value{}.set("name", "Save").set("actions", Value(Value::List{Value{}.set("name", "activate").set("effect", "reversible")}))),
            node("main/dark", "checkbox",
                 Value{}
                     .set("name", "Dark")
                     .set("value", true)
                     .set("state", Value(Value::List{Value("checked")}))
                     .set("actions", Value(Value::List{Value{}.set("name", "toggle").set("effect", "reversible"),
                                                      Value{}.set("name", "erase").set("effect", "irreversible"),
                                                      Value{}.set("name", "approve").set("effect", "reversible").set("person", true)}))
                     .set("bounds", Value(Value::List{Value(10.4), Value(20.0), Value(30.0), Value(12.6)}))),
        };
        expect(eq(mcp::outline(nodes), std::string("main group\n"
                                                  "  main/save button \"Save\" {activate}\n"
                                                  "  main/dark checkbox \"Dark\" = true [checked] {toggle, erase (irreversible), approve (person)} @10,20 30x13\n")));
    };
}};
