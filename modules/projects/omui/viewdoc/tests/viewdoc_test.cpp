// View documents, as the design states them (view-data-files §3): the same
// tree as a builder (CTS S level), checking with located diagnostics,
// bindings, events, conditions and loops (virtualised in a list), slots,
// reloads that keep state, components defined by documents, the schema and
// the canonical format, and random documents that never crash the reader.
import std;
import mlibs.text.harfbuzz;
import mlibs.math;
import omui.viewdoc;
import omui.ui.base;
import omui.semantic;
import mrender.vector;
import mrender.raster;
import mrender.text;
import meng.agent;
import mlibs.testing;
import mcpplibs.mtest;

namespace omui {  // names this file uses unqualified, from their owner
using mlibs::log::LoggedRecord;
using mlibs::log::recent_logs;
using mlibs::log::set_log_history;
using mlibs::log::set_log_level;
using mlibs::log::Level;
using mlibs::log::log_level;
}

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;
namespace vd = omui::viewdoc;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

struct HostOptions {
    Size size{320, 200};
};

HostOptions options(Size size = {320, 200}) { return {.size = size}; }

// A host of the test's own: the runtime stepped at 60 frames a second, its
// semantic tree, a person's click on a node, the pixels of the last frame —
// what omui.host.headless does, without it: that host depends on omui.agent,
// which depends on this package.
class Host {
public:
    explicit Host(HostOptions given)
        : size_(given.size),
          runtime_([&] {
              RuntimeOptions made;
              made.fonts = &fonts();
              made.size = given.size;
              return made;
          }()),
          tree_(runtime_),
          glyphs_(fonts()) {}

    Runtime& runtime() noexcept { return runtime_; }
    semantic::Tree& tree() noexcept { return tree_; }
    FrameOutput step(std::vector<InputEvent> events = {}) {
        ++frame_;
        return runtime_.frame({seconds(static_cast<double>(frame_) / 60.0), std::move(events)});
    }
    NodeId mount(std::string_view slot, View view) { return runtime_.mount(slot, std::move(view)); }
    [[nodiscard]] seconds now() const noexcept { return seconds(static_cast<double>(frame_) / 60.0); }
    // Frames until nothing moves and no timer is due within `limit`.
    std::size_t settle(seconds limit = seconds(10)) {
        const seconds end = now() + limit;
        std::size_t frames = 0;
        while (true) {
            const FrameOutput out = step();
            ++frames;
            const bool timer_soon = out.next_timer && *out.next_timer <= end;
            if ((!out.animating && !timer_soon) || now() >= end) return frames;
        }
    }
    void key(Key pressed, Modifiers mods = {}) {
        KeyEvent down;
        down.key = pressed;
        down.mods = mods;
        KeyEvent up = down;
        up.kind = KeyKind::up;
        step({down, up});
    }
    void type(std::string_view text) { step({TextEvent{std::string(text)}}); }
    // A person's click at the middle of a node, as drawn.
    bool click(std::string_view id) {
        const NodeId node = runtime_.find(id);
        if (!runtime_.valid(node)) return false;
        const Rect drawn = runtime_.drawn_bounds(node);
        if (drawn.empty()) return false;
        PointerEvent down;
        down.kind = PointerKind::down;
        down.position = drawn.center();
        down.button = MouseButton::left;
        down.buttons = 1;
        PointerEvent up = down;
        up.kind = PointerKind::up;
        up.buttons = 0;
        PointerEvent move = down;
        move.kind = PointerKind::move;
        move.button = MouseButton::none;
        move.buttons = 0;
        step({move, down, up});
        return true;
    }
    const mrender::raster::Surface& pixels() {
        surface_ = mrender::raster::Surface(static_cast<int>(size_.width), static_cast<int>(size_.height));
        mrender::CpuOptions drawing;
        drawing.background = Color::white();
        (void)renderer_.render(runtime_.display_list(), surface_, {&runtime_.images(), &glyphs_}, drawing);
        return surface_;
    }

private:
    Size                        size_;
    Runtime                     runtime_;
    semantic::Tree              tree_;
    mrender::text::GlyphCache   glyphs_;
    mrender::CpuRenderer        renderer_;
    mrender::raster::Surface    surface_{1, 1};
    std::int64_t                frame_ = 0;
};

// Every semantic node under (and including) a node, in tree order.
void collect(Host& h, NodeId n, std::vector<spec::SemanticNode>& out) {
    out.push_back(h.runtime().semantic_node(n));
    for (NodeId c : h.runtime().children(n)) collect(h, c, out);
}

std::vector<spec::SemanticNode> tree_of(Host& h, std::string_view root = "main") {
    std::vector<spec::SemanticNode> out;
    collect(h, h.runtime().find(root), out);
    return out;
}

std::uint64_t pixels(Host& h) {
    Hash hash;
    const auto& px = h.pixels();
    for (int y = 0; y < px.height(); ++y) hash.bytes(std::as_bytes(std::span(px.row(y), static_cast<std::size_t>(px.width()))));
    return hash.value();
}

std::int64_t act(Host& h, std::string_view id, std::string_view action, Value args = {}, std::string answer = {}) {
    Invocation call;
    call.args = std::move(args);
    call.answer = std::move(answer);
    call.actor = {"agent", "test", {}};
    auto e = h.tree().act(id, action, call);
    h.step();
    return e.exit_code().value_or(-1);
}

std::string name_of(Host& h, std::string_view id) {
    auto n = h.tree().node(id);
    return n ? n->name : std::string("<none>");
}

vd::View load(Host& h, std::string_view text, std::source_location where = std::source_location::current()) {
    auto v = vd::View::load(h.runtime(), text, {.file = "test.view.xdef.json"});
    if (!v) {
        for (const auto& d : v.error()) expect(false, where) << d.text("test.view.xdef.json");
        std::abort();
    }
    return std::move(*v);
}

