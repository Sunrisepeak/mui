// The view runtime: elements to nodes, structural ids, bindings, regions and
// keyed reconciliation, layout, paint, input and focus, actions under the
// rules of spec §3.3, transitions, scrolling, themes; and pixels pinned for
// every platform.
import std;
import mlibs.text.harfbuzz;
import omui.view;
import mrender.raster;
import mlibs.image;
import mlibs.testing;
import mcpplibs.mtest;
import mcpplibs.mtest;
import mrender.text;

namespace omui {  // names this file uses unqualified, from their owner
using mlibs::log::LogRecord;
using mlibs::log::recent_logs;
using mlibs::log::set_log_history;
using mlibs::log::set_log_sink;
using mlibs::log::Level;
}

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace mcpplibs::mtest;
using namespace omui;

namespace {

// This test program draws pixels, so it is its own root (mlibs.compose): the morphs, pixel effects and picture reader a
// window's program has, installed before any case runs — once, for every file of the directory (one program).
[[maybe_unused]] const bool pixel_parts = [] {
    (void)omui::install_morphs();
    (void)mrender::install_effects();
    (void)mlibs::image::install();
    return true;
}();

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        if (auto r = c.add_defaults(); !r) std::println("fonts: {}", r.error());
        return c;
    }();
    return f;
}

RuntimeOptions options(Size size = {200, 100}) {
    RuntimeOptions o;
    o.fonts = &fonts();
    o.size = size;
    return o;
}

InputEvent pointer(PointerKind kind, float x, float y, MouseButton b = MouseButton::left) {
    PointerEvent e;
    e.kind = kind;
    e.position = {x, y};
    e.button = b;
    return e;
}

InputEvent key(Key k, Modifiers mods = {}) {
    KeyEvent e;
    e.key = k;
    e.mods = mods;
    return e;
}

void click(Runtime& rt, float x, float y) {
    rt.frame({std::nullopt, {pointer(PointerKind::down, x, y), pointer(PointerKind::up, x, y)}});
}

mrender::raster::Surface draw(Runtime& rt, mrender::text::GlyphCache& glyphs) {
    mrender::raster::Surface s(static_cast<int>(rt.size().width * rt.scale()), static_cast<int>(rt.size().height * rt.scale()));
    mrender::CpuRenderer r;
    mrender::CpuOptions o;
    o.scale = rt.scale();
    o.background = Color::white();
    (void)r.render(rt.display_list(), s, {&rt.images(), &glyphs}, o);
    return s;
}

// A tally that says how to take its steps back (S-12): increment's inverse is
// set_value with the value it replaced; `wipe` is irreversible; `nudge`
// gives no inverse; set_value refuses what is not a whole number.
struct Tally {
    static constexpr std::string_view name = "tally";
    static constexpr Role             role = Role::spin_button;
    int       value = 0;
    Services* services = nullptr;
    NodeId    node;

    void mount(Services& s, NodeId n) {
        services = &s;
        node = n;
    }
    void semantics(SemanticsContext&, spec::SemanticNode& n) const {
        n.name = "tally";
        n.value = Value(static_cast<std::int64_t>(value));
        n.actions.push_back({"increment", Effect::reversible, {}, {}, {}});
        n.actions.push_back({"set_value", Effect::reversible, {}, {}, {{"value", "any"}}});
        n.actions.push_back({"nudge", Effect::reversible, {}, {}, {}});
        n.actions.push_back({"wipe", Effect::irreversible, {}, "yes", {}});
    }
    ActResult set(int to) {
        const int old = value;
        value = to;
        services->emit(node, "changed", Value(static_cast<std::int64_t>(value)));
        services->invalidate_semantics(node);
        return ActResult::done(Value(static_cast<std::int64_t>(value))).undo_by("set_value", Value{}.set("value", static_cast<std::int64_t>(old)));
    }
    ActResult act(ActContext& ctx, std::string_view a) {
        if (a == "increment") return set(value + 1);
        if (a == "set_value") {
            const Value* v = ctx.args.get("value");
            if (!v || v->type() != Value::Type::integer) return ActResult::fail("a whole number");
            return set(static_cast<int>(v->as_int()));
        }
        if (a == "nudge") {
            ++value;
            return ActResult::done();
        }
        if (a == "wipe") {
            value = 0;
            return ActResult::done();
        }
        return ActResult::fail("no such action");
    }
    ActResult preview(ActContext& ctx, std::string_view a) const {
        auto would = [&](int to) {
            return ActResult::done(Value(static_cast<std::int64_t>(to))).undo_by("set_value", Value{}.set("value", static_cast<std::int64_t>(value)));
        };
        if (a == "increment") return would(value + 1);
        if (a == "set_value") {
            const Value* v = ctx.args.get("value");
            if (!v || v->type() != Value::Type::integer) return ActResult::fail("a whole number");
            return would(static_cast<int>(v->as_int()));
        }
        return ActResult::done();
    }
};

// A component that animates on its own (as a canvas's camera does): told
// when the page's time is moved, paused or let go, and at what time.
struct Clocked {
    static constexpr std::string_view name = "clocked";
    std::vector<double>* told = nullptr;
    std::vector<bool>*   paused = nullptr;
    Services*            services = nullptr;
    void mount(Services& s, NodeId) { services = &s; }
    void retimed(hanim::seconds t) {
        if (told) told->push_back(t.count());
        if (paused) paused->push_back(services->time_paused());
    }
};

// A figure that takes the pointer only where it is drawn: its left half.
struct HalfFigure {
    static constexpr std::string_view name = "half_figure";
    bool hits(Point local, Size size) const { return local.x < size.width / 2; }
};

Element tally(std::string id, Handler changed = {}) {
    Element e;
    e.type = &component_type<Tally>();
    e.id = std::move(id);
    if (changed) e.on("changed", std::move(changed));
    return e;
}

}  // namespace

