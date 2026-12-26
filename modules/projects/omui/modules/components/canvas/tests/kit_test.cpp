// canvas-kit (canvas-markdown §1.1–1.3): each behaviour does what a person
// does with a mouse and what an agent does through the node's actions —
// the same thing — and tells the canvas's listeners when it is done;
// declarative behaviours load from TOML, run, and refuse a misspelt file
// with the line of each problem.
import std;

import omui.ui.canvas.kit;
import omui.host.headless;
import mrender.vector;
import mlibs.hash;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace omui;

namespace {

// The canvas fills an 800 × 600 window with the camera at the origin, zoom
// 1: world (x, y) is on screen at (400 + x, 300 + y).
constexpr Point screen(double x, double y) { return {static_cast<float>(400 + x), static_cast<float>(300 + y)}; }

PointerEvent press(Point at, Modifiers mods = {}, std::uint8_t clicks = 1) {
    return {.kind = PointerKind::down, .position = at, .button = MouseButton::left, .buttons = 1, .mods = mods, .clicks = clicks};
}
PointerEvent drag_to(Point at, Modifiers mods = {}) { return {.kind = PointerKind::move, .position = at, .buttons = 1, .mods = mods}; }
PointerEvent release(Point at, Modifiers mods = {}) { return {.kind = PointerKind::up, .position = at, .button = MouseButton::left, .mods = mods}; }

void drag(Headless& h, Point from, Point to, Modifiers mods = {}) {
    h.step({press(from, mods)});
    // In steps, as a hand moves.
    for (int i = 1; i <= 4; ++i)
        h.step({drag_to({from.x + (to.x - from.x) * static_cast<float>(i) / 4, from.y + (to.y - from.y) * static_cast<float>(i) / 4}, mods)});
    h.step({release(to, mods)});
}

void click(Headless& h, Point at, Modifiers mods = {}) {
    h.step({press(at, mods)});
    h.step({release(at, mods)});
}

std::int64_t act(Headless& h, std::string_view id, std::string_view action, Value args = {}, std::string answer = {}) {
    Invocation call;
    call.args = std::move(args);
    call.actor = {"agent", "test", {}};
    call.answer = std::move(answer);
    auto e = h.tree().act(id, action, call);
    h.step();
    return e.exit_code().value_or(-1);
}

std::vector<std::string> action_names(Headless& h, std::string_view id) {
    std::vector<std::string> out;
    if (auto n = h.tree().node(id))
        for (const auto& a : n->actions) out.push_back(a.name);
    return out;
}

bool has(const std::vector<std::string>& v, std::string_view x) { return std::ranges::find(v, x) != v.end(); }

world::Scene& board(std::string_view name) {
    auto& s = world::scene(name);
    s.clear();
    s.add({.kind = "box", .x = 0, .y = 0, .width = 100, .height = 80, .key = "a", .fill = Color::hex(0x16a34a)});
    s.add({.kind = "box", .x = 200, .y = 0, .width = 100, .height = 80, .key = "b", .fill = Color::hex(0x2563eb)});
    s.add({.kind = "box", .x = -250, .y = 150, .width = 60, .height = 60, .key = "c", .fill = Color::hex(0xdc2626)});
    return s;
}

struct Fixture {
    std::vector<std::string>                 selection;
    std::vector<std::pair<std::string, int>> events;
    Headless                                 h{{.size = {800, 600}}};

    Fixture(std::string_view scene, std::vector<std::string> behaviors) {
        h.mount("main", column({.width = 800, .height = 600},
                               {canvas({.id = "board",
                                        .behaviors = std::move(behaviors),
                                        .scene = std::string(scene),
                                        .on_connected = [this](std::string, std::string, std::string) { events.emplace_back("connected", 1); },
                                        .on_deleted = [this](std::vector<std::string> keys) { events.emplace_back("deleted", static_cast<int>(keys.size())); },
                                        .on_disconnected = [this](std::string, std::string, std::string) { events.emplace_back("disconnected", 1); },
                                        .on_moved = [this](double, double, std::vector<std::string> keys) { events.emplace_back("moved", static_cast<int>(keys.size())); },
                                        .on_resized = [this](double, std::string, double, double, double) { events.emplace_back("resized", 1); },
                                        .on_selection_changed = [this](std::vector<std::string> keys) { selection = std::move(keys); },
                                        .width = 800,
                                        .height = 600})}));
        h.settle();
    }
    bool saw(std::string_view what) const { return std::ranges::find(events, what, &std::pair<std::string, int>::first) != events.end(); }
};


// group-drag.behavior.xdef.ts, as it evaluates to.
constexpr std::string_view group_drag = R"json({"$format": "behavior@1", "behavior": {"group-drag": {
  "on": "canvas",
  "initial": "idle",
  "priority": 45,
  "doc": "Drags a group by its label.",
  "states": {
    "idle": {"on": {
      "pointer_down": {"when": "hit != null && hit.kind == 'label'", "to": "dragging", "do": ["capture()", "select(hit.node)", "set('moves', 0)"]},
      "key": [{"when": "key == 'G' && mods.mod", "do": ["commit('group.requested', {'keys': selection})"]}]
    }},
    "dragging": {
      "entry": ["raise(hit.node)"],
      "exit": "commit('group.left', {'moves': vars.moves})",
      "on": {
        "pointer_move": {"do": ["move(hit.node, delta.world)", "set('moves', vars.moves + 1)"]},
        "pointer_up": {"to": "idle", "do": ["commit('group.moved', {'key': hit.node, 'dx': travel.world.x, 'dy': travel.world.y})"]},
        "pointer_cancel": {"to": "idle"}
      }
    }
  },
  "actions": {
    "nudge": {"doc": "Moves the group by a little.", "when": "node.kind == 'label'", "args": {"dx": "f64", "dy": "f64"}, "do": ["move(node.key, {'x': args.dx, 'y': args.dy})"]},
    "dissolve": {"effect": "irreversible", "answer": "yes", "when": "node.kind == 'label'", "do": ["remove(node.key)"]}
  }
}}})json";