// The diagnostics of a text, which must include one with `code` (and, when
// given, at line:column, and with `hint` in its hint).
void diagnoses(std::string_view text, std::string_view code, std::string_view message, std::uint32_t line = 0, std::uint32_t column = 0,
               std::string_view hint = {}, std::source_location where = std::source_location::current()) {
    const vd::ReadResult r = vd::read(text);
    for (const vd::Diagnostic& d : r.diagnostics)
        if (d.code == code && d.message.find(message) != std::string::npos) {
            if (line && (d.line != line || d.column != column)) expect(false, where) << std::format("{}: expected at {}:{}", d.text(), line, column);
            if (!hint.empty() && d.hint.find(hint) == std::string::npos) expect(false, where) << std::format("{}: expected the hint `{}`", d.text(), hint);
            return;
        }
    std::string got;
    for (const vd::Diagnostic& d : r.diagnostics) got += "\n    " + d.text();
    expect(false, where) << std::format("expected [{}] `{}`; got:{}", code, message, got.empty() ? " nothing" : got);
}

std::string view_of(std::string_view root, std::string_view extra = {}) {
    return std::format(R"j({{"omui": "0.1", "view": {{{}"root": {}}}}})j", extra, root);
}

constexpr std::string_view counter = R"j({
  "omui": "0.1",
  "imports": ["omui.ui.base"],
  "view": {
    "name": "Counter",
    "signals": {"count": {"type": "int", "value": 0}},
    "root": {
      "type": "column",
      "props": {"gap": 8, "padding": 12},
      "children": [
        {"type": "text", "props": {"text": {"expr": "format('点击了 {} 次', count)"}}},
        {"type": "button", "id": "inc", "props": {"text": "加一"},
         "on": {"activated": [{"set": "count", "expr": "count + 1"}]}}
      ]
    }
  }
}
)j";

}  // namespace