static UTest cases{"view", [] {

    "a component takes the pointer only where it says (hits): elsewhere, what is beneath it"_test = [] {
        Runtime rt(options());
        Element figure;
        figure.type = &component_type<HalfFigure>();
        figure.id = "figure";
        figure.prop("width", Source(Value(200.0))).prop("height", Source(Value(100.0)));
        rt.mount("main", stack({.id = "page", .width = 200.0f, .height = 100.0f}, {box({.id = "under", .width = 200.0f, .height = 100.0f}).prop("focusable", Source(Value(true))), std::move(figure)}));
        rt.frame({seconds(0), {}});
        expect(rt.hit_test({50, 50}) == rt.find("main/figure")) << "its left half: the figure";
        expect(rt.hit_test({150, 50}) == rt.find("main/under")) << "its right half: what is beneath";
    };

    "frame demand (D-70): idle asks for none; animations, input, timers and leases ask, and say why"_test = [] {
        Runtime rt(options());
        rt.mount("main", column({}, {box({.id = "b", .width = 10, .height = 10, .opacity = 1.0f,
                                          .animate = {{"opacity", Transition::tween(seconds(1))}}})}));
        rt.frame();
        rt.frame();
        expect(rt.frame_demand().idle()) << std::format("idle: {}", rt.frame_demand().reason);
        // An animation: as fast as the display goes.
        rt.set(rt.find("main/b"), "opacity", Value(0.2));
        auto f = rt.frame();
        expect(!f.demand.idle() && std::isinf(f.demand.max_hz) && f.demand.reason == "animation") << f.demand.reason;
        rt.step_time(seconds(2));
        rt.frame();
        rt.frame();
        expect(rt.frame_demand().idle()) << "settled";
        // Input that moves something keeps it fast a moment after.
        f = rt.frame({.events = {WheelEvent{.position = {5, 5}, .delta = {0, 10}}}});
        expect(f.demand.reason == "input" && std::isinf(f.demand.max_hz)) << f.demand.reason;
        // A lease: what it asks, while it lives.
        rt.step_time(seconds(0.31));
        rt.frame();
        expect(rt.frame_demand().idle()) << "300 ms after the input";
        {
            auto lease = rt.demand_frames({.min_hz = 24, .max_hz = 60, .preferred_hz = 50, .reason = "stream"});
            expect(static_cast<bool>(lease));
            f = rt.frame();
            expect(f.demand.reason == "stream" && f.demand.wanted() == 50 && f.demand.min_hz == 24) << f.demand.reason;
        }
        rt.frame();
        expect(rt.frame_demand().idle()) << "released";
        // A timer, as often as it is due (here: twice a second).
        (void)rt.after(seconds(0.5), [] {});
        f = rt.frame();
        expect(f.demand.reason == "timer" && std::abs(f.demand.wanted() - 2) < 1e-9) << std::format("{} {}", f.demand.reason, f.demand.wanted());
        // Merging and pacing are pure.
        const FrameDemand stream{.min_hz = 24, .max_hz = 60, .preferred_hz = 50, .reason = "stream"}, blink{0, 2, 2, "caret"};
        const FrameDemand both = merge(blink, stream);
        expect(both.reason == "stream" && both.wanted() == 50 && both.min_hz == 24);
        expect(merge(both, FrameDemand::fastest("camera")).reason == "camera");
        expect(std::abs(frame_interval(stream, 120) - 1.0 / 50) < 1e-12) << "its preferred rate";
        expect(std::abs(frame_interval(FrameDemand::fastest("x"), 120) - 1.0 / 120) < 1e-12) << "the display's fastest";
        expect(std::abs(frame_interval(stream, 30) - 1.0 / 30) < 1e-12) << "never faster than the display";
        expect(frame_interval(FrameDemand{}, 120) == 0) << "none";
        // A lease outliving its runtime releases nothing.
        FrameDemandLease kept;
        {
            Runtime other(options());
            kept = other.demand_frames(FrameDemand::fastest("gone"));
        }
        kept.release();
    };

    "elements become nodes with structural and explicit ids (S-8)"_test = [] {
        Runtime rt(options());
        rt.mount("main", column({}, {
                                        text({.text = "a"}),
                                        row({.id = "tools"}, {text({.text = "b"}), text({.text = "c"})}),
                                        text({.text = "d"}),
                                    }));
        rt.frame();
        expect(rt.valid(rt.find("main")));
        expect(rt.valid(rt.find("main/text:0")));
        expect(rt.valid(rt.find("main/tools/text:1")));
        expect(rt.valid(rt.find("main/text:1"))) << "a row with an explicit id does not shift the texts' indices";
        expect(eq(rt.get(rt.find("main/text:1"), "text").as_string(), std::string_view("d")));
        expect(eq(rt.path(rt.find("main/tools/text:0")), std::string("main/tools/text:0")));
        expect(eq(rt.node_count(), std::size_t{7}));
        auto sem = rt.semantic_node(rt.find("main/tools/text:1"));
        expect(eq(sem.id, std::string("main/tools/text:1")));
        expect(sem.name == std::string("c")) << "a text is named by its content (S-6)";
        expect(sem.role == Role::text);
        expect(spec::check(sem).empty());
        auto main = rt.semantic_node(rt.find("main"));
        expect(eq(main.children.size(), std::size_t{3}));
        expect(eq(main.children[1], std::string("main/tools")));
        expect(!rt.valid(rt.find("main/nothing")));
    };

    "layout: column, padding, gap, grow, and window bounds"_test = [] {
        Runtime rt(options({200, 100}));
        rt.mount("main", column({.padding = 10, .gap = 5}, {
                                    box({.id = "a", .height = 20}),
                                    box({.id = "b", .grow = 1}),
                                    row({.id = "c", .height = 10}, {box({.id = "x", .width = 30}), spacer(), box({.id = "y", .width = 40})}),
                                }));
        rt.frame();
        auto b = [&](std::string_view p) { return rt.bounds(rt.find(p)); };
        expect(b("main/a") == Rect{10, 10, 180, 20});
        expect(b("main/b") == Rect{10, 35, 180, 40}) << std::format("b: {} {} {} {}", b("main/b").x, b("main/b").y, b("main/b").width, b("main/b").height);
        expect(b("main/c") == Rect{10, 80, 180, 10});
        // A row centres its children across (as SwiftUI's HStack and Flutter's Row do).
        expect(b("main/c/x") == Rect{10, 85, 30, 0});
        expect(b("main/c/y") == Rect{150, 85, 40, 0});
        rt.resize({300, 100}, 1);
        auto out = rt.frame();
        expect(out.repainted);
        expect(b("main/a").width == 280);
    };

    "slots: one mounted beneath the others, one kept inside insets (a window's own frame)"_test = [] {
        Runtime rt(options({200, 100}));
        rt.mount("main", column({}, {box({.id = "b", .height = 10})}));
        rt.mount_beneath("window", box({.label = "Frame"}));
        rt.set_slot_insets("main", {30, 8, 8, 8});
        rt.frame({seconds(0), {}});
        const std::vector<NodeId> top = rt.children(rt.root());
        expect(top.size() == 2 && rt.path(top[0]) == "window" && rt.path(top[1]) == "main") << "the frame is beneath";
        const Rect frame = rt.bounds(rt.find("window"));
        const Rect main = rt.bounds(rt.find("main"));
        expect(frame.x == 0 && frame.y == 0 && frame.width == 200 && frame.height == 100) << "the frame fills the window";
        expect(main.x == 8 && main.y == 30 && main.width == 184 && main.height == 62) << std::format("main inside the insets: {} {} {} {}", main.x, main.y, main.width, main.height);
        expect(rt.hit_test({100, 60}) != rt.find("window")) << "the application is reached first";
        expect(eq(rt.hit_test({100, 10}), rt.find("window")));
        // Mounted again, the view keeps its insets; without them it fills the window.
        rt.mount("main", column({}, {}));
        rt.frame({seconds(0.1), {}});
        expect(rt.bounds(rt.find("main")).y == 30);
        rt.set_slot_insets("main", {});
        rt.frame({seconds(0.2), {}});
        expect(rt.bounds(rt.find("main")).y == 0 && rt.bounds(rt.find("main")).height == 100);
        // Replaced by another kind of view, a slot keeps its place: an overlay mounted after it stays above it (a
        // design played in place over an application whose script mounts again).
        rt.mount("overlay", box({.label = "Over"}));
        rt.mount("main", stack({}, {}));
        rt.frame({seconds(0.3), {}});
        const std::vector<NodeId> order = rt.children(rt.root());
        expect(order.size() == 3 && rt.path(order[0]) == "window" && rt.path(order[1]) == "main" && rt.path(order[2]) == "overlay")
            << "main stays under the overlay";
    };

    "bound properties update their node alone"_test = [] {
        Runtime rt(options());
        auto name = signal(std::string("Ada"));
        auto count = signal(1);
        rt.mount("main", column({}, {
                                        text({.id = "hello", .text = fmt("hello {}", name)}),
                                        text({.id = "n", .text = derive([count] { return count.get() * 2; })}),
                                        box({.id = "box", .width = Prop<Dim>(Source{std::nullopt, [count] { return Value(count.get() * 10); }, {}})}),
                                    }));
        rt.frame();
        NodeId hello = rt.find("main/hello");
        expect(eq(rt.get(hello, "text").as_string(), std::string_view("hello Ada")));
        expect(eq(rt.get(rt.find("main/n"), "text").as_string(), std::string_view("2")));
        expect(eq(rt.bounds(rt.find("main/box")).width, 10.0f));
        name.set("Grace");
        count.set(3);
        auto out = rt.frame();
        expect(rt.find("main/hello") == hello) << "the node is the same node";
        expect(eq(rt.get(hello, "text").as_string(), std::string_view("hello Grace")));
        expect(eq(rt.bounds(rt.find("main/box")).width, 30.0f));
        expect(out.stats.bindings >= 3);
        // Nothing changed: nothing is laid out or painted again.
        auto idle = rt.frame();
        expect(!idle.repainted);
        expect(eq(idle.stats.bindings, std::size_t{0}));
    };

    "languages (D-74): tr follows the language and its arguments, in place — the same node, the same id"_test = [] {
        Languages& l = languages();
        const auto en = *mlibs::i18n::Locale::parse("en"), zh = *mlibs::i18n::Locale::parse("zh-Hans"), hant = *mlibs::i18n::Locale::parse("zh-Hant");
        expect(l.add_messages(en, R"({"$format": "messages@1", "messages": {"greeting": "Hello, {$name}!", "save": "Save"}})", "en.messages.xdef.json").has_value());
        expect(l.add_messages(zh, R"({"$format": "messages@1", "messages": {"greeting": "你好，{$name}！", "save": "保存"}})", "zh-Hans.messages.xdef.json").has_value());
        l.request({en});
        Runtime rt(options());
        auto name = signal(std::string("Ada"));
        rt.mount("main", column({}, {
                                        text({.id = "greeting", .text = tr("greeting", {{"name", name}})}),
                                        text({.id = "save", .text = tr("save")}),
                                        text({.id = "missing", .text = tr("no.such.key")}),
                                    }));
        rt.frame();
        const NodeId greeting = rt.find("main/greeting"), save = rt.find("main/save");
        expect(eq(rt.get(greeting, "text").as_string(), std::string_view("Hello, Ada!")));
        expect(eq(rt.get(rt.find("main/missing"), "text").as_string(), std::string_view("no.such.key")));
        l.request({zh});
        rt.frame();
        expect(rt.find("main/greeting") == greeting && rt.find("main/save") == save) << "the same nodes, the same ids (S-9)";
        expect(eq(rt.get(greeting, "text").as_string(), std::string_view("你好，Ada！")));
        expect(eq(rt.get(save, "text").as_string(), std::string_view("保存")));
        name.set("小明");
        rt.frame();
        expect(eq(rt.get(greeting, "text").as_string(), std::string_view("你好，小明！")));
        // Traditional Chinese has no catalog here: Simplified before English.
        l.request({hant});
        rt.frame();
        expect(eq(rt.get(save, "text").as_string(), std::string_view("保存")));
        expect(eq(l.tag(), std::string("zh-Hant")));
        // Another package's messages stand beside these; a key given again is the later one's.
        expect(l.add_messages(zh, R"({"$format": "messages@1", "messages": {"close": "关闭", "save": "存储"}})", "window.zh-Hans.messages.xdef.json").has_value());
        rt.frame();
        expect(eq(l.translate("close").text, std::string("关闭")) && eq(rt.get(greeting, "text").as_string(), std::string_view("你好，小明！"))) << "what was there stays";
        expect(eq(rt.get(save, "text").as_string(), std::string_view("存储")));
        l.request({en});
        rt.frame();
        expect(eq(rt.get(save, "text").as_string(), std::string_view("Save")));
    };

    "regions: when switches its children, each reconciles by key"_test = [] {
        Runtime rt(options());
        auto open = signal(false);
        auto items = signal(std::vector<std::string>{"a", "b", "c"});
        rt.mount("main", column({}, {
                                        when([open] { return open.get(); }, [] { return text({.id = "details", .text = "open"}); },
                                             [] { return text({.id = "summary", .text = "closed"}); }),
                                        column({.id = "list"}, {each(items, [](const std::string& s) { return s; },
                                                                    [](const std::string& s, std::size_t) {
                                                                        return text({.id = s, .text = s});
                                                                    })}),
                                    }));
        rt.frame();
        expect(rt.valid(rt.find("main/summary")) && !rt.valid(rt.find("main/details")));
        NodeId b = rt.find("main/list/b");
        open.set(true);
        items.set({"c", "b", "x"});
        rt.frame();
        expect(rt.valid(rt.find("main/details")) && !rt.valid(rt.find("main/summary")));
        expect(rt.find("main/list/b") == b) << "a keyed item keeps its node";
        expect(!rt.valid(rt.find("main/list/a")));
        auto list = rt.children(rt.find("main/list"));
        expect(eq(list.size(), std::size_t{3}));
        expect(eq(rt.path(list[0]), std::string("main/list/c")));
        expect(eq(rt.path(list[2]), std::string("main/list/x")));
        expect(rt.bounds(rt.find("main/list/c")).y < rt.bounds(b).y) << "order follows the list";
    };

    "a property put on a region is each of its elements', in a region of its own too, unless one says its own"_test = [] {
        Runtime rt(options());
        auto open = signal(false);
        const auto faint = [](Element what) { return std::move(what.prop("opacity", Source{Value(0.5), {}, {}})); };
        rt.mount("main", column({}, {faint(when([open] { return open.get(); },
                                                [] { return when([] { return true; }, [] { return text({.id = "inner", .text = "in"}); }); },
                                                [] { return std::move(text({.id = "own", .text = "closed"}).prop("opacity", Source{Value(0.25), {}, {}})); }))}));
        rt.frame();
        expect(eq(rt.get(rt.find("main/own"), "opacity").as_double(), 0.25)) << "its own stands";
        open.set(true);
        rt.frame();
        expect(eq(rt.get(rt.find("main/inner"), "opacity").as_double(), 0.5));
    };

    "each: a row whose item did not change is not built again; its node is kept and moved"_test = [] {
        Runtime rt(options());
        auto items = signal(std::vector<std::string>{"a", "b", "c", "d"});
        int  built = 0, placed = 0;
        const auto rows = [&] {
            return column({.id = "list"}, {each(items, [](const std::string& name) { return name; }, [&built](const std::string& name) {
                                                    ++built;
                                                    return text({.id = name, .text = name});
                                                })});
        };
        rt.mount("main", column({}, {rows(), column({.id = "numbered"},
                                                    {each(items, [](const std::string& name) { return name; },
                                                          [&placed](const std::string& name, std::size_t index) {
                                                              ++placed;
                                                              return text({.id = name, .text = std::format("{} {}", index, name)});
                                                          })})}));
        rt.frame();
        expect(eq(built, 4) && eq(placed, 4));
        const NodeId b = rt.find("main/list/b"), d = rt.find("main/list/d");
        items.set({"a", "d", "c", "b"});  // two rows change places
        rt.frame();
        expect(eq(built, 4)) << "made from the item alone: none built again";
        expect(eq(placed, 6)) << "made from the item and its place: the two that moved";
        expect(rt.find("main/list/b") == b && rt.find("main/list/d") == d) << "the same nodes";
        expect(rt.bounds(d).y < rt.bounds(b).y) << "in the list's order";
        items.set({"a", "d", "c"});  // one removed
        rt.frame();
        expect(eq(built, 4) && eq(placed, 6));
        expect(!rt.valid(rt.find("main/list/b")));
        items.set({"a", "d", "c", "e"});  // one new
        rt.frame();
        expect(eq(built, 5) && eq(placed, 7));
        expect(eq(rt.children(rt.find("main/list")).size(), std::size_t{4}));
        // The same view mounted where no node of those keys is: every row made.
        rt.mount("second", rows());
        rt.frame();
        expect(eq(built, 9));
        expect(rt.valid(rt.find("second/e")));
        items.set({"e", "a", "d", "c"});
        rt.frame();
        expect(eq(built, 9)) << "both mounts keep their rows";
        expect(eq(rt.path(rt.children(rt.find("main/list"))[0]), std::string("main/list/e")));
        expect(eq(rt.children(rt.find("second")).size(), std::size_t{4}));
    };

    "each: a list changed twice before a frame shows both changes; what the first made is made, though it says it is as it was"_test = [] {
        using Row = std::pair<std::string, std::string>;
        Runtime rt(options());
        auto items = signal(std::vector<Row>{{"a", "one"}, {"b", "one"}, {"c", "one"}});
        rt.mount("main", column({.id = "list"}, {each(items, [](const Row& row) { return row.first; },
                                                      [](const Row& row) { return text({.id = row.first, .text = row.second}); })}));
        rt.frame();
        const NodeId a = rt.find("main/a"), c = rt.find("main/c");
        items.set({{"a", "two"}, {"b", "one"}, {"c", "one"}});
        items.set({{"a", "two"}, {"b", "two"}, {"c", "one"}});
        items.set({{"c", "one"}, {"a", "two"}, {"b", "two"}});
        rt.frame();
        for (const auto& [id, words] : {Row{"a", "two"}, Row{"b", "two"}, Row{"c", "one"}})
            expect(rt.get(rt.find("main/" + id), "text").as_string() == words) << id << rt.get(rt.find("main/" + id), "text").as_string();
        expect(rt.find("main/a") == a && rt.find("main/c") == c) << "the same nodes";
    };

    "pointer press activates; handlers, hover and pressed states"_test = [] {
        Runtime rt(options());
        int pressed = 0, entered = 0;
        rt.mount("main", column({}, {
                                        box({.id = "button", .width = 50, .height = 20,
                                             .on = {{"press", [&](const Value&) { ++pressed; }},
                                                    {"pointer_enter", [&](const Value&) { ++entered; }}}}),
                                    }));
        rt.frame();
        rt.frame({std::nullopt, {pointer(PointerKind::move, 10, 10)}});
        expect(eq(entered, 1));
        expect(rt.state(rt.find("main/button")).hovered);
        rt.frame({std::nullopt, {pointer(PointerKind::down, 10, 10)}});
        expect(rt.state(rt.find("main/button")).pressed);
        rt.frame({std::nullopt, {pointer(PointerKind::up, 10, 10)}});
        expect(eq(pressed, 1));
        expect(!rt.state(rt.find("main/button")).pressed);
        // Released outside: no activation.
        rt.frame({std::nullopt, {pointer(PointerKind::down, 10, 10), pointer(PointerKind::up, 150, 80)}});
        expect(eq(pressed, 1));
        expect(!rt.state(rt.find("main/button")).hovered);
        // Its semantics: activatable and focusable, by pointer, key or agent alike.
        auto sem = rt.semantic_node(rt.find("main/button"));
        expect(sem.action("activate") != nullptr && sem.states.has(State::focusable));
    };

    "focus: Tab order, keyboard activation, focus-visible ring"_test = [] {
        Runtime rt(options());
        std::vector<std::string> log;
        auto button = [&](std::string id) {
            return box({.id = id, .width = 40, .height = 20, .on = {{"press", [&log, id](const Value&) { log.push_back(id); }}}});
        };
        rt.mount("main", row({}, {button("one"), box({.id = "plain", .width = 10}), button("two"),
                                  box({.id = "off", .width = 40, .disabled = true, .on = {{"press", [](const Value&) {}}}})}));
        rt.frame();
        rt.frame({std::nullopt, {key(Key::tab)}});
        expect(eq(rt.path(rt.focused()), std::string("main/one")));
        expect(rt.state(rt.focused()).focus_visible);
        rt.frame({std::nullopt, {key(Key::tab)}});
        expect(rt.path(rt.focused()) == std::string("main/two")) << "plain boxes and disabled nodes are skipped";
        rt.frame({std::nullopt, {key(Key::enter)}});
        expect(log == std::vector<std::string>{"two"});
        rt.frame({std::nullopt, {key(Key::tab)}});
        expect(rt.path(rt.focused()) == std::string("main/one")) << "Tab wraps";
        rt.frame({std::nullopt, {key(Key::tab, Modifier::shift)}});
        expect(eq(rt.path(rt.focused()), std::string("main/two")));
        // A pointer press focuses without the ring.
        click(rt, 5, 50);
        expect(eq(rt.path(rt.focused()), std::string("main/one")));
        expect(!rt.state(rt.focused()).focus_visible);
        // Clicking empty space blurs.
        click(rt, 190, 90);
        expect(!rt.valid(rt.focused()));
    };

    "actions: effects, answers, disabled and the journal (S-1, S-2)"_test = [] {
        Runtime rt(options());
        int deleted = 0;
        expect(rt.verbs()
                  .add({"doc.delete", "Delete the document", Effect::irreversible, "delete", {}},
                       [&](const Value&) -> VerbResult {
                           ++deleted;
                           return Value("gone");
                       })
                  .has_value());
        rt.mount("main", column({}, {
                                        box({.id = "delete", .width = 10, .height = 10}).prop("verb", Source{Value("doc.delete"), {}, {}}),
                                        box({.id = "off", .disabled = true, .on = {{"press", [](const Value&) {}}}}),
                                    }));
        rt.frame();
        NodeId del = rt.find("main/delete");
        auto acts = rt.actions(del);
        auto it = std::ranges::find(acts, std::string("activate"), &spec::ActionDesc::name);
        expect(it != acts.end() && it->effect == Effect::irreversible && it->verb == "doc.delete" && it->answer == "delete") << "activate takes the verb's effect and answer";
        Invocation agent;
        agent.actor = {"agent", "helper", {"person:alice"}};
        auto e = rt.act(del, "activate", agent);
        expect(eq(e.exit_code().value_or(-1), spec::exit_code::needs_answer));
        expect(eq(deleted, 0));
        agent.answer = "delete";
        e = rt.act(del, "activate", agent);
        expect(eq(e.exit_code().value_or(-1), spec::exit_code::success));
        expect(eq(deleted, 1));
        expect(e.data_value() && e.data_value()->as_string() == "gone");
        // Pointer activation of an irreversible action asks too: no one deletes by accident.
        click(rt, 5, 5);
        expect(eq(deleted, 1));
        auto off = rt.act(rt.find("main/off"), "activate");
        expect(eq(off.exit_code().value_or(-1), spec::exit_code::failure));
        auto none = rt.act(del, "toggle");
        expect(eq(none.exit_code().value_or(-1), spec::exit_code::failure));
        auto j = rt.action_journal();
        expect(j.size() >= 4);
        expect(eq(j[1].actor, std::string("agent:helper;via=person:alice")));
        expect(eq(j[1].exit_code, 0));
    };

    "colour transitions travel through OKLab and land on the exact colour (D-60)"_test = [] {
        Runtime rt(options());
        auto warm = signal(false);
        rt.mount("main", column({}, {
                                        box({.id = "swatch", .width = 40, .height = 40,
                                             .background = Prop<Fill>(Source{std::nullopt, [warm] { return Value(warm.get() ? "#ffff00" : "#0000ff"); }, {}}),
                                             .animate = {{"background", Transition::tween(seconds(1), hanim::ease::linear)}}}),
                                    }));
        auto fill = [&]() -> std::optional<Color> {
            for (const auto& c : rt.display_list().commands())
                if (const auto* r = std::get_if<mrender::FillRect>(&c)) return r->paint.color;
            return std::nullopt;
        };
        rt.frame({seconds(0), {}});
        expect(fill() == std::optional<Color>(Color::hex(0x0000ff))) << "at rest: exactly the colour set";
        warm.set(true);
        rt.frame({seconds(0), {}});
        rt.frame({seconds(0.5), {}});
        // Halfway in OKLab, not in sRGB (which would be the grey 0.5, 0.5, 0.5).
        const auto lb = hanim::lanes<hanim::Rgba>::to({0, 0, 1, 1});
        const auto ly = hanim::lanes<hanim::Rgba>::to({1, 1, 0, 1});
        const hanim::Rgba mid = hanim::lanes<hanim::Rgba>::from({(lb[0] + ly[0]) / 2, (lb[1] + ly[1]) / 2, (lb[2] + ly[2]) / 2, 1});
        const auto half = fill();
        expect(half && std::abs(half->r - mid.r) < 2e-3f && std::abs(half->g - mid.g) < 2e-3f && std::abs(half->b - mid.b) < 2e-3f) << (half ? std::format("{} {} {} (OKLab mid {} {} {})", half->r, half->g, half->b, mid.r, mid.g, mid.b) : "no fill");
        expect(half && !(std::abs(half->r - 0.5f) < 0.02f && std::abs(half->g - 0.5f) < 0.02f && std::abs(half->b - 0.5f) < 0.02f)) << "not the sRGB midpoint";
        rt.frame({seconds(1.0), {}});
        expect(fill() == std::optional<Color>(Color::hex(0xffff00))) << "settled: exactly the colour set";
    };

    "every visual property transitions: layout, text size and colour (D-60)"_test = [] {
        Runtime rt(options());
        auto wide = signal(false);
        auto big = signal(false);
        auto linear = Transition::tween(seconds(1), hanim::ease::linear);
        rt.mount("main", column({.align = "start"}, {
                                        box({.id = "bar", .width = Prop<Dim>(Source{std::nullopt, [wide] { return Value(wide.get() ? 200.0 : 100.0); }, {}}),
                                             .height = 20, .background = "accent", .animate = {{"width", linear}}}),
                                        text({.id = "title", .text = "Title",
                                              .color = Prop<Fill>(Source{std::nullopt, [big] { return Value(big.get() ? "#ff0000" : "#0000ff"); }, {}}),
                                              .size = Prop<float>(Source{std::nullopt, [big] { return Value(big.get() ? 32.0 : 16.0); }, {}}),
                                              .animate = {{"size", linear}, {"color", linear}}}),
                                    }));
        rt.frame({seconds(0), {}});
        const NodeId bar = rt.find("main/bar"), title = rt.find("main/title");
        expect(rt.bounds(bar).width == 100);
        const float small_h = rt.bounds(title).height;
        wide.set(true);
        big.set(true);
        rt.frame({seconds(0), {}});
        expect(rt.semantic_node(bar).states.has(State::animating)) << "a layout property in transition is animating";
        rt.frame({seconds(0.5), {}});
        expect(std::abs(rt.bounds(bar).width - 150) < 0.5f) << std::format("halfway: {}", rt.bounds(bar).width);
        const float mid_h = rt.bounds(title).height;
        expect(mid_h > small_h && rt.get(title, "size").as_double() > 16 && rt.get(title, "size").as_double() < 32) << std::format("the text grows: {} → {}", small_h, mid_h);
        const std::string mid_color(rt.get(title, "color").as_string());
        expect(mid_color != "#ff0000" && mid_color != "#0000ff") << "the colour is in between: " + mid_color;
        // Retarget halfway: it continues from where it is.
        wide.set(false);
        rt.frame({seconds(0.5), {}});
        rt.frame({seconds(1.0), {}});
        const float back = rt.bounds(bar).width;
        expect(back > 100 && back < 150) << std::format("on its way back from 150: {}", back);
        rt.frame({seconds(2.0), {}});
        expect(rt.bounds(bar).width == 100) << "lands exactly";
        expect(rt.get(title, "size") == Value(32.0) && rt.get(title, "color") == Value("#ff0000")) << "exactly what was set";
        expect(rt.bounds(title).height > mid_h);
        expect(!rt.semantic_node(bar).states.has(State::animating) && !rt.semantic_node(title).states.has(State::animating));
        // Reduced motion: values jump.
        rt.set_reduce_motion(true);
        wide.set(true);
        rt.frame({seconds(2.0), {}});
        rt.frame({seconds(2.0), {}});
        expect(rt.bounds(bar).width == 200) << std::format("reduced motion jumps: {}", rt.bounds(bar).width);
    };

    "the frame is a pipeline of stage plugins: levels, custom stages, live replacement (D-66)"_test = [] {
        // The levels are pipelines.
        auto names = [](const mlibs::pipeline::Description& d) {
            std::vector<std::string> out;
            for (const auto& st : d.stages) out.push_back(st.name);
            return out;
        };
        expect(names(runtime_pipeline(Stages::semantics)) == std::vector<std::string>{"timers", "input", "regions", "animations"});
        expect(names(runtime_pipeline(Stages::paint)).size() == 9);  // … paint, motion, debug

        // A custom stage between paint and the debug overlay: it updates the display list.
        struct Badge final : mlibs::pipeline::Stage {
            std::vector<mlibs::pipeline::Port> reads() const override { return {mlibs::pipeline::port<mrender::DisplayList>("display")}; }
            std::vector<mlibs::pipeline::Port> writes() const override { return {mlibs::pipeline::port<mrender::DisplayList>("display")}; }
            std::expected<void, std::string> run(mlibs::pipeline::Context& c) override {
                c.resources.get<mrender::DisplayList>("display")->fill_rect({0, 0, 4, 4}, Color::hex(0xff00ff));
                return {};
            }
        };
        RuntimeOptions o = options();
        mlibs::pipeline::Description d = runtime_pipeline(Stages::paint);
        d.name = "app";
        d.stages.insert(d.stages.begin() + 7, {"badge", "app.badge", {"paint"}, {}});
        o.pipeline = d;
        o.plugins = [](mlibs::pipeline::Registry& r) {
            (void)r.add({.name = "app.badge", .kind = "stage", .description = "a corner badge", .cost = mlibs::pipeline::Cost{.cpu_us = 20}},
                  [](const mlibs::pipeline::Config&) -> std::expected<std::unique_ptr<mlibs::pipeline::Stage>, std::string> { return std::make_unique<Badge>(); });
        };
        Runtime rt(o);
        rt.mount("main", column({.padding = 8}, {text({.id = "t", .text = "hi"})}));
        auto out = rt.frame({seconds(0), {}});
        auto has_badge = [&] {
            for (const auto& c : rt.display_list().commands())
                if (const auto* r = std::get_if<mrender::FillRect>(&c); r && r->paint.color == Color::hex(0xff00ff)) return true;
            return false;
        };
        expect(out.repainted && has_badge()) << "the custom stage drew into the frame's list";
        const auto order = rt.frame_pipeline().order();
        expect(std::ranges::find(order, "badge") - std::ranges::find(order, "paint") == 1) << "it runs right after paint";
        expect(rt.frame_pipeline().describe().contains("badge (app.badge)"));
        expect(out.stats.timings.other >= 0 && out.stats.timings.total > 0);

        // Removed while running: the next frame has no badge.
        expect(rt.frame_pipeline().remove("badge", rt.stage_plugins()).has_value());
        rt.set_debug({});  // something to repaint
        rt.frame({seconds(0.1), {}});
        expect(!has_badge()) << "removed between frames";
        // A replacement that does not build leaves the pipeline as it was.
        expect(!rt.frame_pipeline().replace("layout", "app.nonesuch", {}, rt.stage_plugins()).has_value());
        expect(rt.frame_pipeline().order().size() == 9);
    };

    "a stage that fails: the frame says why, and the next one runs again"_test = [] {
        struct Flaky final : mlibs::pipeline::Stage {
            int* left;
            explicit Flaky(int* l) : left(l) {}
            std::vector<mlibs::pipeline::Port> reads() const override { return {mlibs::pipeline::port<mrender::DisplayList>("display")}; }
            std::vector<mlibs::pipeline::Port> writes() const override { return {mlibs::pipeline::port<mrender::DisplayList>("display")}; }
            std::expected<void, std::string> run(mlibs::pipeline::Context&) override {
                if (*left > 0 && (*left)--) return std::unexpected(std::string("the device was lost"));
                return {};
            }
        };
        static int failures = 1;
        RuntimeOptions o = options();
        mlibs::pipeline::Description d = runtime_pipeline(Stages::paint);
        d.name = "app";
        d.stages.insert(d.stages.begin() + 7, {"flaky", "app.flaky", {"paint"}, {}});
        o.pipeline = d;
        o.plugins = [](mlibs::pipeline::Registry& r) {
            (void)r.add({.name = "app.flaky", .kind = "stage", .description = "fails once", .cost = mlibs::pipeline::Cost{.cpu_us = 20}},
                  [](const mlibs::pipeline::Config&) -> std::expected<std::unique_ptr<mlibs::pipeline::Stage>, std::string> { return std::make_unique<Flaky>(&failures); });
        };
        set_log_sink([](void*, const LogRecord&) {}, nullptr);
        Runtime rt(o);
        rt.mount("main", text({.id = "t", .text = "hi"}));
        const auto failed = rt.frame({seconds(0), {}});
        set_log_sink(nullptr, nullptr);
        expect(failed.failure.contains("the device was lost")) << (failed.failure.empty() ? std::string("no failure said") : failed.failure);
        rt.set_debug({});
        const auto next = rt.frame({seconds(0.1), {}});
        expect(next.failure.empty()) << next.failure;
    };

    "a custom pipeline that does not build falls back to its level, and says why"_test = [] {
        std::vector<std::string> said;
        set_log_sink([](void* user, const LogRecord& r) { static_cast<std::vector<std::string>*>(user)->emplace_back(r.message); }, &said);
        RuntimeOptions o = options();
        o.pipeline = mlibs::pipeline::Description{"broken", {{"paint", "omui.view.paint", {}, {}}}};  // paint without bounds
        Runtime rt(o);
        set_log_sink(nullptr, nullptr);
        expect(rt.frame_pipeline().description().name == "runtime.h2");
        expect(std::ranges::any_of(said, [](const std::string& m) { return m.contains("`broken` does not build") && m.contains("reads `bounds`"); })) << said.empty() ? "nothing logged" : said.front();
        rt.mount("main", text({.id = "t", .text = "still works"}));
        expect(rt.frame({seconds(0), {}}).repainted);
    };

    "a closed set's word it does not know is said, with the set and the word meant; the default is used"_test = [] {
        // CSS's `space-between` for omui's `space_between`: before, the column laid out as `start` and nothing said why.
        std::vector<std::string> said;
        set_log_sink([](void* user, const LogRecord& r) { static_cast<std::vector<std::string>*>(user)->emplace_back(r.message); }, &said);
        Runtime rt(options());
        auto spread = column({.id = "spread"}, {text({.id = "a", .text = "a"}), text({.id = "b", .text = "b"})});
        spread.prop("justify", Source(Value(std::string("space-between"))));
        // `position`'s two words likewise: `fixed` (CSS) was laid out as relative, nothing said.
        spread.prop("position", Source(Value(std::string("fixed"))));
        rt.mount("main", std::move(spread));
        (void)rt.frame({seconds(0), {}});
        set_log_sink(nullptr, nullptr);
        expect(std::ranges::any_of(said, [](const std::string& m) {
            return m.contains("`justify`: `space-between` is none of") && m.contains("`space_evenly`") && m.contains("— `space_between`?") &&
                   m.contains("`start` is used");
        })) << (said.empty() ? std::string("nothing logged") : said.front());
        expect(std::ranges::any_of(said, [](const std::string& m) { return m.contains("`position`: `fixed` is none of") && m.contains("`relative` is used"); }))
            << (said.empty() ? std::string("nothing logged") : said.back());
    };

    "time control: pause, step, rate, and seeking back into finished animations (F4)"_test = [] {
        Runtime rt(options());
        auto on = signal(false);
        auto linear = Transition::tween(seconds(1), hanim::ease::linear);
        int fired = 0;
        rt.mount("main", column({.align = "start"}, {
                                        box({.id = "fade", .width = Prop<Dim>(Source{std::nullopt, [on] { return Value(on.get() ? 200.0 : 100.0); }, {}}),
                                             .height = 10, .background = "accent",
                                             .opacity = Prop<float>(Source{std::nullopt, [on] { return Value(on.get() ? 0.0 : 1.0); }, {}}),
                                             .animate = {{"opacity", linear}, {"width", linear}}}),
                                    }));
        rt.frame({seconds(0), {}});
        const NodeId fade = rt.find("main/fade");
        auto opacity = [&] {
            for (const auto& c : rt.display_list().commands())
                if (const auto* l = std::get_if<mrender::PushLayer>(&c)) return l->opacity;
            return 1.0f;
        };
        on.set(true);
        rt.frame({seconds(0), {}});
        rt.frame({seconds(0.25), {}});
        expect(std::abs(opacity() - 0.75f) < 1e-3f && std::abs(rt.bounds(fade).width - 125) < 0.5f);

        // Paused: the host's time moves, the application's does not — nor do timers.
        (void)rt.after(seconds(0.1), [&] { ++fired; });
        rt.pause_time(true);
        rt.frame({seconds(0.75), {}});
        expect(std::abs(opacity() - 0.75f) < 1e-3f) << "paused";
        expect(fired == 0) << "timers wait too";
        expect(rt.time_state().paused && rt.time_state().host == seconds(0.75) && std::abs(rt.time_state().shown.count() - 0.25) < 1e-9);
        // A step while paused.
        rt.step_time(seconds(0.25));
        rt.frame({seconds(0.75), {}});
        expect(std::abs(opacity() - 0.5f) < 1e-3f && fired == 1) << std::format("stepped: {}", opacity());
        // Half speed.
        rt.pause_time(false);
        rt.set_time_rate(0.5);
        rt.frame({seconds(1.15), {}});  // 0.4 s of host time: 0.2 s shown
        expect(std::abs(opacity() - 0.3f) < 1e-3f) << std::format("half speed: {}", opacity());
        // Run to the end, then seek back into the finished animation.
        rt.set_time_rate(1);
        rt.frame({seconds(3), {}});
        expect(opacity() == 1.0f && rt.bounds(fade).width == 200 && !rt.semantic_node(fade).states.has(State::animating)) << "finished";
        rt.seek_time(seconds(0.5));
        rt.frame({seconds(3), {}});
        expect(std::abs(opacity() - 0.5f) < 1e-3f) << std::format("sought back: opacity {}", opacity());
        expect(std::abs(rt.bounds(fade).width - 150) < 0.5f) << std::format("sought back: width {}", rt.bounds(fade).width);
        expect(rt.semantic_node(fade).states.has(State::animating)) << "moving again";
        // And forward again to the end: exactly what was set.
        rt.seek_time(seconds(2));
        rt.frame({seconds(3), {}});
        expect(opacity() == 1.0f && rt.bounds(fade).width == 200) << "sought forward";
        // Released: the host's time again.
        rt.release_time();
        rt.frame({seconds(4), {}});
        expect(!rt.time_state().controlled && rt.now() == seconds(4));
    };

    "time control reaches components that animate on their own: retimed at a seek, a step, a pause and when let go"_test = [] {
        Runtime rt(options());
        std::vector<double> told;
        std::vector<bool>   paused;
        Element e;
        e.type = &component_type<Clocked>();
        e.id = "clock";
        rt.mount("main", column({}, {std::move(e)}));
        rt.frame({seconds(0), {}});
        auto* c = rt.component<Clocked>(rt.find("main/clock"));
        expect(c != nullptr);
        if (!c) return;
        c->told = &told;
        c->paused = &paused;
        rt.frame({seconds(1), {}});
        expect(told.empty()) << "the host's time going on is no news";
        rt.pause_time(true);
        expect(told.size() == 1 && told.back() == 1.0 && paused.back()) << "paused at 1 s";
        rt.seek_time(seconds(0.25));
        rt.frame({seconds(2), {}});
        expect(told.size() == 2 && told.back() == 0.25) << "sought back to 0.25 s";
        rt.step_time(seconds(0.5));
        rt.frame({seconds(2), {}});
        expect(told.size() == 3 && told.back() == 0.75) << "stepped";
        rt.pause_time(false);
        expect(told.size() == 4 && !paused.back()) << "going on";
        rt.release_time();
        expect(told.size() == 5 && told.back() == 2.0 && !paused.back()) << "let go: the host's time";
    };

    "transitions: tweens follow the clock, interruptions continue from where they are"_test = [] {
        Runtime rt(options());
        auto faded = signal(false);
        rt.mount("main", column({}, {
                                        box({.id = "panel", .width = 50, .height = 50, .background = "#ff0000",
                                             .opacity = Prop<float>(Source{std::nullopt, [faded] { return Value(faded.get() ? 0.0 : 1.0); }, {}}),
                                             .animate = {{"opacity", Transition::tween(seconds(1), hanim::ease::linear)}}}),
                                    }));
        rt.frame({seconds(0), {}});
        auto sem = [&] { return rt.semantic_node(rt.find("main/panel")); };
        expect(!sem().states.has(State::animating));
        faded.set(true);
        auto out = rt.frame({seconds(0), {}});
        expect(out.animating);
        rt.frame({seconds(0.5), {}});
        expect(sem().states.has(State::animating));
        // Paint shows the halfway opacity: a layer at 0.5.
        bool half = false;
        for (const auto& c : rt.display_list().commands())
            if (const auto* l = std::get_if<mrender::PushLayer>(&c)) half = half || std::abs(l->opacity - 0.5f) < 1e-4f;
        expect(half) << "the layer is at half opacity";
        auto settled = rt.frame({seconds(1.0), {}});
        expect(!sem().states.has(State::animating));
        expect(!settled.animating);
        // Reduced motion: values jump.
        rt.set_reduce_motion(true);
        faded.set(false);
        rt.frame({seconds(1.0), {}});
        expect(!sem().states.has(State::animating));
    };

    "removal plays the exit transition; the node refuses actions meanwhile (S-4)"_test = [] {
        Runtime rt(options());
        auto show = signal(true);
        rt.mount("main", column({}, {
                                        when([show] { return show.get(); },
                                             [] {
                                                 return box({.id = "toast", .height = 20,
                                                             .on = {{"press", [](const Value&) {}}},
                                                             .animate = {{"exit", Transition::tween(seconds(0.2))}}});
                                             }),
                                        box({.id = "after", .height = 10}),
                                    }));
        rt.frame({seconds(0), {}});
        NodeId toast = rt.find("main/toast");
        expect(rt.bounds(rt.find("main/after")).y == 20);
        show.set(false);
        rt.frame({seconds(0.05), {}});
        expect(rt.valid(toast)) << "still there while it fades";
        expect(rt.state(toast).removing);
        expect(rt.semantic_node(toast).states.has(State::removing));
        expect(eq(rt.act(toast, "activate").exit_code().value_or(-1), spec::exit_code::failure));
        expect(rt.bounds(rt.find("main/after")).y == 0) << "it left the flow at once";
        rt.frame({seconds(0.3), {}});
        rt.frame({seconds(0.3), {}});
        expect(!rt.valid(toast));
    };

    "a dialog that is going takes no more keys: its button acted once, however often it is pressed"_test = [] {
        Runtime rt(options({200, 100}));
        auto open = signal(true);
        int done = 0;
        rt.mount("main", column({}, {when([open] { return open.get(); }, [&done, open] {
                                         return column({.id = "dialog", .animate = {{"exit", Transition::tween(seconds(0.2))}}},
                                                       {box({.id = "yes", .width = 40, .height = 20, .on = {{"press", [&done, open](const Value&) { ++done, open.set(false); }}}})});
                                     })}));
        rt.frame({seconds(0), {}});
        const NodeId yes = rt.find("main/dialog/yes");
        rt.focus(yes);
        const KeyEvent down{.kind = KeyKind::down, .key = Key::enter}, up{.kind = KeyKind::up, .key = Key::enter};
        rt.frame({seconds(0.01), {down, up}});
        expect(eq(done, 1) && rt.valid(yes) && rt.focused() != yes);
        rt.frame({seconds(0.05), {down, up}});
        expect(eq(done, 1));
        expect(eq(rt.act(yes, "activate").exit_code().value_or(-1), spec::exit_code::failure)) << "nor by an agent";
        expect(eq(done, 1));
    };

    "a drag is over as the window loses its focus: who held it is told, and what moves after is no drag"_test = [] {
        Runtime rt(options({200, 100}));
        std::vector<std::string> heard;
        const auto hears = [&](std::string_view name) { return std::pair{std::string(name), [&heard, name](const Value&) { heard.emplace_back(name); }}; };
        rt.mount("main", column({}, {box({.id = "knob", .width = 40, .height = 40, .on = {hears("pointer_down"), hears("pointer_move"), hears("pointer_cancel")}})}));
        rt.frame({seconds(0), {}});
        rt.frame({seconds(0.01), {PointerEvent{.kind = PointerKind::down, .position = {10, 10}, .button = MouseButton::left, .buttons = 1}, PointerEvent{.position = {150, 80}, .buttons = 1}}});
        rt.frame({seconds(0.02), {FocusEvent{.gained = false}}});
        rt.frame({seconds(0.03), {PointerEvent{.position = {150, 80}}}});
        expect(heard == std::vector<std::string>{"pointer_down", "pointer_move", "pointer_cancel"}) << heard.size();
    };

    "two fingers press two buttons: each its own, let go in either order"_test = [] {
        for (const bool first_first : {true, false}) {
            Runtime rt(options({200, 100}));
            int left = 0, right = 0;
            rt.mount("main", row({}, {box({.id = "left", .width = 50, .height = 50, .on = {{"press", [&](const Value&) { ++left; }}}}),
                                      box({.id = "right", .width = 50, .height = 50, .on = {{"press", [&](const Value&) { ++right; }}}})}));
            rt.frame({seconds(0), {}});
            const auto finger = [&rt](std::uint32_t which, PointerKind kind) {
                return PointerEvent{.kind = kind, .position = rt.drawn_bounds(rt.find(which == 1 ? "main/left" : "main/right")).center(), .pointer = which, .type = PointerType::touch, .button = MouseButton::left, .buttons = kind == PointerKind::up ? 0u : 1u};
            };
            rt.frame({seconds(0.01), {finger(1, PointerKind::down), finger(2, PointerKind::down)}});
            expect(rt.state(rt.find("main/left")).pressed && rt.state(rt.find("main/right")).pressed);
            rt.frame({seconds(0.02), {finger(first_first ? 1 : 2, PointerKind::up)}});
            expect(rt.state(rt.find("main/left")).pressed != first_first && rt.state(rt.find("main/right")).pressed == first_first);
            rt.frame({seconds(0.03), {finger(first_first ? 2 : 1, PointerKind::up)}});
            expect(eq(left, 1) && eq(right, 1) && !rt.state(rt.find("main/left")).pressed && !rt.state(rt.find("main/right")).pressed);
        }
    };

    "words selected in a text that is shorter now: what is left of them is copied"_test = [] {
        Runtime rt(options({200, 100}));
        auto said = signal(std::string("a long sentence"));
        rt.mount("main", column({}, {text({.id = "said", .text = derive([said] { return said.get(); })})}));
        rt.frame({seconds(0), {}});
        rt.select_text(rt.find("main/said"), 7, 15);
        expect(eq(rt.selected_text(), std::string("sentence")));
        said.set("short");
        rt.frame({seconds(0.01), {}});
        expect(rt.selected_text().empty()) << rt.selected_text();
        said.set("seven \xe4\xb8\xad");  // the selection began inside this character's bytes
        rt.frame({seconds(0.02), {}});
        expect(eq(rt.selected_text(), std::string("\xe4\xb8\xad")));
    };

    "an action's declared arguments are required and typed; others are refused (spec §3.3)"_test = [] {
        Runtime rt(options({200, 100}));
        auto y = signal(0.0);
        std::vector<Element> rows;
        for (int i = 0; i < 10; ++i) rows.push_back(box({.id = std::format("r{}", i), .height = 30}));
        rt.mount("main", column({}, {scroll({.id = "list", .y = y, .height = 100}, std::move(rows))}));
        rt.frame({seconds(0), {}});
        const NodeId list = rt.find("main/list");
        auto refused = [&](Value args, std::string_view says) {
            const Envelope e = rt.act(list, "scroll_to", {std::move(args)});
            expect(eq(e.exit_code().value_or(-1), spec::exit_code::failure));
            std::string text;
            for (const spec::Record& r : e.records())
                if (r.kind == spec::RecordKind::error) text = r.json();
            expect(text.find("invalid-argument") != std::string::npos && text.find(says) != std::string::npos) << text;
            expect(text.find("it takes x: f64 | end | page | -page") != std::string::npos) << text;
        };
        refused(Value{}.set("y", 10), "`x` (f64 | end | page | -page) is missing");
        refused(Value{}.set("x", 0).set("y", "sideways"), "`y` is a f64 | end | page | -page");
        refused(Value{}.set("x", 0).set("y", 10).set("z", 1), "`z` is not an argument of it");
        refused(Value("down"), "a map of names to values");
        rt.frame({seconds(0.5), {}});
        expect(y.peek() == 0.0) << "a refused call changes nothing";
        // A number, a symbol: both are what it takes.
        expect(eq(rt.act(list, "scroll_to", {Value{}.set("x", 0).set("y", "end")}).exit_code().value_or(-1), 0));
        rt.frame({seconds(1), {}});
        expect(y.peek() == 200.0) << "end";
        expect(eq(rt.act(list, "scroll_by", {Value{}.set("dx", 0).set("dy", -50.0)}).exit_code().value_or(-1), 0));
        // An action that declares none passes what it is given on.
        expect(eq(rt.act(rt.find("main/list/r3"), "scroll_into_view", {Value{}.set("anything", 1)}).exit_code().value_or(-1), 0));
    };

    "scroll views: wheel, actions with symbols, two-way offsets, scroll into view"_test = [] {
        Runtime rt(options({200, 100}));
        auto y = signal(0.0);
        std::vector<Element> rows;
        for (int i = 0; i < 10; ++i)
            rows.push_back(box({.id = std::format("r{}", i), .height = 30, .on = {{"press", [](const Value&) {}}}}));
        rt.mount("main", column({}, {scroll({.id = "list", .y = y, .height = 100}, std::move(rows))}));
        rt.frame({seconds(0), {}});
        NodeId list = rt.find("main/list");
        WheelEvent w;
        w.position = {50, 50};
        w.delta = {0, 45};
        w.precise = true;
        rt.frame({seconds(0), {w}});
        expect(y.peek() == 45.0) << "the offset is written back to its signal";
        expect(eq(rt.bounds(rt.find("main/list/r1")).y, -15.0f));
        expect(rt.hit_test({50, 20}) == rt.find("main/list/r2")) << "hit testing follows the offset";
        auto e = rt.act(list, "scroll_to", {Value{}.set("x", 0).set("y", "end")});
        expect(eq(e.exit_code().value_or(-1), 0));
        rt.frame({seconds(1), {}});
        expect(y.peek() == 200.0) << "end is the content height minus the viewport";
        expect(eq(rt.bounds(rt.find("main/list/r9")).bottom(), 100.0f));
        // Out of range is clamped.
        WheelEvent more = w;
        more.delta = {0, 500};
        rt.frame({seconds(1), {more}});
        expect(eq(y.peek(), 200.0));
        // From outside: the bound signal moves the view.
        y.set(30.0);
        rt.frame({seconds(1), {}});
        expect(eq(rt.bounds(rt.find("main/list/r1")).y, 0.0f));
        // Keyboard focus scrolls the focused row into view.
        rt.act(rt.find("main/list/r8"), "focus");
        rt.frame({seconds(3), {}});
        auto r8 = rt.bounds(rt.find("main/list/r8"));
        expect(r8.y >= 0 && r8.bottom() <= 100) << std::format("r8 at {}..{}", r8.y, r8.bottom());
        auto sem = rt.semantic_node(list);
        expect(sem.role == Role::scroll_view && sem.value.get("max_y") && sem.value.get("max_y")->as_double() == 200.0);
    };

    "a scroll view at its end keeps the wheel; one with nothing to scroll passes it on"_test = [] {
        Runtime rt(options({200, 200}));
        auto outer = signal(0.0), inner = signal(0.0);
        std::vector<Element> lines;
        for (int i = 0; i < 6; ++i) lines.push_back(box({.id = std::format("l{}", i), .height = 30}));
        rt.mount("main", column({}, {scroll({.id = "page", .y = outer, .height = 200},
                                             {box({.height = 50}),
                                              scroll({.id = "doc", .y = inner, .height = 100}, std::move(lines)),
                                              scroll({.id = "short", .height = 60}, {box({.height = 20})}),
                                              box({.height = 400})})}));
        rt.frame({seconds(0), {}});
        auto wheel = [&](Point at, float dy) {
            WheelEvent w;
            w.position = at;
            w.delta = {0, dy};
            w.precise = true;
            rt.frame({seconds(0), {w}});
        };
        wheel({50, 60}, 500);
        expect(inner.peek() == 80.0 && outer.peek() == 0.0) << "the document scrolled to its end, the page did not move";
        wheel({50, 60}, 500);
        expect(outer.peek() == 0.0) << "at its end it keeps the wheel";
        wheel({50, 160}, 40);
        expect(outer.peek() == 40.0) << std::format("over a view with nothing to scroll, the page scrolls ({})", outer.peek());
    };

    "themes: tokens resolve again, semantics stay"_test = [] {
        Runtime rt(options());
        rt.mount("main", column({}, {box({.id = "card", .width = 20, .height = 20, .background = "surface"})}));
        rt.frame();
        auto color_of = [&] {
            for (const auto& c : rt.display_list().commands())
                if (const auto* f = std::get_if<mrender::FillRect>(&c)) return f->paint.color;
            return Color::transparent();
        };
        expect(color_of() == Theme::light().color("surface"));
        auto before = rt.semantic_node(rt.find("main/card"));
        rt.set_theme(Theme::dark_theme());
        rt.frame();
        expect(color_of() == Theme::dark_theme().color("surface"));
        expect(rt.semantic_node(rt.find("main/card")) == before);
    };

    "grid tracks parse like CSS"_test = [] {
        auto t = parse_tracks("120 1fr minmax(80, 2fr) repeat(2, auto 10%)");
        expect(eq(t.size(), std::size_t{7}));
        expect(t[0].kind == mlibs::layout::Track::Kind::points && t[0].value == 120);
        expect(t[1].kind == mlibs::layout::Track::Kind::fr);
        expect(t[2].kind == mlibs::layout::Track::Kind::minmax && t[2].min_value == 80 && t[2].max_kind == mlibs::layout::Track::Kind::fr);
        expect(t[3].kind == mlibs::layout::Track::Kind::auto_ && t[4].kind == mlibs::layout::Track::Kind::percent);
        Runtime rt(options({300, 100}));
        rt.mount("main", column({}, {grid({.id = "g", .gap = 10}, "1fr 2fr",
                                          {box({.id = "a", .height = 10}), box({.id = "b"}), box({.id = "c", .height = 5})})}));
        rt.frame();
        expect(rt.bounds(rt.find("main/g/a")) == Rect{0, 0, 290.0f / 3, 10});
        expect(near(rt.bounds(rt.find("main/g/b")).x, 290.0 / 3 + 10, 1e-4));
        expect(rt.bounds(rt.find("main/g/c")).y == 20);
    };

    "painters draw in their own coordinates; transforms move hit testing"_test = [] {
        Runtime rt(options());
        rt.mount("main", column({.padding = 10}, {
                                    painter({.id = "dot", .width = 20, .height = 20,
                                             .paint = [](PaintContext& c) { c.list.fill_rect({0, 0, c.size.width, c.size.height}, Color::hex(0x00ff00)); }}),
                                    box({.id = "moved", .width = 20, .height = 20, .translate_x = 100}),
                                }));
        rt.frame();
        expect(rt.hit_test({15, 15}) == rt.find("main/dot"));
        expect(rt.hit_test({115, 35}) == rt.find("main/moved"));
        expect(rt.hit_test({15, 35}) == rt.find("main"));
        mrender::text::GlyphCache glyphs(fonts());
        auto px = draw(rt, glyphs);
        auto p = px.at(15, 15);
        expect(p.g == 255 && p.r == 0) << "the painter's green";
        mrender::CpuRenderer r;
        mrender::raster::Surface s2(200, 100);
        mrender::CpuOptions o;
        o.object_ids = true;
        (void)r.render(rt.display_list(), s2, {&rt.images(), &glyphs}, o);
        expect(rt.node_at_index(r.object_at(15, 15, 200)) == rt.find("main/dot")) << "a pixel traces back to its node";
        expect(eq(rt.origin(rt.find("main/dot")).line() > 0, true));
    };

    "immediate mode: ids from call sites, actions return true once, no build without cause"_test = [] {
        Runtime rt(options({300, 200}));
        int builds = 0, clicks = 0;
        bool dark = false;
        std::string label = "Add";
        rt.mount("main", immediate([&](Ui& ui) {
                     ++builds;
                     ui.column({.gap = 4}, [&] {
                         ui.text(std::format("clicked {} times", clicks));
                         if (ui.button(label, {.id = "add"})) ++clicks;
                         ui.checkbox("Dark", dark, {.id = "dark"});
                         for (int i = 0; i < 3; ++i) {
                             auto scope = ui.scope(i);
                             ui.text("row");
                         }
                     });
                 }));
        rt.frame({seconds(0), {}});
        expect(builds == 1);
        NodeId add = rt.find("main/add");
        expect(!rt.valid(add)) << "ids are paths: the button sits in the column";
        NodeId column = rt.children(rt.find("main"))[0];
        std::string col = rt.path(column);
        expect(col.starts_with("main/column:i")) << col;
        add = rt.find(col + "/add");
        expect(rt.valid(add));
        auto kids = rt.children(column);
        expect(kids.size() == 6);
        expect(rt.path(kids[3]) != rt.path(kids[4])) << "the id stack tells loop iterations apart";
        // Idle frames do not build.
        rt.frame({seconds(0.1), {}});
        rt.frame({seconds(0.2), {}});
        expect(builds == 1);
        // An action builds again, once; the button reports it once.
        expect(rt.act(add, "activate").exit_code() == std::optional<int>(0));
        expect(clicks == 1);
        rt.frame({seconds(0.3), {}});
        expect(rt.get(kids[0], "text").as_string() == "clicked 1 times");
        const int after = builds;
        rt.frame({seconds(0.4), {}});
        expect(builds == after && clicks == 1);
        // Labels are not ids (S-9): renaming keeps the node.
        label = "Plus";
        expect(rt.act(add, "activate").exit_code() == std::optional<int>(0));
        rt.frame({seconds(0.5), {}});
        expect(rt.find(col + "/add") == add && clicks == 2);
        // The stand-in checkbox (no base components linked) toggles its bool.
        expect(rt.act(rt.find(col + "/dark"), "activate").exit_code() == std::optional<int>(0));
        expect(dark);
        // Ids of automatic nodes are the same in the next build.
        expect(rt.path(rt.children(column)[3]) == rt.path(kids[3]));
    };

    "immediate mode: a generated id is the call site's file by its own name and line — the same wherever the source was checked out, whichever compiler"_test = [] {
        Runtime rt(options({300, 200}));
        std::source_location site;
        rt.mount("main", immediate([&](Ui& ui) {
                     site = std::source_location::current(); ui.column({}, [] {}); ui.column({}, [] {});  // one line: two columns
                 }));
        rt.frame({seconds(0), {}});
        std::string_view file = site.file_name();
        file.remove_prefix(file.find_last_of("/\\") + 1);
        const std::uint32_t h = mlibs::hash::fnv1a32(std::format("{}:{}", file, site.line()));
        const auto kids = rt.children(rt.find("main"));
        expect(kids.size() == 2);
        if (kids.size() != 2) return;
        const std::string first(rt.path(kids[0])), second(rt.path(kids[1]));
        expect(first.ends_with(std::format("column:i{:08x}", h))) << std::format("{} from {}:{}", first, file, site.line());
        expect(second.ends_with(std::format("column:i{:08x}.1", h))) << std::format("the second on the line, in order: {}", second);
    };

    "immediate mode: timers and events drive builds; retained views nest"_test = [] {
        Runtime rt(options({300, 200}));
        int builds = 0, ticks = 0, downs = 0;
        auto shared = signal(std::string("retained"));
        rt.mount("main", immediate([&](Ui& ui) {
                     ++builds;
                     if (ticks < 3) {
                         ++ticks;
                         ui.rebuild_after(seconds(1));
                     }
                     ui.add(painter({.id = "pad", .width = 50, .height = 50}));
                     if (ui.event("pad", "pointer_down")) ++downs;
                     ui.add(text({.id = "nested", .text = shared}));
                 }));
        rt.frame({seconds(0), {}});
        expect(builds == 1);
        rt.frame({seconds(0.5), {}});
        expect(builds == 1);
        auto out = rt.frame({seconds(1.0), {}});
        expect(builds == 2);
        expect(out.next_timer.has_value() && *out.next_timer == seconds(2.0));
        rt.frame({seconds(2.0), {}});
        rt.frame({seconds(3.0), {}});
        rt.frame({seconds(4.0), {}});
        expect(builds == 4 && ticks == 3);
        // The first build asked about pointer_down: from then on it arrives.
        rt.frame({seconds(4.0), {pointer(PointerKind::down, 10, 10), pointer(PointerKind::up, 10, 10)}});
        expect(downs == 1);
        // A retained text inside updates by its binding, no build needed.
        const int before = builds;
        shared.set("still retained");
        rt.frame({seconds(4.1), {}});
        expect(builds == before);
        expect(rt.get(rt.find("main/nested"), "text").as_string() == "still retained");
    };

    "development aids: timings, history, inspection, debug overlays, slow frames"_test = [] {
        Runtime rt(options({240, 160}));
        rt.mount("main", column({.padding = 8, .gap = 4}, {
                                    text({.id = "title", .text = "Hello"}),
                                    box({.id = "card", .width = 60, .height = 30, .background = "accent", .radius = 4}),
                                }));
        auto out = rt.frame();
        const FrameTimings& t = out.stats.timings;
        expect(t.total > 0 && t.layout >= 0 && t.paint > 0 && t.total >= t.layout + t.paint - 1e-9);
        rt.frame();
        expect(rt.frame_history().size() == 2);
        auto info = rt.inspect(rt.find("main/card"));
        expect(info.get("type")->as_string() == "box" && info.get("id")->as_string() == "main/card");
        expect(info.get("source")->as_string().find("view_test.cpp") != std::string_view::npos) << "where it was built";
        expect(info.get("props")->get("background")->as_string() == "accent");
        expect(info.get("layout")->get("width")->as_double() == 60 && info.get("bounds")->list()->size() == 4);
        // Overlays add to the list; with them off it is what it was.
        const std::size_t plain = rt.display_list().size();
        rt.set_debug({.bounds = true, .hud = true});
        rt.frame();
        expect(rt.display_list().size() > plain + 3) << std::format("{} vs {}", rt.display_list().size(), plain);
        rt.set_debug({.repaints = true, .inspector = true});
        rt.set(rt.find("main/card"), "background", Value("#ff0000"));
        rt.frame({std::nullopt, {[] { PointerEvent p; p.position = {20, 40}; return InputEvent(p); }()}});
        const std::size_t with_flash = rt.display_list().size();
        expect(with_flash > plain);
        rt.set_debug({});
        rt.frame();
        expect(rt.display_list().size() == plain) << "off: nothing of it remains";
        // A slow frame logs its phases in the "frame" category.
        set_log_history(64);
        set_log_sink([](void*, const LogRecord&) {}, nullptr);
        rt.set_debug({.slow_frame_ms = 1e-9});
        rt.set(rt.find("main/title"), "text", Value("Hello again"));
        rt.frame();
        auto logs = recent_logs(10, Level::warning);
        expect(!logs.empty() && logs.back().category == "frame" && logs.back().message.find("layout") != std::string::npos) << (logs.empty() ? "no record" : logs.back().message);
        set_log_sink(nullptr, nullptr);
    };

    "pixels are the same on every platform"_test = [] {
        // Its own fonts: font references are numbered in the order they are
        // first used, and the list hash includes them.
        mlibs::text::FontCollection own{mlibs::text::harfbuzz::shaper()};
        expect(own.add_defaults().has_value());
        RuntimeOptions o = options({240, 120});
        o.fonts = &own;
        o.scale = 2;
        Runtime rt(o);
        rt.mount("main", column({.padding = 12, .gap = 8, .background = "background"}, {
                                    text({.text = "openmui — 你好 مرحبا", .style = "heading"}),
                                    row({.gap = 6}, {
                                        box({.width = 40, .height = 24, .background = "accent", .radius = 6, .shadow = "md"}),
                                        box({.width = 40, .height = 24, .border_color = "border_strong", .border_width = 1.5f, .radius = 12}),
                                        box({.width = 24, .height = 24, .background = "#16a34a", .opacity = 0.5f, .rotation = 45}),
                                    }),
                                    text({.text = "Body text wraps when it is longer than the line.", .max_lines = 1}),
                                }));
        rt.frame();
        mrender::text::GlyphCache glyphs(own);
        auto px = draw(rt, glyphs);
        Hash h;
        for (int y = 0; y < px.height(); ++y)
            h.bytes(std::as_bytes(std::span(px.row(y), static_cast<std::size_t>(px.width()))));
        const std::uint64_t list_hash = 0x21f51aab4284f3ddULL;
        std::println("view pixels {:016x} list {:016x}", h.value(), rt.display_list().hash());
        mlibs::image::View v{reinterpret_cast<const std::uint8_t*>(px.pixels().data()), px.width(), px.height(), px.width() * 4};
        expect(mlibs::image::save_png(scratch_dir("view") / "scene@2x.png", v).has_value());
        expect(rt.display_list().balanced());
        // Pinned: GCC and LLVM, Linux, macOS and Windows render this scene to the same bytes.
        expect(h.value() == 0xc1562298c3eb74e8ULL) << std::format("pixels {:016x}", h.value());
        expect(rt.display_list().hash() == list_hash) << std::format("list {:016x}", rt.display_list().hash());
    };

    "seeking back past an interruption shows what was played (D-60: the segments are the history)"_test = [] {
        Runtime rt(options({400, 100}));
        auto wide = signal(0);
        rt.mount("main", column({}, {box({.id = "bar",
                                           .width = Prop<Dim>(Source{std::nullopt, [wide] { return Value(wide.get() == 0 ? 50.0 : wide.get() == 1 ? 350.0 : 120.0); }, {}}),
                                           .height = 10, .background = "#4f46e5",
                                           .animate = {{"width", Transition::spring_with(hanim::springs::gentle)}}})}));
        rt.frame({seconds(0), {}});
        wide.set(1);                     // to 350 …
        std::vector<float> played;
        for (int f = 0; f <= 150; ++f) {
            if (f == 24) wide.set(2);    // … interrupted at 0.4 s, to 120
            rt.frame({seconds(f / 60.0), {}});
            played.push_back(rt.bounds(rt.find("main/bar")).width);
        }
        int differing = 0;
        for (int f : {3, 12, 23, 24, 30, 61, 90, 7, 140}) {
            rt.seek_time(seconds(f / 60.0));
            rt.frame({seconds(10 + f), {}});
            if (rt.bounds(rt.find("main/bar")).width != played[static_cast<std::size_t>(f)]) ++differing;
        }
        expect(eq(differing, 0));
        rt.release_time();
    };

    "glyph motion: any node's text, glyph by glyph, a function of time (D-68)"_test = [] {
        mrender::text::GlyphCache glyphs(fonts());
        Runtime plain(options({260, 60}));
        plain.mount("main", column({.padding = 8}, {text({.id = "t", .text = "Hello glyph motion"})}));
        plain.frame({seconds(0), {}});
        const auto rest = draw(plain, glyphs).hash();
        Runtime empty(options({260, 60}));
        empty.mount("main", column({.padding = 8}, {}));
        empty.frame({seconds(0), {}});
        const auto blank = draw(empty, glyphs).hash();

        Runtime rt(options({260, 60}));
        rt.mount("main", column({.padding = 8}, {animate_glyphs(text({.id = "t", .text = "Hello glyph motion"}), GlyphMotion::rise())}));
        rt.frame({seconds(0), {}});
        expect(draw(rt, glyphs).hash() == blank) << "at its start every word is hidden";
        expect(rt.semantic_node(rt.find("main/t")).states.has(State::animating)) << "and the node is animating";
        rt.frame({seconds(0.3), {}});
        const auto mid = draw(rt, glyphs).hash();
        expect(mid != blank && mid != rest) << "words on their way";
        rt.frame({seconds(3), {}});
        expect(draw(rt, glyphs).hash() == rest) << "at its end, the text as it is without motion";
        expect(!rt.semantic_node(rt.find("main/t")).states.has(State::animating)) << "settled";
        // Seeking back renders the same frame as playing to it.
        rt.seek_time(seconds(0.3));
        rt.frame({seconds(3.1), {}});
        expect(draw(rt, glyphs).hash() == mid) << "seek consistency";
        rt.release_time();
        // Reduced motion: the end at once.
        Runtime calm(options({260, 60}));
        calm.set_reduce_motion(true);
        calm.mount("main", column({.padding = 8}, {animate_glyphs(text({.id = "t", .text = "Hello glyph motion"}), GlyphMotion::gather(7))}));
        calm.frame({seconds(0), {}});
        expect(draw(calm, glyphs).hash() == rest) << "reduced motion shows the end";
        // Set later (by an agent or a script): it starts at the runtime's time then.
        plain.frame({seconds(1), {}});
        plain.set(plain.find("main/t"), "glyph_motion", to_value(GlyphMotion::typewriter(seconds(0.05))));
        plain.frame({seconds(1), {}});
        expect(draw(plain, glyphs).hash() == blank) << "the typewriter starts empty";
        plain.frame({seconds(1.12), {}});
        const auto typed = draw(plain, glyphs).hash();
        expect(typed != blank && typed != rest) << "a few letters typed";
        plain.frame({seconds(9), {}});
        expect(draw(plain, glyphs).hash() == rest);
    };

    "theme scopes: a subtree drawn in a theme of its own, its hooks told it, the rest in the runtime's; set again, the runtime's changed, removed"_test = [] {
        mrender::text::GlyphCache glyphs(fonts());
        Runtime rt(options({200, 60}));  // the light theme
        Color seen_ctx, seen_services;
        auto panel = [](std::string id, std::vector<Element> kids) {
            return box({.id = std::move(id), .width = 100, .height = 60, .background = "surface"}, std::move(kids)).prop("padding", Source{Value("l"), {}, {}});
        };
        rt.mount("main", row({}, {panel("out", {box({.id = "o", .width = 4, .height = 4})}),
                                  panel("in", {painter({.id = "p", .width = 4, .height = 4, .paint = [&](PaintContext& c) {
                                                            seen_ctx = c.theme.color("surface");
                                                            seen_services = c.services.theme().color("surface");
                                                        }})})
                                      .prop("theme_scope", Source{Value("preview"), {}, {}})}));
        rt.frame();
        auto px = [&](int x) {
            const auto s = draw(rt, glyphs);
            const auto c = s.at(x, 50);
            return (static_cast<std::uint32_t>(c.r) << 16) | (static_cast<std::uint32_t>(c.g) << 8) | c.b;
        };
        expect(rt.bounds(rt.find("main/in/p")).x == 116 && px(150) == 0xffffff) << "a scope not registered: the runtime's theme";
        Theme dark = Theme::dark_theme();
        dark.spacing["l"] = 30;
        rt.set_scope("preview", dark);
        rt.frame();
        expect(rt.bounds(rt.find("main/in/p")).x == 130) << "its spacing";
        expect(rt.bounds(rt.find("main/out/o")).x == 16) << "the rest keeps the runtime's";
        expect(eq(px(150), 0x111827u));
        expect(eq(px(50), 0xffffffu));
        expect(seen_ctx == Color::hex(0x111827) && seen_services == Color::hex(0x111827)) << "a hook asking the services is told its scope's theme";
        expect(rt.theme_of(rt.find("main/in/p")).color("surface") == Color::hex(0x111827) && rt.theme().color("surface") == Color::hex(0xffffff)) << "and outside a hook, the runtime's";
        dark.colors["surface"] = Color::hex(0x224466);
        rt.set_scope("preview", dark);
        rt.frame();
        expect(eq(px(150), 0x224466u));
        rt.set_theme(Theme::dark_theme());
        rt.frame();
        expect(px(50) == 0x111827 && px(150) == 0x224466) << "the runtime's theme changes the rest only";
        rt.remove_scope("preview");
        rt.frame();
        expect(px(150) == 0x111827 && rt.bounds(rt.find("main/in/p")).x == 116) << "removed: the runtime's again";
        expect(rt.scope_theme("preview") == nullptr);
    };

    "theme scopes: their own effect rules (\"window\" is the node that joins), and a cross-fade of their area only"_test = [] {
        mrender::text::GlyphCache glyphs(fonts());
        auto make = [](Runtime& rt) {
            rt.mount("main", row({}, {box({.id = "out", .width = 100, .height = 60, .background = "accent"}, {box({.width = 30, .height = 30, .background = "surface"})}),
                                      box({.id = "in", .width = 100, .height = 60, .background = "accent"}, {box({.width = 30, .height = 30, .background = "surface"})})
                                          .prop("theme_scope", Source{Value("preview"), {}, {}})}));
        };
        auto half = [&](Runtime& rt, bool right) {
            const auto s = draw(rt, glyphs);
            Hash h;
            // The left 90 columns, or the right half: a blur reaches a few pixels past its node.
            for (int y = 0; y < 60; ++y) h.bytes(std::as_bytes(std::span(s.row(y) + (right ? 100 : 0), right ? 100 : 90)));
            return h.hex();
        };
        Runtime plain(options({200, 60}));
        make(plain);
        plain.set_scope("preview", Theme::light());
        plain.frame({seconds(0), {}});
        Value blur;
        blur.set("name", "blur").set("radius", 3.0);
        Runtime rt(options({200, 60}));
        make(rt);
        rt.set_scope("preview", Theme::light(), {EffectRule{"window", blur}});
        rt.frame({seconds(0), {}});
        expect(half(rt, false) == half(plain, false)) << "outside: no effect";
        expect(half(rt, true) != half(plain, true)) << "the scope's window rule on the node that joins it";
        // A cross-fade of the scope's area: the rest is never touched.
        rt.set_scope("preview", Theme::light());
        rt.frame({seconds(1), {}});
        const auto before_out = half(rt, false), before_in = half(rt, true);
        rt.crossfade(seconds(1), "preview");
        rt.set_scope("preview", Theme::dark_theme());
        rt.frame({seconds(1.5), {}});
        const auto mid_out = half(rt, false), mid_in = half(rt, true);
        rt.frame({seconds(3), {}});
        expect(mid_out == before_out && half(rt, false) == before_out) << "outside the scope: as it was, throughout";
        expect(mid_in != before_in && mid_in != half(rt, true)) << "inside: on its way from the one to the other";
    };

    "glyph motion takes the text's decorations along: an underline under the glyphs moves and fades with them, a background taller than a line and a fill beside them stay"_test = [] {
        static const mrender::Glyph word[] = {{.id = 1, .position = {0, 0}}, {.id = 2, .position = {9, 0}}, {.id = 3, .position = {18, 0}}};
        GlyphMotion m;
        m.domain = GlyphDomain::glyph;
        m.from = {.y = 10, .opacity = 0};
        m.transition = Transition::tween(seconds(1), hanim::ease::linear);
        m.stagger = seconds(0);
        Runtime rt(options({200, 80}));
        rt.mount("main", column({}, {animate_glyphs(painter({.id = "p", .width = 200, .height = 60, .paint = [](PaintContext& c) {
                                                       c.list.fill_rect({0, 0, 200, 60}, Color::hex(0x202020));     // the whole box: no decoration
                                                       c.list.draw_glyphs({}, 16, {10, 30}, word, mrender::Paint::solid(Color::hex(0xffffff)));
                                                       c.list.fill_rect({10, 32, 27, 1}, Color::hex(0xffffff));      // the underline
                                                       c.list.fill_rect({120, 20, 20, 12}, Color::hex(0xff0000));    // beside the text
                                                   }}),
                                                   m)}));
        rt.frame({seconds(0), {}});
        rt.frame({seconds(0.5), {}});
        std::vector<mrender::FillRect> fills;
        for (const auto& c : rt.display_list().commands())
            if (const auto* f = std::get_if<mrender::FillRect>(&c)) fills.push_back(*f);
        expect(fills.size() == 3);
        if (fills.size() != 3) return;
        expect(fills[0].rect == Rect{0, 0, 200, 60} && fills[0].paint.color.a == 1) << "the box stays";
        expect(near(fills[1].rect.y, 37.0, 1e-4));
        expect(near(fills[1].paint.color.a, 0.5, 1e-4));
        expect(fills[1].rect.x == 10 && fills[1].rect.width == 27) << "the underline halfway, with its glyphs";
        expect(fills[2].rect == Rect{120, 20, 20, 12} && fills[2].paint.color.a == 1) << "the fill beside the text stays";
        rt.frame({seconds(2), {}});
        for (const auto& c : rt.display_list().commands())
            if (const auto* f = std::get_if<mrender::FillRect>(&c); f && f->rect.height == 1) expect(f->rect.y == 32 && f->paint.color.a == 1) << "at rest, where it was drawn";
    };

    "glyph motion on a container: its descendants' text, each a paragraph; one with its own motion keeps it"_test = [] {
        mrender::text::GlyphCache glyphs(fonts());
        auto first = [] { return text({.id = "a", .text = "First paragraph"}); };
        auto second = [] { return text({.id = "b", .text = "Second paragraph"}); };
        auto at = [&](Element tree, double t) {
            Runtime rt(options({260, 80}));
            rt.mount("main", column({.padding = 8}, {std::move(tree)}));
            rt.frame({seconds(0), {}});
            if (t > 0) rt.frame({seconds(t), {}});
            return draw(rt, glyphs).hash();
        };
        const auto rest = at(column({.id = "c", .gap = 4}, {first(), second()}), 0);
        Element hidden = second();
        hidden.prop("opacity", Source{Value(0.0), {}, {}});
        const auto first_only = at(column({.id = "c", .gap = 4}, {first(), std::move(hidden)}), 0);
        // Line by line, a second apart: each paragraph's first line is its own element.
        GlyphMotion m;
        m.domain = GlyphDomain::line;
        m.from = {.opacity = 0};
        m.transition = Transition::tween(seconds(0.2), hanim::ease::linear);
        m.stagger = seconds(1);
        expect(at(animate_glyphs(column({.id = "c", .gap = 4}, {first(), second()}), m), 0.5) == first_only) << "the first paragraph in, the second still to come";
        expect(at(animate_glyphs(column({.id = "c", .gap = 4}, {first(), second()}), m), 2) == rest) << "both in";
        // The second has its own motion: it keeps it, the container's takes the rest.
        const GlyphMotion typed = GlyphMotion::typewriter(seconds(0.05));
        const auto own = at(column({.id = "c", .gap = 4}, {first(), animate_glyphs(second(), typed)}), 0.5);
        expect(at(animate_glyphs(column({.id = "c", .gap = 4}, {first(), animate_glyphs(second(), typed)}), m), 0.5) == own) << "its own typewriter, not the container's lines";
    };

    "pixel effects on any node: its whole drawing, driven by time (D-68)"_test = [] {
        mrender::text::GlyphCache glyphs(fonts());
        auto card = [] {
            return box({.id = "card", .padding = 10, .background = "accent", .radius = 10},
                       {text({.id = "t", .text = "Burst into particles", .color = "on_accent"})});
        };
        Runtime plain(options({260, 80}));
        plain.mount("main", column({.padding = 8}, {card()}));
        plain.frame({seconds(0), {}});
        const auto rest = draw(plain, glyphs).hash();
        Runtime empty(options({260, 80}));
        empty.mount("main", column({.padding = 8}, {}));
        empty.frame({seconds(0), {}});
        const auto blank = draw(empty, glyphs).hash();

        Runtime rt(options({260, 80}));
        rt.mount("main", column({.padding = 8}, {card()}));
        rt.frame({seconds(0), {}});
        Value fx;
        fx.set("name", "particles").set("duration", 1.0).set("seed", 3.0).set("spread", 50.0).set("ease", "linear");
        rt.set(rt.find("main/card"), "pixel_effect", fx);
        rt.frame({seconds(0), {}});
        expect(draw(rt, glyphs).hash() == rest) << "progress 0: the node as it is";
        expect(rt.semantic_node(rt.find("main/card")).states.has(State::animating));
        rt.frame({seconds(0.4), {}});
        const auto mid = draw(rt, glyphs).hash();
        expect(mid != rest && mid != blank) << "bursting";
        rt.frame({seconds(1.5), {}});
        expect(draw(rt, glyphs).hash() == blank) << "gone at the end";
        expect(!rt.semantic_node(rt.find("main/card")).states.has(State::animating)) << "settled";
        rt.seek_time(seconds(0.4));
        rt.frame({seconds(2), {}});
        expect(draw(rt, glyphs).hash() == mid) << "seek consistency";
        rt.release_time();
        // Backwards: gathered out of the cloud, ending as the node itself.
        rt.frame({seconds(3), {}});
        fx.set("reverse", true);
        rt.set(rt.find("main/card"), "pixel_effect", fx);
        rt.frame({seconds(3), {}});
        expect(draw(rt, glyphs).hash() == blank) << "reversed: starts gone";
        rt.frame({seconds(5), {}});
        expect(draw(rt, glyphs).hash() == rest) << "and ends whole";
        // A static effect stays on; null removes it.
        Value blur;
        blur.set("name", "blur").set("radius", 3.0);
        rt.set(rt.find("main/card"), "pixel_effect", blur);
        rt.frame({seconds(5), {}});
        expect(draw(rt, glyphs).hash() != rest) << "blurred";
        rt.set(rt.find("main/card"), "pixel_effect", Value{});
        rt.frame({seconds(5), {}});
        expect(draw(rt, glyphs).hash() == rest) << "and back";
    };

    "a node's box as drawn: through its own and its ancestors' visual transforms"_test = [] {
        Runtime rt(options({400, 300}));
        rt.mount("main", stack({.id = "frame", .width = 400, .height = 300, .align = "start"},
                               {box({.id = "card", .width = 200, .height = 100, .translate_x = 50, .translate_y = 20, .scale = 2},
                                    {box({.id = "dot", .width = 10, .height = 10})})}));
        rt.frame({seconds(0), {}});
        const NodeId card = rt.find("main/card"), dot = rt.find("main/card/dot");
        expect(rt.bounds(card) == Rect{0, 0, 200, 100}) << "the layout's box, before the transforms";
        // Scaled twice about its centre (100, 50), then moved by (50, 20).
        expect(rt.drawn_bounds(card) == Rect{-50, -30, 400, 200}) << "as drawn";
        expect(rt.drawn_bounds(dot) == Rect{-50, -30, 20, 20}) << "a child under its parent's transforms";
        // Where they are as set (the tree's bounds): the same at rest.
        expect(rt.screen_bounds(card) == Rect{-50, -30, 400, 200} && rt.screen_bounds(dot) == Rect{-50, -30, 20, 20}) << "as set";
        expect(rt.semantic_node(dot).bounds && rt.semantic_node(dot).bounds->width == 20) << "the tree states it so";
    };

    "glyph motion: domains, ranges, orders, randomness, round trips"_test = [] {
        std::vector<mrender::Glyph> g;
        for (std::uint32_t i = 0; i < 6; ++i) g.push_back({1, {static_cast<float>(i) * 10, 0}, i, i, i / 3, 0});
        const std::array<std::span<const mrender::Glyph>, 1> one{std::span<const mrender::Glyph>(g)};
        GlyphMotion m;
        m.domain = GlyphDomain::word;
        m.from = {.y = 10};
        m.to = {};
        m.transition = Transition::tween(seconds(0.2), hanim::ease::linear);
        m.stagger = seconds(0.1);
        auto y = [&](const GlyphFrame& f, std::size_t i) { return f.styles[0].empty() ? 0.0f : f.styles[0][i].transform.f; };
        auto f = glyph_frame(m, seconds(0.1), one);
        expect(std::abs(y(f, 0) - 5) < 1e-4 && std::abs(y(f, 2) - 5) < 1e-4) << "the first word, half way";
        expect(std::abs(y(f, 3) - 10) < 1e-4) << "the second word, not started";
        expect(std::abs(f.ends.count() - 0.3) < 1e-9 && f.moving);
        m.order = hanim::StaggerOrder::reverse;
        f = glyph_frame(m, seconds(0.1), one);
        expect(std::abs(y(f, 3) - 5) < 1e-4 && std::abs(y(f, 0) - 10) < 1e-4) << "reverse: the last word first";
        m.order = hanim::StaggerOrder::forward;
        m.begin = 3;
        f = glyph_frame(m, seconds(0), one);
        expect(f.styles[0][0].plain() && !f.styles[0][3].plain()) << "outside the byte range nothing moves";
        // Seeded randomness: the same seed, the same frame; another seed, another.
        auto r1 = GlyphMotion::gather(1), r2 = GlyphMotion::gather(2);
        const auto a = glyph_frame(r1, seconds(0.05), one), b = glyph_frame(r1, seconds(0.05), one), c = glyph_frame(r2, seconds(0.05), one);
        expect(a.styles[0][1].transform == b.styles[0][1].transform && !(a.styles[0][1].transform == c.styles[0][1].transform));
        // Every preset survives the trip through a property value.
        for (const GlyphMotion& p : {GlyphMotion::typewriter(), GlyphMotion::rise(), GlyphMotion::gather(3), GlyphMotion::scatter(4), GlyphMotion::wave()}) {
            const auto back = glyph_motion_from(to_value(p));
            expect(back && *back == p) << to_value(p).json();
        }
        expect(GlyphMotion::wave().repeat == 0 && glyph_frame(GlyphMotion::wave(), seconds(100), one).moving) << "a wave never ends";
        // The transition's delay holds every element at `from` until it has passed; it survives the trip too.
        GlyphMotion later = m;
        later.begin = 0;
        later.transition.delay = seconds(2);
        const auto held = glyph_frame(later, seconds(1.9), one), going = glyph_frame(later, seconds(2.1), one);
        GlyphMotion now = later;
        now.transition.delay = seconds(0);
        const auto plain = glyph_frame(now, seconds(0.1), one);
        expect(std::abs(y(held, 0) - 10) < 1e-4 && held.moving) << "held at its start before the delay";
        expect(going.styles[0][0].transform == plain.styles[0][0].transform) << "then as the undelayed motion, the delay later";
        expect(std::abs(going.ends.count() - 2.3) < 1e-9);
        const auto back = glyph_motion_from(to_value(later));
        expect(back && *back == later && back->transition.delay.count() == 2) << to_value(later).json();
    };

    "an address outside the program: only http, https and mailto; the host opens it; every one kept"_test = [] {
        Runtime rt(options());
        expect(!rt.open_url("https://example.org/a")) << "no host: nothing opens it";
        std::vector<std::string> host;
        rt.set_url_opener([&](std::string_view url) {
            host.emplace_back(url);
            return true;
        });
        expect(rt.open_url("mailto:someone@example.org"));
        expect(!rt.open_url("javascript:alert(1)")) << "a script is not an address";
        expect(!rt.open_url("file:///etc/passwd")) << "nor a file";
        expect(host == std::vector<std::string>{"mailto:someone@example.org"});
        expect(rt.opened() == std::vector<std::string>{"https://example.org/a", "mailto:someone@example.org"}) << "what was asked for, in order";
    };

    "pointer_events none: the node and all inside it take no pointer; what it covers does"_test = [] {
        Runtime rt(options());
        int under = 0, over = 0;
        rt.mount("main", stack({.width = 200, .height = 100},
                               {box({.id = "under", .width = 200, .height = 100, .label = "Under", .on = {{"press", [&](const Value&) { ++under; }}}}),
                                column({.id = "hud", .width = 200, .height = 100},
                                       {box({.id = "over", .width = 200, .height = 100, .label = "Over", .on = {{"press", [&](const Value&) { ++over; }}}})})
                                    .prop("pointer_events", Source{Value("none"), {}, {}})}));
        rt.frame();
        expect(rt.hit_test({50, 50}) == rt.find("main/under")) << rt.path(rt.hit_test({50, 50}));
        rt.frame({std::nullopt, {PointerEvent{.kind = PointerKind::down, .position = {50, 50}, .button = MouseButton::left, .buttons = 1},
                                 PointerEvent{.kind = PointerKind::up, .position = {50, 50}, .button = MouseButton::left}}});
        expect(under == 1 && over == 0) << std::format("under {} over {}", under, over);
    };

    "a component's own motion is animating to readers (a scroll easing to its place): settled only when it is"_test = [] {
        Runtime rt(options({200, 100}));
        std::vector<Element> rows;
        for (int i = 0; i < 40; ++i) rows.push_back(box({.height = 30, .label = std::format("row {}", i)}));
        rt.mount("main", scroll({.id = "list", .width = Dim(200.0f), .height = Dim(100.0f)}, {column({}, std::move(rows))}));
        rt.frame({seconds(0), {}});
        const NodeId list = rt.find("main");
        Invocation call;
        call.args = Value{}.set("x", 0.0).set("y", 600.0);
        expect(rt.act(list, "scroll_to", call).exit_code() == std::optional<int>(0)) << "scrolled";
        rt.frame({seconds(0.05), {}});
        rt.frame({seconds(0.06), {}});
        expect(rt.semantic_node(list).states.has(State::animating)) << "on its way: animating";
        for (double t = 0.1; t < 2; t += 0.05) rt.frame({seconds(t), {}});
        expect(!rt.semantic_node(list).states.has(State::animating)) << "there: settled";
    };

    "less transparency asked for: the theme's translucent surfaces solid, as they look over the background; focus and selection keep their alpha"_test = [] {
        RuntimeOptions o = options();
        o.theme.colors["background"] = Color::hex(0x1e1b4b);
        o.theme.colors["surface"] = Color::hex(0xffffff, 0.1f);
        o.theme.colors["focus"] = Color::hex(0x6366f1, 0.55f);
        Runtime rt(std::move(o));
        Color surface, focus;
        rt.mount("main", column({}, {painter({.id = "p", .width = 20, .height = 20, .paint = [&](PaintContext& c) {
                                                  surface = c.theme.color("surface");
                                                  focus = c.theme.color("focus");
                                              }})}));
        rt.frame();
        expect(surface.a < 0.2f) << "translucent as the theme has it";
        rt.set_reduce_transparency(true);
        rt.frame();
        expect(surface.a == 1 && std::abs(surface.r - (0x1e / 255.0f * 0.9f + 0.1f)) < 1e-3) << std::format("solid: {} {} {} {}", surface.r, surface.g, surface.b, surface.a);
        expect(focus.a < 0.6f) << "focus keeps its alpha";
        rt.set_reduce_transparency(false);
        rt.frame();
        expect(surface.a < 0.2f) << "and back";
    };

    "a person's click answers an external action (S-2a); an agent's input does not — its click asks the person"_test = [] {
        Runtime rt(options());
        int opened = 0;
        rt.mount("main", column({}, {box({.id = "open", .width = 60, .height = 30, .label = "Open the file", .on = {{"press", [&](const Value&) { ++opened; }}}})
                                         .prop("effect", Source{Value("external"), {}, {}})
                                         .prop("answer", Source{Value("yes"), {}, {}})}));
        rt.frame();
        const Rect r = rt.screen_bounds(rt.find("main/open"));
        const Point c{r.x + r.width / 2, r.y + r.height / 2};
        auto click = [&] {
            rt.frame({std::nullopt, {PointerEvent{.kind = PointerKind::down, .position = c, .button = MouseButton::left, .buttons = 1},
                                     PointerEvent{.kind = PointerKind::up, .position = c, .button = MouseButton::left}}});
        };
        click();
        expect(eq(opened, 1));  // the person's click is the answer
        rt.set_input_actor(Actor{"agent", "sly", {}});
        click();
        rt.set_input_actor(std::nullopt);
        expect(eq(opened, 1));  // the agent's is not: it needs the person's answer
    };

    "readonly: read, not changed — an action that changes it is refused and says why; the state tells every reader"_test = [] {
        Runtime rt(options());
        int pressed = 0;
        rt.mount("main", column({}, {box({.id = "lamp", .width = 40, .height = 20, .label = "Lamp", .on = {{"press", [&](const Value&) { ++pressed; }}}})
                                         .prop("readonly", Source{Value("the circuit lights it"), {}, {}}),
                                     box({.id = "plain", .width = 40, .height = 20, .label = "Plain", .on = {{"press", [&](const Value&) { ++pressed; }}}})
                                         .prop("readonly", Source{Value(true), {}, {}})}));
        rt.frame();
        Invocation call;
        call.actor = {"agent", "test", {}};
        const Envelope why = rt.act(rt.find("main/lamp"), "activate", call);
        expect(why.exit_code() == std::optional<int>(1) && why.ndjson().contains("read-only: the circuit lights it")) << why.ndjson();
        const Envelope plain = rt.act(rt.find("main/plain"), "activate", call);
        expect(plain.exit_code() == std::optional<int>(1) && plain.ndjson().contains("'main/plain' is read-only")) << plain.ndjson();
        expect(eq(pressed, 0));
        expect(rt.semantic_node(rt.find("main/lamp")).states.has(State::readonly)) << "the state";
    };

    "what others did here: the journal's entries numbered, timed and with their arguments; the one an undo takes back now; undone as its actor"_test = [] {
        Runtime rt(options());
        rt.mount("main", column({}, {tally("a"), box({.id = "panel"}, {tally("b")}).prop("undo_scope", Source{Value(true), {}, {}})}));
        rt.frame();
        const NodeId a = rt.find("main/a"), b = rt.find("main/panel/b"), panel = rt.find("main/panel");
        Invocation agent;
        agent.actor = {"agent", "guide", {}};
        agent.args = Value{}.set("value", std::int64_t{5});
        expect(rt.act(a, "set_value", agent).exit_code() == std::optional<int>(0));
        rt.clock().advance(seconds(1));
        expect(rt.act(b, "increment").exit_code() == std::optional<int>(0));
        const auto j = rt.action_journal();
        expect(j.size() == 2 && j[0].id == 1 && j[1].id == 2) << "numbered from 1";
        expect(j[0].actor == "agent:guide" && j[0].args.get("value") && j[0].args.get("value")->as_int() == 5) << "whose, with what";
        expect(j[1].at > j[0].at) << "when";
        expect(rt.undoes(1) == rt.root() && rt.undoes(2) == panel) << "each the last of its history: its scope's undo takes it back";
        expect(rt.act(a, "increment").exit_code() == std::optional<int>(0));
        expect(!rt.valid(rt.undoes(1)) && rt.undoes(3) == rt.root()) << "not the last any more";
        expect(rt.undo_entry(3, nullptr) && rt.semantic_node(a).value.as_int() == 5) << "taken back, as the person";
        expect(rt.action_journal().back().actor == Actor{"person", "user", {}}.text() && rt.action_journal().back().action == "undo") << "the undo journaled as its actor's";
        expect(rt.undoes(1) == rt.root()) << "the agent's is the last again";
        expect(rt.undo_entry(1, &agent.actor) && rt.semantic_node(a).value.as_int() == 0) << "taken back by the agent";
        expect(rt.redo(rt.root()).exit_code() == std::optional<int>(0) && rt.undoes(1) == rt.root()) << "done again, still that entry";
        expect(!rt.undo_entry(99, nullptr)) << "no such entry";
    };

    "the person's own agent: none where the host cannot link one; the host's linker, its states heard; a node pointed out over the frame"_test = [] {
        Runtime rt(options());
        expect(rt.agent_link().state == "unavailable" && rt.link_agent().empty()) << "no host linker: unavailable";
        int stops = 0;
        rt.set_agent_linker({[&] {
                                 rt.agent_link_changed({"waiting", "K7Q4-42MX", {}, {}, 47110});
                                 return std::string("K7Q4-42MX");
                             },
                             [&] { ++stops; }});
        expect(rt.agent_link().state == "idle") << "a host that can: idle";
        const std::uint64_t r = rt.agent_link_revision();
        expect(rt.link_agent() == "K7Q4-42MX" && rt.agent_link().state == "waiting" && rt.agent_link().port == 47110);
        rt.agent_link_changed({"paired", "K7Q4-42MX", "claude-code", {}, 47110});
        expect(rt.agent_link().agent == "claude-code" && rt.agent_link_revision() == r + 2);
        rt.unlink_agent();
        expect(eq(stops, 1));
        rt.mount("main", column({.padding = 10}, {box({.id = "target", .width = 40, .height = 20})}));
        rt.frame();
        mrender::text::GlyphCache glyphs(fonts());
        auto hash = [&] {
            Hash h;
            const mrender::raster::Surface px = draw(rt, glyphs);
            for (int y = 0; y < px.height(); ++y) h.bytes(std::as_bytes(std::span(px.row(y), static_cast<std::size_t>(px.width()))));
            return h.hex();
        };
        const std::string plain = hash();
        const std::uint64_t tree = rt.semantic_revision();
        rt.point_out(rt.root(), "main/target");
        rt.frame();
        expect(hash() != plain && rt.pointed_out() == "main/target") << "outlined";
        expect(eq(rt.semantic_revision(), tree));
        rt.point_out(rt.root(), "");
        rt.frame();
        expect(eq(hash(), plain));
    };

    "history (S-12): undo and redo, barriers, scopes, the keyboard"_test = [] {
        Runtime rt(options());
        int changes = 0;
        rt.mount("main", column({}, {tally("a", [&](const Value&) { ++changes; }), box({.id = "panel"}, {tally("b")}).prop("undo_scope", Source{Value(true), {}, {}})}));
        rt.frame();
        const NodeId a = rt.find("main/a"), b = rt.find("main/panel/b"), panel = rt.find("main/panel");
        auto value = [&](NodeId n) { return rt.semantic_node(n).value.as_int(); };
        auto offers = [&](NodeId n, std::string_view what) {
            const auto acts = rt.actions(n);
            return std::ranges::find(acts, what, &spec::ActionDesc::name) != acts.end();
        };
        auto exit_of = [](const Envelope& e) { return e.exit_code().value_or(-1); };
        expect(!offers(rt.root(), "undo") && !offers(rt.root(), "redo")) << "nothing to undo yet";
        expect(eq(exit_of(rt.act(a, "increment")), 0));
        expect(eq(exit_of(rt.act(a, "increment")), 0));
        expect(eq(value(a), 2));
        expect(offers(rt.root(), "undo") && !offers(rt.root(), "redo"));
        expect(eq(rt.history(rt.root()).undo.size(), std::size_t{2}));
        expect(eq(rt.history(rt.root()).undo.back().label, std::string("increment on 'main/a'")));
        // Undo performs the inverse as an action: the component's event follows.
        const int before = changes;
        auto u = rt.undo(rt.root());
        expect(eq(exit_of(u), 0));
        expect(eq(value(a), 1));
        expect(changes == before + 1) << "the inverse is an action: its event is emitted";
        expect(offers(rt.root(), "redo"));
        expect(eq(exit_of(rt.act(rt.root(), "redo")), 0));
        expect(eq(value(a), 2));
        expect(eq(exit_of(rt.undo({})), 0));
        expect(eq(exit_of(rt.undo({})), 0));
        expect(eq(value(a), 0));
        auto empty = rt.undo({});
        expect(exit_of(empty) == 1 && empty.records().front().json().find("nothing to undo") != std::string::npos) << empty.ndjson();
        expect(eq(exit_of(rt.redo({})), 0));
        expect(eq(value(a), 1));
        // A new change: what was undone stays undone.
        expect(eq(exit_of(rt.act(a, "increment")), 0));
        expect(rt.history(rt.root()).redo.empty() && !offers(rt.root(), "redo"));
        // An action that gives no inverse is not in the history.
        const std::size_t kept = rt.history(rt.root()).undo.size();
        expect(eq(exit_of(rt.act(a, "nudge")), 0));
        expect(eq(rt.history(rt.root()).undo.size(), kept));
        // A scope keeps its own history; the window's is untouched.
        expect(rt.undo_scope(b) == panel && rt.undo_scope(a) == rt.root());
        expect(eq(exit_of(rt.act(b, "increment")), 0));
        expect(eq(rt.history(panel).undo.size(), std::size_t{1}));
        expect(eq(rt.history(rt.root()).undo.size(), kept));
        expect(offers(panel, "undo"));
        expect(eq(exit_of(rt.act(panel, "undo")), 0));
        expect(eq(value(b), 0));
        // The keyboard: Ctrl+Z undoes the window's (nothing focused), Ctrl+Shift+Z redoes.
        // (The inverse sets the value the increment replaced: the nudge after it is undone with it.)
        const auto at = value(a);
        rt.frame({std::nullopt, {key(Key::z, Modifier::ctrl)}});
        expect(eq(value(a), std::int64_t{1}));
        rt.frame({std::nullopt, {key(Key::z, Modifiers(Modifier::ctrl) | Modifier::shift)}});
        expect(eq(value(a), at));
        // … and goes, as any key with nothing focused, to what is mounted: the last with something to take back first.
        const NodeId over = rt.mount("over", tally("c").prop("undo_scope", Source{Value(true), {}, {}}));
        expect(eq(exit_of(rt.act(over, "increment")), 0) && eq(value(over), std::int64_t{1}));
        rt.frame({std::nullopt, {key(Key::z, Modifier::ctrl)}});
        expect(eq(value(over), std::int64_t{0}) && eq(value(a), at));
        rt.frame({std::nullopt, {key(Key::z, Modifier::ctrl)}});
        expect(eq(value(a), std::int64_t{1})) << "nothing left there: the window's";
        rt.frame({std::nullopt, {key(Key::z, Modifiers(Modifier::ctrl) | Modifier::shift)}});
        rt.unmount("over");
        // A chord that nothing around the focus takes goes to the other views; a key alone stays the focus's.
        std::string heard;
        const auto listens = [&heard](std::string name) {
            return row({.id = name, .on = {{"key_down", [&heard, name](const Value& e) { heard += std::format("{}:{} ", name, e.get("key") ? e.get("key")->as_string() : ""); }}}}, {});
        };
        const NodeId bar = rt.mount("bar", row({.id = "bar"}, {box({.id = "press", .width = 20, .height = 20, .on = {{"press", [](const Value&) {}}}})}));
        rt.mount("under", listens("under"));
        rt.focus(rt.find("bar/press"));
        rt.frame({std::nullopt, {key(Key::k, Modifier::ctrl)}});
        expect(heard.contains("under:")) << heard;
        heard.clear();
        rt.frame({std::nullopt, {key(Key::k)}});
        expect(heard.empty()) << heard;
        rt.frame({std::nullopt, {key(Key::escape)}});
        expect(heard.contains("under:Escape")) << "nor Escape, which types nothing: " << heard;
        rt.focus({});
        rt.unmount("under"), rt.unmount("bar");
        (void)bar;
        // An irreversible action is a barrier: undo across it is refused and changes nothing.
        Invocation yes;
        yes.answer = "yes";
        expect(eq(exit_of(rt.act(a, "wipe", yes)), 0));
        expect(rt.history(rt.root()).undo.back().barrier && !offers(rt.root(), "undo"));
        auto refused = rt.undo({});
        expect(exit_of(refused) == 1 && refused.ndjson().find("cannot be taken back") != std::string::npos) << refused.ndjson();
        expect(eq(value(a), 0));
        // After it, new steps undo again, down to the barrier.
        expect(eq(exit_of(rt.act(a, "increment")), 0));
        expect(eq(exit_of(rt.undo({})), 0));
        expect(eq(exit_of(rt.undo({})), 1));
        rt.clear_history(rt.root());
        expect(rt.history(rt.root()).undo.empty());
        // What was done in a slot goes with it.
        expect(eq(exit_of(rt.act(a, "increment")), 0));
        rt.unmount("main");
        expect(rt.history(rt.root()).undo.empty() && !offers(rt.root(), "undo")) << "unmounted, forgotten";
        const auto j = rt.action_journal();
        expect(std::ranges::count(j, std::string("undo"), &ActionEntry::action) >= 4) << "undo is journaled as an action";
    };

    "history (S-12): toolbar callbacks preserve redo and keep the delegated scope"_test = [] {
        Runtime rt(options());
        int extra = 0;
        rt.mount("main", column({}, {
            box({.id = "panel"}, {tally("count")}).prop("undo_scope", Source(Value(true))),
            box({.id = "undo", .label = "Undo", .on = {{"press", [&](const Value&) { (void)rt.undo(rt.find("main/panel")); }}}}),
            box({.id = "redo", .label = "Redo", .on = {{"press", [&](const Value&) { (void)rt.redo(rt.find("main/panel")); }}}}),
            box({.id = "new_edit", .label = "Undo then edit", .on = {{"press", [&](const Value&) {
                (void)rt.undo(rt.find("main/panel")); ++extra;
                rt.taken_back_by([&] { --extra; }, [&] { ++extra; });
            }}}})})); rt.frame();
        const auto panel = rt.find("main/panel"), count = rt.find("main/panel/count");
        auto perform = [&](std::string_view id) { expect(eq(rt.act(rt.find(id), "activate").exit_code().value_or(-1), std::int64_t{0})); };
        expect(eq(rt.act(count, "increment").exit_code().value_or(-1), std::int64_t{0}));
        expect(eq(rt.act(count, "increment").exit_code().value_or(-1), std::int64_t{0}));
        perform("main/undo"); expect(eq(rt.semantic_node(count).value.as_int(), std::int64_t{1}));
        expect(eq(rt.history(panel).redo.size(), std::size_t{1})); expect(rt.history(rt.root()).undo.empty());
        perform("main/redo"); expect(eq(rt.semantic_node(count).value.as_int(), std::int64_t{2}));
        expect(eq(rt.history(panel).undo.size(), std::size_t{2})); expect(rt.history(rt.root()).undo.empty());
        perform("main/new_edit"); expect(eq(extra, 1));
        expect(eq(rt.history(rt.root()).undo.size(), std::size_t{1}));
        expect(eq(rt.undo({}).exit_code().value_or(-1), std::int64_t{0})); expect(eq(extra, 0));
    };

    "history (S-12): an action whose handler says how the program takes it back (taken_back_by)"_test = [] {
        Runtime rt(options());
        bool shipped = false;
        int verb_runs = 0;
        rt.mount("main", column({}, {box({.id = "ship", .width = 40, .height = 20, .label = "Ship",
                                           .on = {{"press", [&](const Value&) {
                                               shipped = true;
                                               rt.taken_back_by([&] { shipped = false; }, [&] { shipped = true; });
                                           }}}}),
                                      box({.id = "plain", .width = 40, .height = 20, .label = "Plain", .on = {{"press", [](const Value&) {}}}})}));
        (void)rt.verbs().add({"count.add", "Adds one", Effect::reversible, "", {}}, [&](const Value&) -> VerbResult {
            ++verb_runs;
            rt.taken_back_by([&] { --verb_runs; }, [&] { ++verb_runs; });
            return Value{};
        });
        rt.frame();
        auto exit_of = [](const Envelope& e) { return e.exit_code().value_or(-1); };
        expect(eq(exit_of(rt.act(rt.find("main/ship"), "activate")), 0));
        expect(shipped && rt.history(rt.root()).undo.size() == 1) << "in the history";
        expect(eq(exit_of(rt.act(rt.find("main/plain"), "activate")), 0));
        expect(eq(rt.history(rt.root()).undo.size(), std::size_t{1}));  // no inverse given: not in it
        expect(eq(exit_of(rt.undo({})), 0));
        expect(!shipped) << "undone by the program's own inverse";
        expect(eq(exit_of(rt.redo({})), 0));
        expect(shipped) << "redone";
        expect(eq(exit_of(rt.undo({})), 0));
        expect(!shipped);
        // A verb's function says how too.
        expect(eq(exit_of(rt.invoke("count.add")), 0));
        expect(eq(verb_runs, 1));
        expect(eq(exit_of(rt.undo({})), 0));
        expect(eq(verb_runs, 0));
        expect(eq(exit_of(rt.redo({})), 0));
        expect(eq(verb_runs, 1));
        // Outside an action: nothing kept.
        rt.taken_back_by([&] { shipped = true; }, {});
        expect(eq(exit_of(rt.undo({})), 0));
        expect(eq(verb_runs, 0));
        expect(eq(exit_of(rt.undo({})), 1));
        expect(!shipped);
    };

    "transactions (S-13): one step of history, all or nothing; dry runs leave no trace"_test = [] {
        Runtime rt(options());
        int changes = 0;
        rt.mount("main", column({}, {tally("a", [&](const Value&) { ++changes; }), tally("b")}));
        rt.frame();
        const NodeId a = rt.find("main/a"), b = rt.find("main/b");
        auto value = [&](NodeId n) { return rt.semantic_node(n).value.as_int(); };
        auto exit_of = [](const Envelope& e) { return e.exit_code().value_or(-1); };
        // Committed: one step, undone as one.
        rt.begin_transaction("both up");
        expect(rt.in_transaction());
        expect(eq(exit_of(rt.act(a, "increment")), 0));
        expect(eq(exit_of(rt.act(b, "increment")), 0));
        expect(eq(exit_of(rt.undo({})), 1));  // not inside a transaction
        auto c = rt.commit_transaction();
        expect(exit_of(c) == 0 && c.data_value()->get("undoable")->as_bool()) << c.ndjson();
        expect(eq(rt.history(rt.root()).undo.size(), std::size_t{1}));
        expect(eq(rt.history(rt.root()).undo.back().label, std::string("both up")));
        expect(eq(rt.history(rt.root()).undo.back().steps, std::size_t{2}));
        expect(eq(exit_of(rt.undo({})), 0));
        expect(value(a) == 0 && value(b) == 0) << "undone together";
        expect(eq(exit_of(rt.redo({})), 0));
        expect(value(a) == 1 && value(b) == 1) << "redone together";
        // Rolled back: the steps done are taken back, last first.
        rt.begin_transaction("half");
        expect(eq(exit_of(rt.act(a, "increment")), 0));
        expect(eq(exit_of(rt.act(b, "increment")), 0));
        expect(eq(exit_of(rt.act(b, "set_value", {Value{}.set("value", "many")})), 1));
        auto r = rt.rollback_transaction();
        expect(exit_of(r) == 0 && r.data_value()->get("rolled_back")->as_int() == 2) << r.ndjson();
        expect(value(a) == 1 && value(b) == 1 && !rt.in_transaction());
        expect(eq(rt.history(rt.root()).undo.size(), std::size_t{1}));
        expect(eq(rt.action_journal().back().action, std::string("rollback")));
        // An irreversible action is refused inside one, before it runs.
        rt.begin_transaction("wipe");
        Invocation yes;
        yes.answer = "yes";
        auto w = rt.act(a, "wipe", yes);
        expect(exit_of(w) == 1 && w.ndjson().find("S-13") != std::string::npos && value(a) == 1) << w.ndjson();
        (void)rt.rollback_transaction();
        // Nested: the outermost decides.
        rt.begin_transaction("outer");
        rt.begin_transaction("inner");
        expect(eq(exit_of(rt.act(a, "increment")), 0));
        expect(rt.commit_transaction().data_value()->get("nested")->as_bool() && rt.in_transaction());
        expect(eq(exit_of(rt.commit_transaction()), 0));
        expect(eq(rt.history(rt.root()).undo.back().label, std::string("outer")));

        // A dry run: the outcome, the value before and after, and no trace.
        const std::size_t journal = rt.action_journal().size(), undo = rt.history(rt.root()).undo.size();
        const std::uint64_t revision = rt.semantic_revision();
        const int events = changes;
        Invocation dry;
        dry.dry_run = true;
        auto d = rt.act(a, "increment", dry);
        const Value* v = d.data_value();
        expect(exit_of(d) == 0 && v && v->get("dry_run")->as_bool() && v->get("outcome")->as_string() == "run") << d.ndjson();
        expect(v->get("effect")->as_string() == "reversible" && v->get("undoable")->as_bool()) << d.ndjson();
        expect(v->get("value")->get("before")->as_int() == 2 && v->get("value")->get("after")->as_int() == 3) << d.ndjson();
        auto wipe = rt.act(a, "wipe", dry);
        expect(wipe.data_value()->get("outcome")->as_string() == "needs-answer" && wipe.data_value()->get("answer")->as_string() == "yes" &&
                  !wipe.data_value()->get("undoable")->as_bool()) << wipe.ndjson();
        auto bad = rt.act(a, "set_value", {Value{}.set("value", "many"), {}, {"person", "user", {}}, false, true});
        expect(bad.data_value()->get("outcome")->as_string() == "refused") << bad.ndjson();
        auto missing = rt.act(a, "fly", dry);
        expect(exit_of(missing) == 0 && missing.data_value()->get("outcome")->as_string() == "fails") << missing.ndjson();
        auto u = rt.act(rt.root(), "undo", dry);
        expect(u.data_value()->get("outcome")->as_string() == "run" && u.data_value()->get("undo")->as_string() == "outer") << u.ndjson();
        expect(value(a) == 2 && changes == events) << "nothing changed, no event";
        expect(rt.action_journal().size() == journal && rt.history(rt.root()).undo.size() == undo) << "no journal entry, no history";
        expect(rt.semantic_revision() == revision) << "the tree did not move";
    };

    "the route: set by the application, a revision only when it changes; a node's `selected` stated"_test = [] {
        Runtime rt(RuntimeOptions{.size = {200, 100}});
        expect(rt.route().empty() && rt.route_revision() == 0) << "none at first";
        rt.set_route("zh/features");
        rt.set_route("zh/features");
        expect(rt.route() == "zh/features" && rt.route_revision() == 1) << "one change, one revision";
        rt.set_route("");
        expect(eq(rt.route_revision(), std::uint64_t{2}));
        Element here = box({.id = "here", .width = 10, .height = 10});
        here.prop("selected", Source(Value(true)));
        rt.mount("main", column({}, {std::move(here), box({.id = "there", .width = 10, .height = 10})}));
        rt.frame({});
        expect(rt.semantic_node(rt.find("main/here")).states.has(spec::State::selected) && !rt.semantic_node(rt.find("main/there")).states.has(spec::State::selected)) << "the current one says so";
    };
}};