// Every mistake on its line, and a hint.
constexpr std::string_view misspelt = R"json({"$format": "behavior@1", "behavior": {"bad": {
  "on": "canvas",
  "initial": "idel",
  "prority": 3,
  "states": {"idle": {"on": {
    "pointer_dwn": {"do": ["capture()"]},
    "pointer_down": {"when": "hti.kind == 'x'", "to": "draging", "do": ["mvoe(hit.node, delta.world)", "capture(1)"]},
    "tap": {"do": ["capture()", "select(hit.node"]}
  }}, "dragging": {}},
  "actions": {"zap": {"effect": "irreversible", "do": ["remove(node.key)"]}}
}}})json";

bool mentions(const world::BehaviorProblems& ps, int line, std::string_view text) {
    return std::ranges::any_of(ps, [&](const mlibs::json::Problem& p) { return p.line == static_cast<std::size_t>(line) && (p.message + " " + p.hint).contains(text); });
}

// A deterministic generator (the same fuzz everywhere).
struct Rng {
    std::uint64_t s = 0x2545f4914f6cdd1dull;
    std::uint64_t next() {
        s ^= s << 13, s ^= s >> 7, s ^= s << 17;
        return s;
    }
    float unit() { return static_cast<float>(next() >> 40) / static_cast<float>(1ull << 24); }
    template <class T>
    const T& pick(std::span<const T> v) { return v[next() % v.size()]; }
};

// What a run left: every node's rectangle and the edges, as text.
std::string state_of(const world::Scene& sc, const std::vector<std::string>& selection) {
    std::string out;
    sc.each([&](world::NodeRef n) {
        const auto r = sc.rect(n);
        out += std::format("{} {} {} {} {};", sc.key(n), r.x, r.y, r.width, r.height);
    });
    for (const auto& e : sc.edges()) out += std::format("{}>{};", e.from, e.to);
    for (const auto& k : selection) out += "*" + k;
    return out;
}

// A behaviour's conformance (D-65: every plugin kind has a CTS): under
// seeded random input — presses, drags, clicks with every modifier, keys,
// the wheel — nothing fails, the result is the same every run, what it
// states passes spec §3.2's checks and every action it offers can be called
// with arguments of its declared types; and when the canvas lets it go, the
// images it made go with it.
std::vector<std::string> conformance(std::string_view behavior) {
    std::vector<std::string> problems;
    std::array<std::string, 2> runs;
    for (int run = 0; run < 2; ++run) {
        auto& sc = board("cts");
        sc.add({.kind = "label", .x = -300, .y = -200, .width = 120, .height = 30, .key = "g1"});
        std::vector<std::string> selection;
        auto names = signal(std::vector<std::string>{std::string(behavior)});
        Headless h({.size = {800, 600}});
        h.mount("main", column({.width = 800, .height = 600},
                               {canvas({.id = "board",
                                        .behaviors = names,
                                        .scene = "cts",
                                        .on_selection_changed = [&](std::vector<std::string> k) { selection = std::move(k); },
                                        .width = 800,
                                        .height = 600})}));
        h.settle();
        const std::size_t images = h.runtime().images().size();
        Rng rng;
        constexpr std::array<Modifier, 5> mods{Modifier::none, Modifier::shift, Modifier::alt, Modifier::ctrl, Modifier::meta};
        constexpr std::array<Key, 6> keys{Key::escape, Key::delete_, Key::backspace, Key::a, Key::g, Key::left};
        for (int i = 0; i < 120; ++i) {
            const Point a{rng.unit() * 800, rng.unit() * 600}, b{rng.unit() * 800, rng.unit() * 600};
            const Modifiers m = rng.pick(std::span<const Modifier>(mods));
            switch (rng.next() % 5) {
                case 0: click(h, a, m); break;
                case 1:
                case 2: drag(h, a, b, m); break;
                case 3: h.key(rng.pick(std::span<const Key>(keys)), m); h.step(); break;
                default: h.scroll(a, {0, rng.unit() * 60 - 30}, false); h.step(); break;
            }
            // Something taken is released by the end of a gesture: a cancel mid-drag too.
            if (i % 17 == 0) {
                h.step({press(a, m)});
                h.step({drag_to(b, m)});
                h.step({PointerEvent{.kind = PointerKind::cancel, .position = b}});
            }
        }
        h.settle();
        // What it states.
        std::size_t called = 0;
        std::vector<std::string> ids;
        // Every node, wherever the fuzz left the camera (a node off screen is a query away).
        sc.each([&](world::NodeRef n) { ids.push_back(std::format("main/board/{}", sc.key(n))); });
        for (const std::string& id : ids) {
            const auto n = h.tree().node(id);
            if (!n) {
                problems.push_back(std::format("{}: {} is not in the semantic tree", behavior, id));
                continue;
            }
            for (const auto& v : spec::check(*n)) problems.push_back(std::format("{}: {} {}", behavior, v.clause, v.message));
            for (const auto& a : n->actions) {
                if (a.name == "focus") continue;
                Value args;
                for (const auto& [name, type] : a.args) {
                    if (type == "string") args.set(name, Value(id.ends_with("/a") ? "b" : "a"));
                    else if (type == "bool") args.set(name, Value(true));
                    else args.set(name, Value(40.0));
                }
                Invocation call;
                call.args = args;
                call.actor = {"agent", "cts", {}};
                call.answer = a.answer;
                const auto e = h.tree().act(id, a.name, call);
                h.step();
                if (!e.exit_code()) problems.push_back(std::format("{}: {} on {} answered nothing", behavior, a.name, id));
                ++called;
            }
        }
        runs[static_cast<std::size_t>(run)] = state_of(sc, selection);
        if (run == 0) std::println("    {}: {} nodes left, {} stated, {} actions called", behavior, sc.size(), ids.size(), called);
        // Let go: its images go.
        names.set({});
        h.settle();
        if (h.runtime().images().size() > images) problems.push_back(std::format("{}: {} images left after it was let go", behavior, h.runtime().images().size() - images));
    }
    if (runs[0] != runs[1]) problems.push_back(std::format("{}: two runs of the same input differ", behavior));
    return problems;
}

}  // namespace