UTest cases{"viewdoc", [] {
    register_base_components();

    "a document and its builder make the same tree and the same pixels (CTS S level)"_test = [] {
        Host doc(options()), code(options());
        auto view = load(doc, counter);
        view.mount(doc.runtime(), "main");

        auto count = signal(0);
        code.mount("main", column({.padding = 12, .gap = 8}, {
                               text({.text = fmt("点击了 {} 次", count)}),
                               button({.id = "inc", .text = "加一", .on_activated = [=] { count.update([](int c) { return c + 1; }); }}),
                           }));
        doc.step();
        code.step();
        expect(tree_of(doc) == tree_of(code)) << "the semantic trees are equal";
        expect(pixels(doc) == pixels(code)) << "the pixels are equal";
        expect(doc.click("main/inc"));
        expect(code.click("main/inc"));
        expect(eq(act(doc, "main/inc", "activate"), std::int64_t{0}));
        expect(eq(act(code, "main/inc", "activate"), std::int64_t{0}));
        doc.settle();
        code.settle();
        const auto a = tree_of(doc), b = tree_of(code);
        expect(a == b) << "and after a click and an agent's activation";
        expect(a.size() == 3 && a[1].name == "点击了 2 次") << (a.size() > 1 ? a[1].name : "");
        expect(pixels(doc) == pixels(code));
        expect(view.signal("count") && view.signal("count")->peek() == Value(2));
    };

    "diagnostics: where, what and how to fix it"_test = [] {
        diagnoses("{\"omui\": \"0.1\",\n \"view\": {\"root\": {\"type\": \"buton\"}}}", "unknown-type", "no component is named `buton`", 2, 28,
                  "did you mean `button`?");
        diagnoses(view_of(R"j({"type": "TextBox"})j"), "unknown-type", "`TextBox`", 0, 0, "component names are lower case: `text_box`");
        // One the application's closure left out (B7b): why, and how to carry it.
        omui::leave_out("stock_ticker");
        diagnoses(view_of(R"j({"type": "stock_ticker"})j"), "unknown-type", "`stock_ticker`", 0, 0, "import { stockTicker } from \"openmui\"");
        diagnoses(view_of(R"j({"type": "button", "id": "b", "props": {"txt": "x"}})j"), "unknown-property", "no property `txt`", 0, 0,
                  "did you mean `text`?");
        diagnoses(view_of(R"j({"type": "button", "id": "b", "props": {"disabled": "yes"}})j"), "type", "`disabled` is a bool");
        diagnoses(view_of(R"j({"type": "button", "id": "b", "props": {"variant": "huge"}})j"), "type", "`variant` is a enum", 0, 0,
                  "`primary`");
        diagnoses(view_of(R"j({"type": "text", "props": {"text": {"expr": "cout + 1"}}})j", R"j("signals": {"count": {"type": "int"}}, )j"),
                  "unknown-name", "`cout`", 0, 0, "did you mean `count`?");
        diagnoses(view_of(R"j({"type": "text", "props": {"text": {"expr": "sise(count)"}}})j", R"j("signals": {"count": {"type": "int"}}, )j"),
                  "unknown-function", "no function `sise`", 0, 0, "did you mean `size`?");
        // A syntax error points into the string, at the operator.
        diagnoses("{\"omui\": \"0.1\", \"view\": {\"signals\": {\"n\": {\"type\": \"int\"}},\n\"root\": {\"type\": \"text\", \"props\": {\"text\": {\"expr\": \"n = 1\"}}}}}",
                  "expression", "`=` is not an operator here", 2, 56, "compare with `==`");
        diagnoses(view_of(R"j({"type": "button", "id": "b", "on": {"activated": [{"set": "total", "value": 1}]}})j"), "unknown-signal", "`total`");
        diagnoses(view_of(R"j({"type": "button", "id": "b", "on": {"tapped": []}})j"), "unknown-event", "no event `tapped`");
        diagnoses(view_of(R"j({"type": "button", "id": "b", "on": {"activated": [{"set": "n", "verb": "x.y"}]}})j", R"j("signals": {"n": {"type": "int"}}, )j"),
                  "operation", "exactly one of set, verb and emit");
        diagnoses(view_of(R"j({"type": "button", "id": "a b"})j"), "id", "is not an id", 0, 0, "S-8");
        diagnoses(view_of(R"j({"type": "row", "children": [{"type": "button", "id": "x"}, {"type": "button", "id": "x"}]})j"), "duplicate-id",
                  "two children are named `x`");
        diagnoses(view_of(R"j({"type": "row", "children": [{"type": "button", "props": {"text": "Go"}}]})j"), "explicit-ids", "has no id");
        // A runtime property's word outside its closed set (spec V-5), with the word meant; a node's own `align` is its own.
        diagnoses(view_of(R"j({"type": "column", "props": {"justify": "space-between"}})j"), "closed-set-words", "`justify` is `space-between`, none of its set", 0, 0,
                  "`space_between`");
        diagnoses(view_of(R"j({"type": "column", "props": {"position": "fixed"}})j"), "closed-set-words", "none of its set (relative absolute)");
        diagnoses(view_of(R"j({"type": "column", "children": [{"for": "n", "in": "notes", "body": [{"type": "text"}]}]})j"), "unknown-model",
                  "`notes`");
        diagnoses(view_of(R"j({"type": "column", "children": [{"for": "n", "in": "notes", "body": [{"type": "text", "id": "t"}]}]})j",
                          R"j("models": {"notes": "note"}, )j"),
                  "id", "named by its row's key");
        diagnoses(view_of(R"j({"type": "column", "prop": {"gap": 4}})j"), "unknown-field", "`prop` is not a field", 0, 0, "did you mean `props`?");
        diagnoses(view_of(R"j({"type": "column", "props": {"gaps": 4}})j"), "unknown-property", "`column` has no property `gaps`", 0, 0,
                  "did you mean `gap`?");
        diagnoses(view_of(R"j({"type": "text_box", "id": "t", "props": {"placeholder": {"bind": "q"}}})j", R"j("signals": {"q": {"type": "string"}}, )j"),
                  "not-bindable", "`placeholder` is not a bindable property");
        diagnoses(view_of(R"j({"type": "text", "props": {"text": {"bind": "missing"}}})j"), "unknown-signal", "`missing`");
        diagnoses(view_of(R"j({"type": "button", "id": "b", "on": {"activated": [{"verb": "a.b"}, {"verb": "c.d"}]}})j"), "verb",
                  "an activation invokes one verb");
        diagnoses(view_of(R"j({"type": "text"})j", R"j("signals": {"n": {"type": "int", "value": "3"}}, )j"), "type", "the value of `n` is not a int");
        diagnoses(view_of(R"j({"type": "text"})j", R"j("signals": {"in": {"type": "int"}}, )j"), "name", "`in` is reserved");
        diagnoses("{\"omui\": \"0.1\", \"view\": {\"root\": {\"type\": \"text\",}}}", "json", "", 1, 50);
        diagnoses(R"j({"view": {"root": {"type": "text"}}})j", "version", "no format version");
        diagnoses(R"j({"omui": "0.1", "component": {"name": "x", "root": {"type": "button", "id": "b", "on": {"activated": [{"emit": "gone"}]}}}})j",
                  "unknown-event", "`gone` is not an event of the interface");
        diagnoses(R"j({"omui": "0.1", "component": {"name": "SearchBox", "root": {"type": "text"}}})j", "name", "lower case words", 0, 0,
                  "\"search_box\"");
        // The text of a diagnostic, as `omui check` prints it.
        const vd::ReadResult r = vd::read("{\"omui\": \"0.1\",\n \"view\": {\"root\": {\"type\": \"buton\"}}}");
        expect(!r.ok() && r.errors() == 1);
        expect(eq(r.diagnostics.at(0).text("a.view.xdef.json"),
                 std::string("a.view.xdef.json:2:28: error: no component is named `buton` (did you mean `button`?) [unknown-type]")));
        expect(eq(r.diagnostics.at(0).to_value("a.view.xdef.json").json(),
                 std::string(R"j({"level":"error","code":"unknown-type","file":"a.view.xdef.json","pointer":"/view/root/type","line":2,"column":28,"message":"no component is named `buton`","hint":"did you mean `button`?"})j")));
        // Warnings do not stop a document.
        const vd::ReadResult w = vd::read(view_of(R"j({"type": "row", "children": [{"type": "button"}], "colour": 1})j"));
        expect(w.ok() && w.errors() == 0 && w.diagnostics.size() == 2);
    };

    "bindings: expressions follow signals and models; bind is two-way; tr reads the catalogue"_test = [] {
        Host h(options());
        (void)languages().add_messages(*mlibs::i18n::Locale::parse("de"), R"({"$format": "messages@1", "messages": {"search": "Suchen", "found": "{$n :number} gefunden"}})", "de.messages.xdef.json");
        languages().request({*mlibs::i18n::Locale::parse("de")});
        auto view = vd::View::load(h.runtime(), view_of(R"j({"type": "column", "children": [
            {"type": "text_box", "id": "q", "props": {"text": {"bind": "query"}, "label": {"tr": "search"}}},
            {"type": "text", "id": "found", "props": {"label": {"tr": "found", "args": {"n": "size(notes)"}}}},
            {"type": "text", "id": "echo", "props": {"label": {"expr": "size(query) == 0 ? 'empty' : upper(query)"}}},
            {"type": "text", "id": "n", "props": {"label": {"expr": "format('{} notes', size(notes))"}}}
        ]})j", R"j("signals": {"query": {"type": "string"}}, "models": {"notes": "note"}, )j"),
                                   {});
        expect(view.has_value());
        view->mount(h.runtime(), "main");
        h.step();
        expect(eq(name_of(h, "main/q"), std::string("Suchen")));
        expect(eq(name_of(h, "main/found"), std::string("0 gefunden")));
        expect(eq(name_of(h, "main/echo"), std::string("empty")));
        expect(eq(name_of(h, "main/n"), std::string("0 notes")));
        // A person types: the binding writes the signal, the expression follows.
        h.runtime().focus(h.runtime().find("main/q"));
        h.type("straße");
        h.step();
        expect(view->signal("query")->peek() == Value("straße"));
        expect(eq(name_of(h, "main/echo"), std::string("STRASSE")));
        // Code writes the signal: the field follows.
        view->signal("query")->set(Value("ok"));
        h.step();
        expect(h.tree().node("main/q")->value == Value("ok"));
        (void)h.runtime().model("notes").push({{"a", Value(Value::Map{{"title", Value("A")}})}, {"b", Value(Value::Map{})}});
        h.step();
        expect(eq(name_of(h, "main/n"), std::string("2 notes")));
    };

    "if and for: regions reconciled by key, rows named by their keys"_test = [] {
        Host h(options({320, 400}));
        auto view = load(h, view_of(R"j({"type": "column", "children": [
            {"if": "show", "then": [{"type": "text", "id": "on", "props": {"text": "shown"}}],
                           "else": [{"type": "text", "id": "off", "props": {"text": "hidden"}}]},
            {"for": "note", "in": "notes", "where": "!only_open || !note.done",
             "body": [{"type": "text", "props": {"text": {"expr": "note.title"}}}]}
        ]})j", R"j("signals": {"show": {"type": "bool", "value": true}, "only_open": {"type": "bool"}}, "models": {"notes": "note"}, )j"));
        view.mount(h.runtime(), "main");
        Model& notes = h.runtime().model("notes");
        (void)notes.push({{"n1", Value(Value::Map{{"title", Value("Milk")}, {"done", Value(true)}})},
                          {"n2", Value(Value::Map{{"title", Value("Bread")}, {"done", Value(false)}})}});
        h.step();
        expect(h.tree().node("main/on").has_value() && !h.tree().node("main/off"));
        expect(h.tree().node("main/n1") && h.tree().node("main/n1")->name == "Milk");
        const NodeId bread = h.runtime().find("main/n2");
        view.signal("show")->set(Value(false));
        view.signal("only_open")->set(Value(true));
        h.settle();
        expect(!h.tree().node("main/on") && h.tree().node("main/off")) << "the condition flipped";
        expect(!h.tree().node("main/n1") && h.tree().node("main/n2")) << "the filter follows its signal";
        expect(h.runtime().find("main/n2") == bread) << "a row that stays is the same node";
        (void)notes.patch(1, {{"n2", Value(Value::Map{{"title", Value("Rye")}, {"done", Value(false)}})}});
        h.step();
        expect(eq(name_of(h, "main/n2"), std::string("Rye")));
    };

    "a loop in a list is virtualised; a filtered list gets a model of its own"_test = [] {
        Host h(options({320, 200}));
        auto view = load(h, view_of(R"j({"type": "list", "id": "notes", "props": {"height": 120, "estimate": 24},
            "children": [{"for": "note", "in": "notes", "where": "contains(note.title, filter)",
                          "body": [{"type": "text", "props": {"text": {"expr": "note.title"}}}]}]})j",
                                    R"j("signals": {"filter": {"type": "string"}}, "models": {"notes": "note"}, )j"));
        view.mount(h.runtime(), "main");
        std::vector<Row> rows;
        for (int i = 0; i < 500; ++i) rows.push_back({std::format("n{}", i), Value(Value::Map{{"title", Value(std::format("note {}", i))}})});
        (void)h.runtime().model("notes").push(std::move(rows));
        h.settle();
        const auto list = h.tree().node("main");
        expect(list.has_value() && list->role == Role::list);
        expect(eq(h.runtime().virtual_items(h.runtime().find("main")).size(), std::size_t{500}));
        expect(h.runtime().children(h.runtime().find("main")).size() < 30) << "only the rows in view are nodes";
        expect(eq(name_of(h, "main/n0"), std::string("note 0")));
        view.signal("filter")->set(Value("note 49"));
        h.settle();
        expect(eq(h.runtime().virtual_items(h.runtime().find("main")).size(), std::size_t{11}));  // 49, 490 … 499
        expect(eq(name_of(h, "main/n49"), std::string("note 49")));
    };

    "a verb on an activation is the node's verb: S-1 and S-2 hold for it"_test = [] {
        Host h(options());
        std::vector<std::string> deleted;
        (void)h.runtime().verbs().add({"note.delete", "Delete a note", Effect::irreversible, "delete", {{"id", "string"}}},
                                      [&](const Value& a) -> VerbResult {
                                          deleted.emplace_back(a.get("id")->as_string());
                                          return Value{};
                                      });
        auto view = load(h, view_of(R"j({"type": "column", "children": [
            {"for": "note", "in": "notes", "body": [{"type": "row", "children": [
                {"type": "text", "props": {"text": {"expr": "note.title"}}},
                {"type": "button", "id": "delete", "props": {"text": "Delete"},
                 "on": {"activated": [{"verb": "note.delete", "args": {"id": "note.key"}}]}}]}]}]})j",
                                    R"j("models": {"notes": "note"}, )j"));
        view.mount(h.runtime(), "main");
        (void)h.runtime().model("notes").push({{"a", Value(Value::Map{{"title", Value("A")}})}, {"b", Value(Value::Map{{"title", Value("B")}})}});
        h.step();
        const auto button = h.tree().node("main/b/delete");
        expect(button && button->action("activate") && button->action("activate")->effect == Effect::irreversible) << "the verb classifies the activation";
        expect(eq(act(h, "main/b/delete", "activate"), std::int64_t{2}));  // needs-answer
        expect(deleted.empty()) << "nothing ran without the answer";
        expect(eq(act(h, "main/b/delete", "activate", Value(Value::Map{{"id", Value("a")}}), "delete"), std::int64_t{0}));
        expect(deleted == std::vector<std::string>{"b"}) << "the row's own argument, not the caller's";
        expect(h.click("main/a/delete"));
        h.step();
        expect(deleted.size() == 1) << "a click on an irreversible verb asks first (the application confirms)";
    };

    "verbs and events from other operations"_test = [] {
        Host h(options());
        std::vector<Value> saved;
        (void)h.runtime().verbs().add({"draft.save", "Save", Effect::reversible, "", {{"text", "string"}}}, [&](const Value& a) -> VerbResult {
            saved.push_back(a);
            return Value{};
        });
        auto view = load(h, view_of(R"j({"type": "text_box", "id": "t",
            "on": {"submitted": [{"verb": "draft.save", "args": {"text": "event.text", "n": 3}}, {"emit": "done", "args": {"text": "event.text"}}]}})j"));
        std::vector<Value> done;
        view.on("done", [&](const Value& a) { done.push_back(a); });
        view.mount(h.runtime(), "main");
        h.step();
        h.runtime().focus(h.runtime().find("main"));
        h.type("hi");
        h.key(Key::enter);
        h.step();
        expect(saved.size() == 1 && saved[0].get("text")->as_string() == "hi" && saved[0].get("n")->as_int() == 3);
        expect(done.size() == 1 && done[0].get("text")->as_string() == "hi");
    };

    "a document's model is the services' model the host names: one document shown twice, each with its rows"_test = [] {
        Host h(options({320, 400}));
        const std::string text = view_of(R"j({"type": "column", "children": [
            {"for": "note", "in": "notes", "body": [{"type": "text", "props": {"text": {"expr": "note.title"}}}]},
            {"type": "text", "id": "count", "props": {"text": {"expr": "format('{}', len(notes))"}}},
            {"type": "list", "id": "rows", "props": {"model": "notes"}}
        ]})j", R"j("models": {"notes": "note"}, )j");
        const auto mapped = [](std::string prefix) {
            return vd::LoadOptions{.model = [prefix](std::string_view name) { return std::format("{}/{}", prefix, name); }};
        };
        auto left = vd::View::load(h.runtime(), text, mapped("left"));
        auto right = vd::View::load(h.runtime(), text, mapped("right"));
        expect(fatal(left.has_value() && right.has_value()));
        left->mount(h.runtime(), "left");
        right->mount(h.runtime(), "right");
        (void)h.runtime().model("left/notes").push({{"a", Value(Value::Map{{"title", Value("Milk")}})}});
        (void)h.runtime().model("right/notes").push({{"b", Value(Value::Map{{"title", Value("Bread")}})}, {"c", Value(Value::Map{{"title", Value("Rye")}})}});
        h.settle();
        expect(h.tree().node("left/a").has_value() && !h.tree().node("left/b")) << "the left view reads its own rows";
        expect(h.tree().node("right/b").has_value() && h.tree().node("right/c").has_value() && !h.tree().node("right/a"));
        expect(eq(name_of(h, "left/count"), std::string("1")));
        expect(eq(name_of(h, "right/count"), std::string("2")));
        expect(eq(h.runtime().model("notes").size(), std::size_t{0})) << "the document's own name is not used";
        expect(h.runtime().get(h.runtime().find("left/rows"), "model").as_string() == "left/notes" && h.runtime().get(h.runtime().find("right/rows"), "model").as_string() == "right/notes")
            << "nor by a component that takes a model by its name";
    };

    "provided signals are the host's, shared by every view; events forward to the host"_test = [] {
        Host h(options());
        auto shared = signal(Value(3));
        const vd::LoadOptions o{.provide = [&](std::string_view n) -> std::optional<Signal<Value>> {
            if (n == "count") return shared;
            return std::nullopt;
        }};
        const std::string text = view_of(R"j({"type": "button", "id": "b", "props": {"text": {"expr": "format('{}', count)"}},
            "on": {"activated": [{"set": "count", "expr": "count + 1"}, {"emit": "clicked", "args": {"n": "count"}}]}})j",
                                         R"j("signals": {"count": {"type": "int", "provided": true}}, )j");
        auto a = vd::View::load(h.runtime(), text, o);
        auto b = vd::View::load(h.runtime(), text, o);
        expect(a && b);
        if (!a || !b) return;
        std::vector<std::pair<std::string, Value>> forwarded;
        a->on_any([&](std::string_view e, const Value& v) { forwarded.emplace_back(std::string(e), v); });
        a->mount(h.runtime(), "a");
        b->mount(h.runtime(), "b");
        h.step();
        expect(eq(act(h, "a", "activate"), std::int64_t{0}));
        expect(shared.peek() == Value(4)) << "the host's signal changed";
        expect(eq(name_of(h, "b"), std::string("4")));  // the other view follows
        expect(forwarded.size() == 1 && forwarded[0].first == "clicked" && forwarded[0].second.get("n")->as_int() == 4);
        // A provided signal the host lacks is an error at load; a value for one is a mistake.
        auto none = vd::View::load(h.runtime(), text);
        expect(!none && none.error().at(0).code == "provided");
        diagnoses(view_of(R"j({"type": "text"})j", R"j("signals": {"n": {"type": "int", "provided": true, "value": 1}}, )j"), "signals",
                  "provided by the host");
    };

    "a document placed among other elements, before there is a window: its slots filled, a new text put in place, one without a slot the program needs not taken"_test = [] {
        const auto of = [](std::string_view children) { return view_of(std::format(R"j({{"type": "row", "id": "bar", "children": [{}]}})j", children)); };
        Signal<std::string> text = signal(of(R"j({"type": "text", "id": "name", "props": {"text": "Notes"}}, {"slot": "people"})j"));
        std::vector<std::string> refused;
        Element placed = vd::placed(text, {.load = {.file = "bar.view.xdef.ts"},
                                           .slots = {{"people", button({.id = "people", .text = "Two"})}},
                                           .needs = {"people"},
                                           .refused = [&](const std::vector<vd::Diagnostic>& wrong) { refused.push_back(wrong.at(0).text()); }});
        Host h(options());
        h.runtime().mount("main", column({.id = "page"}, {std::move(placed), box({.id = "rest"})}));
        h.step();
        // (What is placed stands in a node of its own, which has no id: named by its kind and place.)
        const auto there = [&](std::string_view id) { return h.runtime().valid(h.runtime().find(std::format("main/page/view_document:0/{}", id))); };
        expect(there("bar") && there("bar/people") && h.runtime().valid(h.runtime().find("main/page/rest")));
        const NodeId people = h.runtime().find("main/page/view_document:0/bar/people");
        text.set(of(R"j({"slot": "people"}, {"type": "text", "id": "branch", "props": {"text": "main"}})j"));
        h.settle();
        expect(there("bar/branch") && !there("bar/name") && h.runtime().find("main/page/view_document:0/bar/people") == people) << "in place: what stays is the same node";
        text.set(of(R"j({"type": "text", "id": "alone", "props": {"text": "No one"}})j"));
        h.settle();
        expect(there("bar/branch") && there("bar/people") && !there("bar/alone") && refused.size() == 1u && refused.front().contains("people")) << (refused.empty() ? std::string() : refused.front());
        text.set("{");
        h.settle();
        expect(there("bar/people") && refused.size() == 2u) << "a text that does not read changes nothing";
    };

    "an element of a document that is designed shows its node of that design: who works on it is found at it where it runs, after a new text too"_test = [] {
        const auto of = [](std::string_view children) { return view_of(std::format(R"j({{"type": "row", "id": "bar", "children": [{}]}})j", children)); };
        Signal<std::string> text = signal(of(R"j({"type": "text", "id": "name", "props": {"text": "Notes"}}, {"if": "true", "then": [{"type": "text", "props": {"text": "here"}}]})j"));
        Host h(options());
        h.runtime().mount("main", column({.id = "page"}, {vd::placed(text, {.load = {.file = "notes-bar.view.xdef.ts", .designed = vd::LoadOptions::Designed{"view", "notes-bar"}}})}));
        h.step();
        const auto shown = [&](std::string at) {
            const meng::agent::Target target{"view", std::move(at)};
            const auto found = h.runtime().shown(target, nullptr);
            return found.empty() ? NodeId{} : found.front().first;
        };
        expect(shown("notes-bar/bar") == h.runtime().find("main/page/view_document:0/bar") && shown("notes-bar/bar/name") == h.runtime().find("main/page/view_document:0/bar/name"));
        expect(shown("notes-bar/bar/1/then/0") != NodeId{} && shown("notes-bar/bar/nobody") == NodeId{}) << "one without an id by its place";
        text.set(of(R"j({"type": "row", "id": "start", "children": [{"type": "text", "id": "name", "props": {"text": "Notes"}}]})j"));
        h.settle();
        expect(shown("notes-bar/bar/start/name") != NodeId{} && shown("notes-bar/bar/name") == NodeId{});
    };

    "what keeps a text from being placed is known before it is: it does not read, a slot is missing, it asks for what nobody gives"_test = [] {
        vd::PlacedOptions window;
        window.load.file = "bar.view.xdef.ts";
        window.load.provide = [](std::string_view name) { return name == "room" ? std::optional(signal<Value>({})) : std::nullopt; };
        window.needs = {"people"};
        const auto of = [](std::string_view signals, std::string_view children) {
            return std::format(R"j({{"omui": "0.1", "view": {{"name": "bar", "signals": {{{}}}, "root": {{"type": "row", "id": "bar", "children": [{}]}}}}}})j", signals, children);
        };
        const auto wrong = [&](std::string_view text) { return vd::not_placeable(text, window); };
        expect(wrong(of(R"("room": {"type": "map", "provided": true})", R"({"slot": "people"})")).empty());
        const auto both = wrong(of(R"("weather": {"type": "map", "provided": true})", R"({"type": "box"})"));
        expect(both.size() == 2u && both.at(0).text().contains("weather") && both.at(1).text().contains("people")) << both.size();
        expect(wrong("{").size() == 1u);
        const auto lists = [&](std::string_view model) {
            return wrong(std::format(R"j({{"omui": "0.1", "view": {{"name": "bar", "models": {{"{}": "row"}}, "root": {{"type": "row", "id": "bar", "children": [{{"slot": "people"}}]}}}}}})j", model));
        };
        expect(lists("jobs").empty()) << "any, where none is said";
        window.models.emplace(std::vector<std::string>{"plugins"});
        expect(lists("plugins").empty() && lists("jobs").size() == 1u && lists("jobs").at(0).text().contains("`plugins`"));
    };

    "slots are filled by code, before or after mounting"_test = [] {
        Host h(options());
        auto view = load(h, view_of(R"j({"type": "column", "children": [{"slot": "toolbar"}, {"type": "text", "id": "body", "props": {"text": "Body"}}]})j"));
        view.slot("toolbar", button({.id = "save", .text = "Save"}));
        view.mount(h.runtime(), "main");
        h.step();
        expect(h.tree().node("main/save").has_value());
        view.slot("toolbar", row({.id = "tools"}, {button({.id = "open", .text = "Open"})}));
        h.step();
        expect(h.tree().node("main/tools/open").has_value());
        // The replaced content may leave by its exit motion; until it is gone
        // the tree states it as removing (S-4), never as live content.
        if (auto old = h.tree().node("main/save")) expect(old->states.has(spec::State::removing)) << "the old content is leaving";
        h.settle();
        expect(!h.tree().node("main/save") && h.tree().node("main/tools/open"));
        expect(h.tree().node("main/body").has_value());
    };

    "reload: state, nodes and focus stay; errors change nothing"_test = [] {
        Host h(options());
        auto view = load(h, counter);
        view.mount(h.runtime(), "main");
        h.step();
        expect(eq(act(h, "main/inc", "activate"), std::int64_t{0}));
        expect(eq(act(h, "main/inc", "activate"), std::int64_t{0}));
        const NodeId inc = h.runtime().find("main/inc");
        h.runtime().focus(inc);
        std::string next(counter);
        next.replace(next.find("加一"), std::string_view("加一").size(), "+1");
        next.replace(next.find("点击了 {} 次"), std::string_view("点击了 {} 次").size(), "{} clicks");
        expect(view.reload(next).has_value());
        h.step();
        const auto t = tree_of(h);
        expect(t.size() == 3 && t[1].name == "2 clicks") << (t.size() > 1 ? t[1].name : "");
        expect(h.runtime().find("main/inc") == inc && h.runtime().focused() == inc) << "the button is the same node, still focused";
        expect(eq(name_of(h, "main/inc"), std::string("+1")));
        // A text with an error is refused whole.
        auto bad = view.reload(R"j({"omui": "0.1", "view": {"root": {"type": "nope"}}})j");
        expect(!bad && bad.error().at(0).code == "unknown-type");
        expect(view.signal("count")->peek() == Value(2));
        expect(eq(name_of(h, "main/inc"), std::string("+1")));
        // A signal whose type changed starts again from its new value.
        std::string retyped = next;
        retyped.replace(retyped.find(R"j("type": "int", "value": 0)j"), std::string_view(R"j("type": "int", "value": 0)j").size(),
                        R"j("type": "double", "value": 0.5)j");
        expect(view.reload(retyped).has_value());
        h.step();
        expect(view.signal("count")->peek() == Value(0.5));
        expect(eq(tree_of(h)[1].name, std::string("0.5 clicks")));
    };

    "an expression that fails shows the property's default and logs once"_test = [] {
        Host h(options());
        auto view = load(h, view_of(R"j({"type": "column", "children": [
            {"type": "text", "id": "t", "props": {"label": "x", "text": {"expr": "format('{}', 10 / zero)"}}},
            {"type": "progress", "id": "p", "props": {"value": {"expr": "10 / zero / 10.0"}}}]})j",
                                    R"j("signals": {"zero": {"type": "int"}}, )j"));
        set_log_history(64);
        view.mount(h.runtime(), "main");
        h.step();
        h.step();
        const auto logs = recent_logs(64, Level::warning);
        const auto n = std::ranges::count_if(logs, [](const LoggedRecord& r) { return r.category == "viewdoc" && r.message.find("division by zero") != std::string::npos; });
        expect(eq(n, std::ptrdiff_t{2}));
        expect(h.tree().node("main/p")->value.is_null()) << "progress shows its default (indeterminate)";
        view.signal("zero")->set(Value(5));
        h.step();
        expect(h.tree().node("main/p")->value == Value(0.2)) << "and recovers";
    };

    "a component document: every language and document can use it"_test = [] {
        constexpr std::string_view search = R"j({"omui": "0.1", "component": {
            "name": "find_box",
            "interface": {
              "props": {"placeholder": {"type": "string", "default": ""},
                        "query": {"type": "string", "default": "", "bindable": true}},
              "events": {"searched": {"args": {"text": "string"}}}
            },
            "signals": {"submits": {"type": "int"}},
            "root": {"type": "row", "children": [
              {"type": "text_box", "id": "input", "props": {"text": {"bind": "query"}, "placeholder": {"expr": "placeholder"}, "label": "Search"},
               "on": {"submitted": [{"set": "submits", "expr": "submits + 1"}, {"emit": "searched", "args": ["query"]}]}},
              {"type": "text", "id": "count", "props": {"text": {"expr": "format('{}', submits)"}}}]}}})j";
        auto type = vd::define_component(search);
        expect(type.has_value());
        if (!type) return;
        expect((*type)->contract && (*type)->contract->prop("query") && (*type)->contract->prop("query")->bindable);
        expect((*type)->contract->event("searched") && (*type)->contract->event("searched")->args.size() == 1);

        Host h(options());
        auto query = signal(std::string("first"));
        std::vector<std::string> searched;
        auto page = load(h, view_of(R"j({"type": "column", "children": [
            {"type": "find_box", "id": "find", "props": {"placeholder": "Find…", "query": {"bind": "q"}},
             "on": {"searched": [{"set": "last", "expr": "event.text"}]}},
            {"type": "text", "id": "last", "props": {"text": {"expr": "last"}}}]})j",
                                    R"j("signals": {"q": {"type": "string", "value": "a"}, "last": {"type": "string"}}, )j"));
        page.mount(h.runtime(), "main");
        // And from C++, by name, with a signal bound two-way.
        h.mount("side", vd::make("find_box", {{"query", Prop<std::string>(query).source()}},
                                 {{"searched", [&](const Value& a) { searched.emplace_back(a.get("text")->as_string()); }}}, "side"));
        h.step();
        expect(h.tree().node("main/find/row:0/input") && h.tree().node("main/find/row:0/input")->value == Value("a"));
        expect(h.tree().node("side/row:0/input")->value == Value("first"));
        h.runtime().focus(h.runtime().find("main/find/row:0/input"));
        h.type("bc");
        h.key(Key::enter);
        h.step();
        expect(page.signal("q")->peek() == Value("abc")) << "the inner field writes back through the interface";
        expect(eq(name_of(h, "main/last"), std::string("abc")));
        expect(eq(name_of(h, "main/find/row:0/count"), std::string("1")));
        h.runtime().focus(h.runtime().find("side/row:0/input"));
        h.key(Key::enter);
        h.step();
        expect(searched == std::vector<std::string>{"first"});
        // Redefined: the instances keep their properties and state and show the new text.
        std::string next(search);
        next.replace(next.find("format('{}', submits)"), std::string_view("format('{}', submits)").size(), "format('{} searches', submits)");
        expect(vd::define_component(next).has_value());
        h.step();
        expect(eq(name_of(h, "main/find/row:0/count"), std::string("1 searches")));
        expect(h.tree().node("main/find/row:0/input")->value == Value("abc"));
        // A name that is taken is refused.
        auto taken = vd::define_component(R"j({"omui": "0.1", "component": {"name": "button", "root": {"type": "text"}}})j");
        expect(!taken && taken.error().at(0).message.find("exists already") != std::string::npos);
    };

    "the schema covers every registered component; the format is canonical and idempotent"_test = [] {
        const Value schema = vd::view_schema();
        const Value* defs = schema.get("$defs");
        expect(defs && defs->get("component.button") && defs->get("component.text_box") && defs->get("component.column"));
        const Value* button = defs->get("component.button");
        const Value* props = button->get("properties")->get("props")->get("properties");
        expect(props->get("variant") && props->get("text")) << "the contract's properties";
        expect(defs->get("runtime_property_name")->json().find("\"width\"") != std::string::npos) << "and the runtime's, once";
        expect(button->get("properties")->get("on")->get("propertyNames")->json().find("\"activated\"") != std::string::npos);
        expect(schema.json() == vd::view_schema().json()) << "deterministic";

        const std::string messy = R"j({"view":{"root":{"children":[{"props":{"text":"a"},"type":"text"},{"on":{"activated":[{"expr":"n+1","set":"n"}]},"id":"b","type":"button"}],"type":"row"},"signals":{"n":{"value":0,"type":"int"}}},"omui":"0.1"})j";
        auto once = vd::format_document(messy);
        expect(once.has_value());
        if (!once) return;
        expect(eq(*once, std::string(R"j({
  "omui": "0.1",
  "view": {
    "signals": {"n": {"type": "int", "value": 0}},
    "root": {
      "type": "row",
      "children": [
        {"type": "text", "props": {"text": "a"}},
        {"type": "button", "id": "b", "on": {"activated": [{"set": "n", "expr": "n+1"}]}}
      ]
    }
  }
}
)j")));
        auto twice = vd::format_document(*once);
        expect(twice && *twice == *once) << "idempotent";
        expect(parse_json(*once)->json().size() == parse_json(messy)->json().size()) << "every value kept";
        expect(!vd::format_document("{").has_value());
    };

    "random documents never crash the reader or the runtime"_test = [] {
        // splitmix64: the same documents on every platform.
        std::uint64_t seed = 0x766965776463;
        auto next = [&] {
            seed += mlibs::math::golden;
            return mlibs::math::finalize(seed);
        };
        auto below = [&](std::size_t n) { return static_cast<std::size_t>(next() % n); };
        static constexpr std::array<std::string_view, 14> atoms{
            "\"count\"", "\"count + 1\"", "{\"expr\": \"count > 1\"}", "{\"bind\": \"count\"}", "[]", "{}", "null", "3", "-1.5", "true",
            "\"text\"", "{\"type\": \"button\", \"id\": \"x\"}", "{\"if\": \"count > 0\", \"then\": []}", "\"((((\""};
        const Level level = log_level();
        set_log_level(Level::error);  // the documents are wrong on purpose
        const Value base = *parse_json(counter);
        Hash h;
        int loaded = 0;
        for (int round = 0; round < 400; ++round) {
            // Replace a random value of the document with a random atom.
            Value doc = base;
            std::vector<Value*> spots;
            std::function<void(Value&)> walk = [&](Value& v) {
                spots.push_back(&v);
                if (Value::List* l = v.list())
                    for (Value& x : *l) walk(x);
                if (Value::Map* m = v.map())
                    for (auto& [k, x] : *m) walk(x);
            };
            // Each replacement may drop what the others point into: collect again.
            const int changes = 1 + static_cast<int>(below(3));
            for (int k = 0; k < changes; ++k) {
                spots.clear();
                walk(doc);
                Value* spot = spots[below(spots.size())];
                *spot = *parse_json(atoms[below(atoms.size())]);
            }
            const std::string text = doc.json();
            const vd::ReadResult r = vd::read(text);
            for (const vd::Diagnostic& d : r.diagnostics) h.str(d.code);
            if (!r.ok()) continue;
            Host host(options({160, 120}));
            auto view = vd::View::load(host.runtime(), text);
            if (!view) continue;
            ++loaded;
            view->mount(host.runtime(), "main");
            host.step();
            (void)host.click("main/inc");
            host.step();
            h.u64(tree_of(host).size());
        }
        set_log_level(level);
        expect(loaded > 20) << std::format("{} loaded", loaded);
        // The diagnostics' codes are hashed: the rule names since A5 (`explicit-ids`, `closed-set-words`).
        expect(eq(h.hex(), std::string("53208173b7b07ad0")));
    };

    "a slot no code fills is an outlet: a view mounted under its name shows there, before or after"_test = [] {
        Host h(options({320, 240}));
        auto help = viewdoc::View::load(h.runtime(), R"j({"omui": "0.1", "view": {"root":
            {"type": "text", "id": "tip", "props": {"text": "Press F1"}}}})j");
        auto shell = viewdoc::View::load(h.runtime(), R"j({"omui": "0.1", "view": {"root":
            {"type": "column", "children": [{"type": "text", "id": "title", "props": {"text": "Notes"}}, {"slot": "help"}]}}})j");
        expect(help.has_value() && shell.has_value());
        if (!help || !shell) return;
        auto hv = *help;
        auto sv = *shell;
        // Before: the help view, mounted first, is at the top level.
        hv.mount(h.runtime(), "help");
        h.settle();
        expect(h.tree().node("help").has_value()) << "at the top level while nothing claims it";
        // A view with a slot of its name: the help moves into it.
        sv.mount(h.runtime(), "main");
        h.settle();
        h.settle();
        expect(!h.tree().node("help").has_value()) << "no longer at the top level";
        const auto inside = h.tree().find({.name = "Press F1"});
        expect(inside.size() == 1 && inside[0].id.starts_with("main/")) << (inside.empty() ? "none" : inside[0].id);
        // After: mounted again, it goes straight into the slot.
        auto again = viewdoc::View::load(h.runtime(), R"j({"omui": "0.1", "view": {"root":
            {"type": "text", "id": "tip", "props": {"text": "Press F2"}}}})j");
        expect(again.has_value());
        if (!again) return;
        auto av = *again;
        av.mount(h.runtime(), "help");
        h.settle();
        expect(h.tree().find({.name = "Press F2"}).size() == 1 && !h.tree().node("help").has_value()) << "into the slot again";
        // The slot goes: the view returns to the top level, not lost.
        h.runtime().unmount("main");
        h.settle();
        h.settle();
        expect(h.tree().node("help").has_value() && h.tree().find({.name = "Press F2"}).size() == 1) << "back at the top level";
        // Unmounted: gone from both.
        h.runtime().unmount("help");
        h.settle();
        expect(h.tree().find({.name = "Press F2"}).empty());
    };
}};