UTest cases{"ui.canvas.kit", [] {
    register_canvas_component();
    register_canvas_kit();

    "select: a click chooses, ⇧ adds and takes out, the background clears, a ⇧-drag draws a marquee, Esc and Ctrl-A"_test = [] {
        board("select");
        Fixture f("select", {"select"});
        auto& h = f.h;
        click(h, screen(50, 40));
        expect(eq(f.selection, std::vector<std::string>{"a"}));
        click(h, screen(250, 40), Modifier::shift);
        expect(eq(f.selection, (std::vector<std::string>{"a", "b"})));
        click(h, screen(50, 40), Modifier::shift);
        expect(eq(f.selection, std::vector<std::string>{"b"}));
        click(h, screen(300, 200));
        expect(f.selection.empty()) << "a click on the background clears";
        // ⇧-drag from the background over a and c (not b).
        drag(h, screen(-300, -50), screen(20, 200), Modifier::shift);
        expect(eq(f.selection, (std::vector<std::string>{"a", "c"})));
        h.key(Key::escape);
        h.step();
        expect(f.selection.empty()) << "Esc clears";
        h.key(Key::a, Modifier::ctrl);
        h.step();
        expect(eq(f.selection.size(), std::size_t{3}));
        // Agents: select adds, deselect takes out.
        h.key(Key::escape);
        h.step();
        expect(has(action_names(h, "main/board/b"), "select")) << "an unchosen node offers select";
        expect(eq(act(h, "main/board/b", "select"), std::int64_t{0}));
        expect(eq(act(h, "main/board/c", "select"), std::int64_t{0}));
        expect(eq(f.selection, (std::vector<std::string>{"b", "c"})));
        expect(has(action_names(h, "main/board/b"), "deselect")) << "a chosen node offers deselect";
        expect(eq(act(h, "main/board/b", "deselect"), std::int64_t{0}));
        expect(eq(f.selection, std::vector<std::string>{"c"}));
        const auto c = h.tree().node("main/board/c");
        expect(c && c->states.has(State::selected)) << "the semantic tree states it";
        // A plain drag on the background pans: the selection stays.
        drag(h, screen(300, 200), screen(250, 200));
        expect(eq(f.selection, std::vector<std::string>{"c"}));
    };

    "select:marquee: a plain drag on the background draws the marquee"_test = [] {
        board("marquee");
        Fixture f("marquee", {"select:marquee"});
        drag(f.h, screen(-10, -10), screen(120, 100));
        expect(eq(f.selection, std::vector<std::string>{"a"}));
    };

    "drag: moves the node and the selection with it, Esc puts them back, move_to for agents"_test = [] {
        auto& sc = board("drag");
        Fixture f("drag", {"select", "drag"});
        auto& h = f.h;
        drag(h, screen(50, 40), screen(80, 60));
        expect(eq(f.selection, std::vector<std::string>{"a"}));
        expect(eq(sc.rect(*sc.find("a")).x, 30.0));
        expect(eq(sc.rect(*sc.find("a")).y, 20.0));
        expect(f.saw("moved")) << "moved is told";
        // Two chosen: dragging one moves both.
        click(h, screen(250, 40), Modifier::shift);
        expect(eq(f.selection.size(), std::size_t{2}));
        drag(h, screen(250, 40), screen(250, 140));
        expect(eq(sc.rect(*sc.find("a")).y, 120.0));
        expect(eq(sc.rect(*sc.find("b")).y, 100.0));
        // A click on one of them: that one alone.
        click(h, screen(250, 140));
        expect(eq(f.selection, std::vector<std::string>{"b"}));
        // Esc mid-drag: back where it was, nothing told.
        const std::size_t told = f.events.size();
        h.step({press(screen(250, 140))});
        h.step({drag_to(screen(320, 200))});
        expect(eq(sc.rect(*sc.find("b")).x, 270.0));
        h.key(Key::escape);
        h.step({release(screen(320, 200))});
        expect(eq(sc.rect(*sc.find("b")).x, 200.0));
        expect(eq(sc.rect(*sc.find("b")).y, 100.0));
        expect(eq(f.events.size(), told));
        // A press that does not travel moves nothing.
        click(h, screen(-220, 180));
        expect(eq(sc.rect(*sc.find("c")).x, -250.0));
        // Agents.
        expect(has(action_names(h, "main/board/c"), "move_to")) << "drag gives nodes move_to";
        expect(eq(act(h, "main/board/c", "move_to", Value{}.set("x", Value(5.0)).set("y", Value(6.0))), std::int64_t{0}));
        expect(eq(sc.rect(*sc.find("c")).x, 5.0));
        expect(act(h, "main/board/c", "move_to", Value{}.set("x", Value(5.0))) != 0) << "move_to without y is refused";
    };

    "drag: a kind with a title bar is dragged by it; its body is not"_test = [] {
        auto& sc = world::scene("title");
        sc.clear();
        sc.kind("window", {.title_bar = 20});
        sc.add({.kind = "window", .x = 0, .y = 0, .width = 200, .height = 150, .key = "w", .fill = Color::hex(0xe2e8f0)});
        Fixture f("title", {"drag"});
        drag(f.h, screen(100, 80), screen(150, 80));  // the body: pans the camera
        expect(eq(sc.rect(*sc.find("w")).x, 0.0));
        f.h.settle();
        // Wherever the pan (and its glide) left it, its bar drags it.
        const auto w = f.h.tree().node("main/board/w");
        expect(w && w->bounds) << "the window is on screen";
        const auto b = *w->bounds;
        drag(f.h, {b.x + 100, b.y + 10}, {b.x + 100, b.y + 70});
        expect(eq(sc.rect(*sc.find("w")).y, 60.0));
    };

    "snap: edges and centres meet the neighbours' within 6 px, with guides; snap:20 meets a grid"_test = [] {
        auto& sc = board("snap");
        Fixture f("snap", {"drag", "snap"});
        auto& h = f.h;
        // a's top 4 px below b's, mid-drag: it meets it, and a guide (red)
        // runs along the line between them.
        h.step({press(screen(50, 40))});
        h.step({drag_to(screen(52, 42))});
        h.step({drag_to(screen(54, 44))});
        expect(eq(sc.rect(*sc.find("a")).y, 0.0));
        expect(eq(sc.rect(*sc.find("a")).x, 4.0));
        const auto guide = h.pixels().at(550, 300);
        expect(guide.r > 200 && guide.g < 80) << std::format("a guide between a and b: {} {} {}", guide.r, guide.g, guide.b);
        h.step({release(screen(54, 44))});
        const auto after = h.pixels().at(550, 300);
        expect(after.g > 200) << "no guide once it is dropped";
        // Its right edge 0 px from b's left: meets it; the y meets nothing.
        drag(h, screen(54, 40), screen(150, 70));
        expect(eq(sc.rect(*sc.find("a")).x, 100.0));
        expect(eq(sc.rect(*sc.find("a")).y, 30.0));
        // snap:20 — the grid's lines too.
        auto& g = board("grid-snap");
        Fixture f2("grid-snap", {"drag", "snap:20"});
        drag(f2.h, screen(50, 40), screen(50 + 36, 40 + 43));  // a would land at (36, 43): the grid's (40, 40)
        expect(eq(g.rect(*g.find("a")).x, 40.0));
        expect(eq(g.rect(*g.find("a")).y, 40.0));
    };

    "resize: handles on the one chosen node, ⇧ keeps proportions, never below 8 px; resize for agents"_test = [] {
        auto& sc = board("resize");
        Fixture f("resize", {"select", "drag", "resize"});
        auto& h = f.h;
        click(h, screen(50, 40));
        // The bottom-right handle at (100, 80).
        drag(h, screen(100, 80), screen(160, 100));
        auto r = sc.rect(*sc.find("a"));
        expect(eq(r.width, 160.0));
        expect(eq(r.height, 100.0));
        expect(f.saw("resized")) << "resized is told";
        // The left side, past the right: stops 8 px short.
        drag(h, screen(0, 50), screen(400, 50));
        r = sc.rect(*sc.find("a"));
        expect(eq(r.width, 8.0));
        expect(eq(r.right(), 160.0));
        // ⇧ on a corner: 2:1 kept.
        expect(eq(act(h, "main/board/a", "resize", Value{}.set("width", Value(100.0)).set("height", Value(50.0))), std::int64_t{0}));
        r = sc.rect(*sc.find("a"));
        drag(h, screen(r.right(), r.bottom()), screen(r.right() + 100, r.bottom() + 10), Modifier::shift);
        r = sc.rect(*sc.find("a"));
        expect(eq(r.width, 200.0));
        expect(eq(r.height, 100.0));
        expect(act(h, "main/board/a", "resize", Value{}.set("width", Value(-1.0)).set("height", Value(10.0))) != 0) << "a size below 0 is refused";
    };

    "connect: ⌥-drag from a node to another; connect and disconnect for agents"_test = [] {
        auto& sc = board("connect");
        Fixture f("connect", {"drag", "connect"});
        auto& h = f.h;
        drag(h, screen(50, 40), screen(250, 40), Modifier::alt);
        expect(eq(sc.edges().size(), std::size_t{1}));
        expect(eq(sc.edges()[0].from, std::string("a")));
        expect(eq(sc.edges()[0].to, std::string("b")));
        expect(eq(sc.rect(*sc.find("a")).x, 0.0));  // ⌥ connects, it does not move
        // Dropped on the background: nothing.
        drag(h, screen(50, 40), screen(50, 250), Modifier::alt);
        expect(eq(sc.edges().size(), std::size_t{1}));
        expect(eq(act(h, "main/board/c", "connect", Value{}.set("to", Value("a"))), std::int64_t{0}));
        expect(eq(sc.edges_of("a").size(), std::size_t{2}));
        expect(act(h, "main/board/c", "connect", Value{}.set("to", Value("nobody"))) != 0) << "an unknown node is refused";
        expect(has(action_names(h, "main/board/c"), "disconnect")) << "a connected node offers disconnect";
        expect(eq(act(h, "main/board/a", "disconnect", Value{}.set("to", Value("c"))), std::int64_t{0}));
        expect(eq(sc.edges_of("a").size(), std::size_t{1}));
        expect(f.saw("connected") && f.saw("disconnected")) << "both told";
    };

    "delete: Delete removes the selection; the action is irreversible and needs its answer"_test = [] {
        auto& sc = board("delete");
        Fixture f("delete", {"select", "delete"});
        auto& h = f.h;
        click(h, screen(50, 40));
        click(h, screen(250, 40), Modifier::shift);
        h.key(Key::delete_);
        h.step();
        expect(eq(sc.size(), std::size_t{1}));
        expect(f.selection.empty()) << "the deleted are no longer chosen";
        expect(f.saw("deleted")) << "deleted is told";
        expect(act(h, "main/board/c", "delete") != 0) << "without its answer, refused";
        expect(eq(sc.size(), std::size_t{1}));
        expect(eq(act(h, "main/board/c", "delete", {}, "yes"), std::int64_t{0}));
        expect(eq(sc.size(), std::size_t{0}));
    };

    "grid and minimap: a cell of 16–32 px at any zoom, every second line stronger; the minimap moves the view"_test = [] {
        world::scene("grid").clear();
        for (double z : {0.0123, 0.37, 1.0, 5.5, 140.0}) {
            Headless h({.size = {800, 600}});
            h.mount("main", column({.width = 800, .height = 600},
                                   {canvas({.id = "board", .behaviors = std::vector<std::string>{"grid"}, .max_zoom = 1e4, .min_zoom = 1e-4, .scene = "grid", .zoom = z, .width = 800, .height = 600})}));
            h.settle();
            // The lines along a row (one between the horizontal lines): a cell
            // apart, or two while the finer ones are still too faint to see.
            const mrender::raster::Surface& px = h.pixels();
            std::vector<int> lines;
            for (int row = 10; row < 60; ++row) {
                std::vector<int> found;
                for (int x = 0; x < 800; ++x)
                    if (px.at(x, row).r < 246) found.push_back(x);
                if (lines.empty() || found.size() < lines.size()) lines = std::move(found);
            }
            expect(lines.size() >= 24) << std::format("zoom {}: {} lines", z, lines.size());
            if (lines.size() >= 2) {
                const double spacing = static_cast<double>(lines.back() - lines.front()) / static_cast<double>(lines.size() - 1);
                expect(spacing >= 15.5 && spacing <= 33) << std::format("zoom {}: lines {} px apart", z, spacing);
            }
        }
        board("mini");
        auto x = signal(0.0), y = signal(0.0);
        Headless h({.size = {800, 600}});
        h.mount("main", column({.width = 800, .height = 600},
                               {canvas({.id = "board", .behaviors = std::vector<std::string>{"minimap"}, .scene = "mini", .x = x, .y = y, .width = 800, .height = 600})}));
        h.settle();
        // The minimap: the bottom-right 200 × 136, 12 px in. Its centre is the
        // view's (the scene is inside the view); its top-left is up and left.
        const Point inside{800 - 12 - 180, 600 - 12 - 116};
        expect(h.pixels().at(static_cast<int>(inside.x), static_cast<int>(inside.y)).r >= 240) << "the panel is drawn";
        // a (green, 100 × 80 at the origin) in it: the view's 800 × 600 fit into 188 × 124.
        const auto green = h.pixels().at(698, 528);
        expect(green.g > green.r + 40 && green.g > green.b + 40) << std::format("a is green in the minimap: {} {} {}", green.r, green.g, green.b);
        h.step({press(inside)});
        h.step({release(inside)});
        expect(x.get() < -100 && y.get() < -100) << std::format("the view moved up and left: {}, {}", x.get(), y.get());
        // In another corner, at the margins it is given: a 110, 76 into the panel as before.
        Headless h2({.size = {800, 600}});
        h2.mount("main", column({.width = 800, .height = 600},
                                {canvas({.id = "board", .behaviors = std::vector<std::string>{"minimap:top-left 40 30"}, .scene = "mini", .width = 800, .height = 600})}));
        h2.settle();
        const auto moved = h2.pixels().at(150, 106);
        expect(moved.g > moved.r + 40 && moved.g > moved.b + 40) << std::format("a is green in the top-left minimap, 40 and 30 in: {} {} {}", moved.r, moved.g, moved.b);
    };

    "declarative: a statechart from TOML drags a group by its label, commits, and adds its actions"_test = [] {
        const auto loaded = world::load_behaviors(group_drag, "group-drag.behavior.xdef.json");
        expect(loaded.has_value()) << (loaded ? std::string{} : loaded.error().front().text());
        expect(eq(loaded.value_or(std::vector<std::string>{}), std::vector<std::string>{"group-drag"}));
        expect(has(world::behaviors(), "group-drag")) << "registered by name";
        expect(eq(world::behavior_operations().size(), std::size_t{17}));
        auto& sc = board("group");
        sc.add({.kind = "label", .x = -300, .y = -200, .width = 120, .height = 30, .key = "g1", .fill = Color::hex(0xfacc15)});
        std::vector<Value> told;
        std::vector<std::string> chosen;
        Headless h({.size = {800, 600}});
        auto keep = [&](std::string_view name) { return std::pair<std::string, Handler>{std::string(name), [&told, n = std::string(name)](const Value& v) { told.push_back(Value{}.set("event", Value(n)).set("args", v)); }}; };
        h.mount("main", column({.width = 800, .height = 600},
                               {canvas({.id = "board",
                                        .behaviors = std::vector<std::string>{"select", "group-drag"},
                                        .scene = "group",
                                        .on_selection_changed = [&](std::vector<std::string> keys) { chosen = std::move(keys); },
                                        .width = 800,
                                        .height = 600,
                                        .on = {keep("group.moved"), keep("group.left"), keep("group.requested")}})}));
        h.settle();
        // The label: dragged, chosen, raised, told.
        drag(h, screen(-250, -190), screen(-210, -160));
        const auto r = sc.rect(*sc.find("g1"));
        expect(eq(r.x, -260.0));
        expect(eq(r.y, -170.0));
        expect(eq(chosen, std::vector<std::string>{"g1"}));
        expect(eq(told.size(), std::size_t{2}));
        if (told.size() == 2) {
            expect(eq(std::string(told[0].get("event")->as_string()), std::string("group.left")));
            expect(eq(told[0].get("args")->get("moves")->as_int(), std::int64_t{4}));
            expect(eq(std::string(told[1].get("event")->as_string()), std::string("group.moved")));
            expect(eq(told[1].get("args")->get("dx")->as_double(), 40.0));
        }
        // A box is not a label: the press goes on (select chooses it on release).
        click(h, screen(50, 40));
        expect(eq(chosen, std::vector<std::string>{"a"}));
        expect(eq(sc.rect(*sc.find("a")).x, 0.0));
        // Keys.
        h.key(Key::g, Modifier::ctrl);
        h.step();
        expect(told.size() == 3 && told[2].get("args")->get("keys")->list()->size() == 1) << "the key transition commits";
        // Its actions, where `when` holds.
        expect(has(action_names(h, "main/board/g1"), "nudge")) << "a label offers nudge";
        expect(!has(action_names(h, "main/board/a"), "nudge")) << "a box does not";
        expect(eq(act(h, "main/board/g1", "nudge", Value{}.set("dx", Value(10.0)).set("dy", Value(-5.0))), std::int64_t{0}));
        expect(eq(sc.rect(*sc.find("g1")).x, -250.0));
        expect(act(h, "main/board/g1", "nudge", Value{}.set("dx", Value(10.0))) != 0) << "a missing argument is refused";
        expect(act(h, "main/board/g1", "dissolve") != 0) << "irreversible: refused without its answer";
        expect(eq(act(h, "main/board/g1", "dissolve", {}, "yes"), std::int64_t{0}));
        expect(!sc.find("g1")) << "dissolved";
    };

    "declarative: a misspelt file is refused whole, each problem on its line with a hint"_test = [] {
        const auto bad = world::load_behaviors(misspelt, "bad.behavior.xdef.json");
        expect(!bad.has_value()) << "refused";
        if (bad) return;
        const auto& ps = bad.error();
        for (const auto& p : ps) std::println("    {}", p.text());
        expect(mentions(ps, 3, "did you mean `idle`?")) << "the initial state";
        expect(mentions(ps, 4, "did you mean `priority`?")) << "a key";
        expect(mentions(ps, 6, "did you mean `pointer_down`?")) << "an event";
        expect(mentions(ps, 7, "did you mean `hit`?")) << "a name";
        expect(mentions(ps, 7, "did you mean `dragging`?")) << "a state";
        expect(mentions(ps, 7, "did you mean `move`?")) << "an operation";
        expect(mentions(ps, 7, "takes 0 arguments")) << "an arity";
        expect(mentions(ps, 8, "pointer_down transition")) << "capture outside a press";
        expect(mentions(ps, 8, "ends early")) << "a parse error";
        expect(mentions(ps, 10, "S-1")) << "an irreversible action without its answer";
        expect(!has(world::behaviors(), "bad")) << "nothing registered";
        const auto broken = world::load_behaviors("{\"behavior\": {\"x\"", "broken.behavior.xdef.json");
        expect(!broken && broken.error().front().line == 1) << "malformed JSON: where";
        const auto missing = world::load_behavior_file("/nonexistent/x.behavior.xdef.json");
        expect(!missing.has_value()) << "a missing file";
        // From a file: the same as from text, the problems naming the file.
        const auto dir = std::filesystem::temp_directory_path() / std::format("omui-canvas-kit-{}", std::random_device{}());
        std::filesystem::create_directories(dir);
        {
            std::ofstream(dir / "group-drag.behavior.xdef.json", std::ios::binary) << group_drag;
            std::ofstream(dir / "bad.behavior.xdef.json", std::ios::binary) << misspelt;
        }
        const auto good = world::load_behavior_file(dir / "group-drag.behavior.xdef.json");
        expect(good && good->size() == 1) << "a file loads";
        const auto wrong = world::load_behavior_file(dir / "bad.behavior.xdef.json");
        expect(!wrong && wrong.error().front().file.ends_with("bad.behavior.xdef.json") && wrong.error().front().line == 3) << "a file's problems name it";
        std::filesystem::remove_all(dir);
    };

    "declarative on the statechart (CV1.4–CV1.5): nested and parallel states, a variable a condition reads, SCXML's order"_test = [] {
        const auto loaded = world::load_behaviors(R"json({"$format": "behavior@1", "behavior": {"modes": {
  "on": "canvas", "initial": "on",
  "vars": {"tool": "choice(pan, draw)"},
  "states": {
    "on": {"parallel": true, "exit": "commit('step', {'did': 'exit on'})",
      "on": {"key": {"when": "key == 'Escape'", "to": "off"}},
      "states": {
        "mode": {"initial": "panning", "states": {
          "panning": {"on": {"key": {"when": "key == 'D' && !mods.mod", "to": "drawing", "do": ["set('tool', 'draw')"]}}},
          "drawing": {"entry": "commit('step', {'did': 'enter drawing'})", "exit": "commit('step', {'did': 'exit drawing'})",
                      "on": {"key": {"when": "key == 'P'", "to": "panning", "do": ["set('tool', 'pan')"]}}}
        }},
        "tally": {"initial": "counting", "states": {
          "counting": {"on": {"key": {"when": "key == 'C' && vars.tool == 'draw' && size(selection) == 0", "do": ["commit('step', {'did': 'counted ' + state})"]}}}
        }}
      }},
    "off": {"entry": "commit('step', {'did': 'off'})", "on": {"key": {"when": "key == 'O'", "to": "on"}}}
  }
}}})json", "modes.behavior.xdef.json");
        expect(fatal(loaded.has_value())) << (loaded ? std::string{} : loaded.error().front().text());
        board("modes");
        std::vector<std::string> did;
        Headless h({.size = {800, 600}});
        h.mount("main", column({.width = 800, .height = 600},
                               {canvas({.id = "board",
                                        .behaviors = std::vector<std::string>{"modes"},
                                        .scene = "modes",
                                        .width = 800,
                                        .height = 600,
                                        .on = {{"step", [&](const Value& v) { did.emplace_back(v.get("did")->as_string()); }}}})}));
        h.settle();
        click(h, screen(300, 250));  // the canvas focused
        for (const Key key : {Key::c, Key::d, Key::c, Key::escape, Key::c, Key::o, Key::c}) {
            h.key(key);
            h.step();
        }
        // C before D: the tool is not drawing yet. D: the region moves, its entry runs; the variable is written after
        // the step, so the other region sees it from the next key. Escape: the parallel state's own transition, exits
        // deepest first. O: back on, its regions at their initial states, the variable kept.
        const std::vector<std::string> expected{"enter drawing", "counted drawing", "exit drawing", "exit on", "off", "counted panning"};
        expect(eq(did, expected)) << [&] {
            std::string all;
            for (const auto& one : did) all += one + "; ";
            return all;
        }();
    };

    "declarative, its file loaded again while a gesture runs (CV1.9): the canvas goes on in it, state and variables kept"_test = [] {
        // The same behaviour in three versions of its file: what a move says; one state's name; the priority.
        const auto file = [](std::string_view priority, std::string_view held, std::string_view move) {
            return std::format(R"json({{"$format": "behavior@1", "behavior": {{"held": {{
  "on": "canvas", "initial": "idle", "priority": {0},
  "vars": {{"count": "number"}},
  "states": {{
    "idle": {{"on": {{"pointer_down": {{"when": "vars.count < 9", "to": "{1}", "do": ["capture()", "set('count', 3)"]}}}}}},
    "{1}": {{"entry": "commit('step', {{'did': 'enter {1}'}})", "on": {{
      "pointer_move": {{"when": "vars.count == 3", "do": ["commit('step', {{'did': '{2}'}})"]}},
      "pointer_up": {{"to": "idle", "do": ["commit('step', {{'did': 'up'}})"]}}}}}}
  }},
  "actions": {{"{2}": {{"do": ["commit('step', {{'did': 'act {2}'}})"]}}}}
}}}}}})json", priority, held, move);
        };
        const auto load = [&](std::string_view priority, std::string_view held, std::string_view move) {
            const auto loaded = world::load_behaviors(file(priority, held, move), "held.behavior.xdef.json");
            expect(fatal(loaded.has_value())) << (loaded ? std::string{} : loaded.error().front().text());
        };
        load("1", "holding", "first");
        auto& sc = board("held");
        sc.add({.kind = "label", .x = -300, .y = -200, .width = 120, .height = 30, .key = "g1", .fill = Color::hex(0xfacc15)});
        std::vector<std::string> did;
        std::function<void()> on_step;
        Headless h({.size = {800, 600}});
        h.mount("main", column({.width = 800, .height = 600},
                               {canvas({.id = "board",
                                        .behaviors = std::vector<std::string>{"drag", "held"},
                                        .scene = "held",
                                        .width = 800,
                                        .height = 600,
                                        .on = {{"step", [&](const Value& v) {
                                                    did.emplace_back(v.get("did")->as_string());
                                                    if (on_step) std::exchange(on_step, nullptr)();
                                                }}}})}));
        h.settle();
        const auto actions = [&] {
            std::vector<std::string> names;
            if (const auto node = h.tree().node("main/board/g1"))
                for (const auto& action : node->actions) names.push_back(action.name);
            return names;
        };
        expect(has(actions(), "first"));
        // On the background (drag, before it, has nothing to take there).
        h.step({press(screen(300, 250))});
        h.step({drag_to(screen(310, 250))});
        load("1", "holding", "second");
        expect(has(actions(), "second") && !has(actions(), "first")) << "a node's actions are the new file's";
        h.step({drag_to(screen(320, 250))});  // still held, `count` still 3
        // Loaded by what an operation told: the event ends in the chart it began in.
        on_step = [&] { load("1", "holding", "third"); };
        h.step({drag_to(screen(330, 250))});
        h.step({drag_to(screen(340, 250))});
        h.step({release(screen(340, 250))});
        const std::vector<std::string> expected{"enter holding", "first", "second", "second", "third", "up"};
        const auto all = [&] {
            std::string text;
            for (const auto& one : did) text += one + "; ";
            return text;
        };
        expect(eq(did, expected)) << all();
        // The state it was in is gone: at its initial one, no operation run for that.
        did.clear();
        h.step({press(screen(300, 250))});
        load("1", "gripping", "fourth");
        h.step({drag_to(screen(310, 250))});
        h.step({release(screen(310, 250))});
        expect(eq(did, std::vector<std::string>{"enter holding"})) << all();
        // Its priority the new file's too: above drag's, a press on a node is now its.
        did.clear();
        load("90", "holding", "fifth");
        h.step({press(screen(-250, -190))});
        h.step({release(screen(-250, -190))});
        expect(eq(did, std::vector<std::string>{"enter holding", "up"})) << all();
        // A file that does not compile changes nothing.
        expect(!world::load_behaviors(R"json({"$format": "behavior@1", "behavior": {"held": {"on": "canvas", "states": {}, "initial": "none"}}})json", "held.behavior.xdef.json"));
        did.clear();
        h.step({press(screen(300, 250))});
        h.step({drag_to(screen(310, 250))});
        h.step({release(screen(310, 250))});
        expect(eq(did, std::vector<std::string>{"enter holding", "fifth", "up"})) << all();
    };

    "declarative, the agent's face (CV1.6): its state read from the tree, what it did on the record, a drag replayed to the same scene"_test = [] {
        expect(fatal(world::load_behaviors(group_drag, "group-drag.behavior.xdef.json").has_value()));
        // One run: the gesture given as a person does, the recorder keeping everything (development).
        const auto run = [](const std::optional<Value>& scenario, std::vector<std::string>& states, std::vector<std::string>& said, std::string& mid) {
            auto& sc = board("agent-face");
            sc.add({.kind = "label", .x = -300, .y = -200, .width = 120, .height = 30, .key = "g1", .fill = Color::hex(0xfacc15)});
            std::vector<std::string> chosen;
            Headless h({.size = {800, 600}});
            h.runtime().set_record_level(RecordLevel::full);
            h.mount("main", column({.width = 800, .height = 600},
                                   {canvas({.id = "board",
                                            .behaviors = std::vector<std::string>{"select", "group-drag"},
                                            .scene = "agent-face",
                                            .on_selection_changed = [&](std::vector<std::string> keys) { chosen = std::move(keys); },
                                            .width = 800,
                                            .height = 600})}));
            h.settle();
            const auto doing = [&] {
                const auto node = h.tree().node("main/board");
                const Value* all = node ? node->properties.get("omui.behaviors") : nullptr;
                const Value* mine = all ? all->get("group-drag") : nullptr;
                return mine && mine->list() && !mine->list()->empty() ? std::string(mine->list()->front().as_string()) : std::string("?");
            };
            states.push_back(doing());
            if (!scenario) {
                h.step({press(screen(-250, -190))});
                for (int i = 1; i <= 4; ++i) h.step({drag_to(screen(-250 + 10 * i, -190 + 7.5 * i))});
                states.push_back(doing());  // mid-gesture: read without the pixels
                mid = doing() + " " + state_of(sc, chosen);
                h.step({release(screen(-210, -160))});
            } else {
                std::size_t given = 0;
                for (const Value& frame : *scenario->get("frames")->list()) {
                    std::vector<InputEvent> events;
                    if (const Value* list = frame.get("events"))
                        for (const Value& one : *list->list())
                            if (auto event = event_from_value(one)) events.push_back(*event);
                    const bool input = !events.empty();
                    (void)h.step(std::move(events), seconds{frame.get("t")->as_double()});
                    // Reached mid-gesture (the press and four moves): the state and the scene as they were then.
                    if (input && ++given == 5) mid = doing() + " " + state_of(sc, chosen);
                }
            }
            h.settle();
            states.push_back(doing());
            for (const InteractionRecord& record : h.runtime().interactions())
                if (record.kind == "behavior") said.push_back(record.text);
            return std::pair{state_of(sc, chosen), h.runtime().input_scenario()};
        };
        std::vector<std::string> states, said, replayed_states, replayed_said;
        std::string mid, replayed_mid;
        const auto [scene, scenario] = run(std::nullopt, states, said, mid);
        expect(eq(states, std::vector<std::string>{"idle", "dragging", "idle"})) << "the state on the canvas's node, as it goes";
        expect(fatal(said.size() >= 3u));
        expect(said.front().starts_with("group-drag on pointer_down: idle → dragging (when hit != null && hit.kind == 'label')")) << said.front();
        expect(said.front().contains("capture();") && said.front().contains("raise(hit.node);")) << "the operations it ran, entry included";
        expect(said.back().contains("on pointer_up: dragging → idle") && said.back().contains("commit('group.left'")) << said.back();
        // The same input timeline replayed in a fresh instance: the same scene to the byte, the same steps said.
        const auto [again, unused] = run(scenario, replayed_states, replayed_said, replayed_mid);
        expect(eq(again, scene)) << "replayed, the scene is the same";
        expect(eq(replayed_said, said)) << "and the behaviour did the same";
        expect(mid.starts_with("dragging") && eq(replayed_mid, mid)) << "mid-gesture, the replay is where the gesture was: its state and its scene";
    };

    "declarative: a condition the chart cannot read is refused at its line, with what to write instead (D-399)"_test = [] {
        const auto wrong = world::load_behaviors(R"json({"$format": "behavior@1", "behavior": {"wrong": {
  "on": "canvas", "initial": "idle",
  "states": {"idle": {"on": {"key": [
    {"when": "state == 'idle'"},
    {"when": "vars.mode == 'a'"},
    {"when": "key == 'Escpe'"},
    {"when": "contains(selection, 'a')"},
    {"when": "hit.inside != null"},
    {"when": "selection == 'a'"}
  ]}}, "group": {"parallel": true}}
}}})json", "wrong.behavior.xdef.json");
        expect(fatal(!wrong.has_value()));
        const auto& ps = wrong.error();
        for (const auto& p : ps) std::println("    {}", p.text());
        expect(mentions(ps, 4, "does not read `state`")) << "the state";
        expect(mentions(ps, 5, "`vars.mode` is not declared")) << "an undeclared variable";
        expect(mentions(ps, 6, "`Escpe` is not a key")) << "a key's name";
        expect(mentions(ps, 7, "`contains()` is not read in a condition")) << "a function";
        expect(mentions(ps, 8, "not a field a condition reads")) << "a list";
        expect(mentions(ps, 9, "not a field a condition reads")) << "the selection as a value";
        expect(mentions(ps, 10, "parallel without children")) << "a parallel state without regions";
        expect(!has(world::behaviors(), "wrong")) << "nothing registered";
    };

    "the built-ins' gestures drawn (CV1.7): every frame along select, drag, snap, resize, connect, a marquee and the minimap, pinned"_test = [] {
        auto& sc = board("drawn");
        Headless h({.size = {800, 600}});
        h.mount("main", column({.width = 800, .height = 600},
                               {canvas({.id = "board",
                                        .behaviors = std::vector<std::string>{"select", "drag", "snap", "resize", "connect", "grid", "minimap"},
                                        .scene = "drawn",
                                        .width = 800,
                                        .height = 600})}));
        h.settle();
        std::vector<std::uint64_t> frames;
        const auto seen = [&] { frames.push_back(mlibs::hash::Fnv1a().bytes(h.pixels().bytes()).value()); };
        const auto step = [&](PointerEvent event) {
            h.step({event});
            seen();
        };
        // A click chooses a; a drag moves it (snapping on the way), Esc on another drag puts b back.
        step(press(screen(50, 40)));
        step(release(screen(50, 40)));
        step(press(screen(50, 40)));
        for (int i = 1; i <= 4; ++i) step(drag_to(screen(50 + 14.25 * i, 40 + 8.25 * i)));
        step(release(screen(107, 73)));
        expect(sc.rect(*sc.find("a")).x == 57.0 && sc.rect(*sc.find("a")).y == 33.0) << "a dragged";
        step(press(screen(250, 40)));
        step(drag_to(screen(270, 60)));
        h.key(Key::escape);
        h.step();
        seen();
        step(release(screen(270, 60)));
        expect(sc.rect(*sc.find("b")).x == 200.0) << "b put back by Esc";
        // a again, resized by its bottom-right handle with ⇧ (proportions kept).
        step(press(screen(107, 73)));
        step(release(screen(107, 73)));
        step(press(screen(157, 113), Modifier::shift));
        step(drag_to(screen(190, 125), Modifier::shift));
        step(drag_to(screen(210, 140), Modifier::shift));
        step(release(screen(210, 140), Modifier::shift));
        expect(sc.rect(*sc.find("a")).width > 140.0) << std::format("a resized: {}", sc.rect(*sc.find("a")).width);
        // ⌥-drag from b to c: the preview over c, then the edge.
        step(press(screen(250, 40), Modifier::alt));
        step(drag_to(screen(-100, 120), Modifier::alt));
        step(drag_to(screen(-220, 180), Modifier::alt));
        step(release(screen(-220, 180), Modifier::alt));
        expect(!sc.edges_of("b").empty()) << "b connected to c";
        // A ⇧-marquee from the background over a and b.
        step(press(screen(-120, -120), Modifier::shift));
        step(drag_to(screen(60, -20), Modifier::shift));
        step(drag_to(screen(220, 30), Modifier::shift));
        step(release(screen(220, 30), Modifier::shift));
        // The minimap: a press in it and a drag move the view.
        step(press({684, 516}));
        step(drag_to({700, 520}));
        step(release({700, 520}));
        h.settle();
        seen();
        mlibs::hash::Fnv1a digest;
        for (const std::uint64_t one : frames) digest.u64(one);
        const std::uint64_t all = digest.value();
        std::println("    {} frames, digest {:016x}", frames.size(), all);
        // Pinned before the built-ins became behaviour files (0x250c3880b735b16f), and again after: every frame the
        // same but the minimap's after its release (frames 28–29), which the C++ minimap did not draw again — it
        // kept the map held during the drag; a change of state now repaints, so the map is fitted to the new view.
        expect(eq(all, 0xbf77ffa3708b6effull)) << std::format("pinned: {:016x}", all);
    };

    "conformance: every behaviour registered — canvas-kit's and a declarative one — passes the behaviour CTS"_test = [] {
        expect(world::load_behaviors(group_drag, "group-drag.behavior.xdef.json").has_value()) << "group-drag loads";
        std::vector<std::string> all;
        for (const std::string& name : world::behaviors()) all.push_back(name);
        // With arguments, as canvases name them.
        for (const char* more : {"select:marquee", "snap:grid", "snap:20", "grid:25", "minimap:top-left", "minimap:top-right 96 54"}) all.emplace_back(more);
        expect(all.size() >= 14) << std::format("{} behaviours", all.size());
        for (const std::string& b : all)
            for (const std::string& p : conformance(b)) expect(false) << p;
    };
}};
