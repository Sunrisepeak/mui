// The graph editor as a person and an agent meet it: a graph read with its problems at their places; a layered layout
// that sends every edge along the flow, overlaps nothing and is the same twice; nodes moved and edges drawn by the
// pointer, each gesture one entry of the history and undone exactly; the keyboard from node to node; an agent's
// actions on the node and on every node and edge as an item; a screen reader's reading; the same pixels.
import std;
import mlibs.text.harfbuzz;

import omui.ui.graph;
import omui.accessibility;
import omui.host.headless;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;
namespace a11y = omui::accessibility;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

Value node(std::string_view id, std::optional<std::pair<double, double>> at = std::nullopt) {
    Value one;
    one.set("id", std::string(id)).set("label", std::string(id));
    if (at) one.set("at", Value(Value::List{Value(at->first), Value(at->second)}));
    return one;
}
Value edge(std::string_view from, std::string_view to) { return Value{}.set("from", std::string(from)).set("to", std::string(to)); }

// A button's states, placed: idle, hover, pressed, and a node with two outputs.
Value states() {
    Value split = node("split", std::pair{0.0, 240.0});
    split.set("outputs", Value(Value::List{Value("yes"), Value("no")}));
    return Value{}
        .set("nodes", Value::List{node("idle", std::pair{0.0, 0.0}), node("hover", std::pair{240.0, 0.0}), node("pressed", std::pair{240.0, 120.0}), split})
        .set("edges", Value::List{Value{}.set("id", "e1").set("from", "idle").set("to", "hover"), Value{}.set("id", "e2").set("from", "hover").set("to", "pressed"),
                                  Value{}.set("id", "e3").set("from", "pressed").set("to", "idle")});
}

struct Editor {
    Headless                 h;
    std::vector<std::string> edits;      // what `edited` told: "what item"
    std::vector<std::string> opened;  // what `opened` told
    int                      changing = 0;
    explicit Editor(Value given = states(), std::string flow = "down") : h([] {
        HeadlessOptions options;
        options.size = {640, 400};
        options.fonts = &fonts();
        return options;
    }()) {
        Element e = graph_editor({.id = "graph", .flow = std::move(flow), .graph = std::move(given), .x = 200, .y = 150, .zoom = 1})
                        .prop("undo_scope", Source{Value(true), {}, {}});
        e.on("edited", [this](const Value& args) { edits.push_back(std::format("{} {}", args.get("what")->as_string(), args.get("item")->as_string())); });
        e.on("opened", [this](const Value& args) { opened.push_back(std::string(args.get("item")->as_string())); });
        e.on("changing", [this](const Value&) { ++changing; });
        h.mount("main", std::move(e));
        h.step();
    }
    bool act(std::string_view path, std::string_view action, Value args = {}) {
        Invocation c;
        c.actor = {"agent", "test", {}};
        c.args = std::move(args);
        return h.tree().act(path, action, c).exit_code() == std::optional<int>(0);
    }
    bool act(std::string_view action, Value args = {}) { return act("main", action, std::move(args)); }
    std::string failure(std::string_view path, std::string_view action, Value args = {}) {
        Invocation c;
        c.actor = {"agent", "test", {}};
        c.args = std::move(args);
        const Envelope answer = h.tree().act(path, action, c);
        if (answer.exit_code() == std::optional<int>(0)) return {};
        for (const auto& record : answer.records())
            if (record.kind == spec::RecordKind::error) return record.json();
        return "failed";
    }
    GraphEditor& editor() { return *h.runtime().component<GraphEditor>(h.runtime().find("main")); }
    std::string text() { return editor().props.graph.json(); }
    std::optional<spec::SemanticNode> node(std::string_view id) {
        for (const auto& n : h.tree().snapshot({}).nodes)
            if (n.id == id) return n;
        return std::nullopt;
    }
    const graph::Node& model_node(std::string_view id) { return *editor().model().node(id); }
    std::uint64_t pixels() {
        Hash hash;
        const auto& px = h.pixels();
        for (int y = 0; y < px.height(); ++y) hash.bytes(std::as_bytes(std::span(px.row(y), static_cast<std::size_t>(px.width()))));
        return std::stoull(hash.hex(), nullptr, 16);
    }
};

PointerEvent pointer(Point p, PointerKind k, Modifiers mods = {}, std::uint8_t clicks = 1) {
    PointerEvent e;
    e.kind = k, e.position = p, e.button = MouseButton::left, e.buttons = k == PointerKind::up ? 0u : 1u, e.mods = mods, e.clicks = clicks;
    return e;
}
KeyEvent press(Key k, Modifiers mods = {}) {
    KeyEvent e;
    e.kind = KeyKind::down, e.key = k, e.mods = mods;
    return e;
}
KeyEvent release(Key k, Modifiers mods = {}) {
    KeyEvent e = press(k, mods);
    e.kind = KeyKind::up;
    return e;
}
void drag(Editor& e, Point from, Point to, Modifiers mods = {}) {
    const Point middle{(from.x + to.x) / 2, (from.y + to.y) / 2};
    e.h.step({pointer(from, PointerKind::down, mods), pointer(middle, PointerKind::move, mods), pointer(to, PointerKind::move, mods), pointer(to, PointerKind::up, mods)});
}

bool overlap(const graph::Node& a, const graph::Node& b) {
    return a.at.x < b.at.x + b.size.x && b.at.x < a.at.x + a.size.x && a.at.y < b.at.y + b.size.y && b.at.y < a.at.y + a.size.y;
}

}  // namespace

UTest cases{"ui.graph", [] {
    "the model: a graph read and written to the same value, its problems said with their place"_test = [] {
        const auto read = graph::read(states());
        expect(read.has_value() && read->nodes.size() == 4 && read->edges.size() == 3) << (read ? "" : read.error());
        if (!read) return;
        expect(read->edges[0].id == "e1" && read->node("split")->outputs.size() == 2);
        const auto unnamed = graph::read(Value{}.set("nodes", Value::List{node("a"), node("b")}).set("edges", Value::List{edge("a", "b").set("id", "e2"), edge("b", "a")}));
        expect(unnamed && unnamed->edges[1].id == "e1") << "an edge without an id is given the first free one";
        expect(eq(graph::write(*graph::read(graph::write(*read))).json(), graph::write(*read).json())) << "written, read, written: the same";
        const auto twice = graph::read(Value{}.set("nodes", Value::List{node("a"), node("a")}));
        expect(!twice && twice.error().starts_with("nodes[1].id:")) << twice.error();
        const auto nowhere = graph::read(Value{}.set("nodes", Value::List{node("a")}).set("edges", Value::List{edge("a", "b")}));
        expect(!nowhere && nowhere.error().starts_with("edges[0].to:") && nowhere.error().contains("no node `b`")) << nowhere.error();
        const auto no_port = graph::read(Value{}.set("nodes", Value::List{node("a"), node("b")}).set("edges", Value::List{edge("a.out", "b")}));
        expect(!no_port && no_port.error().contains("no output `out`")) << no_port.error();
        expect(graph::parse_end("a.out") == graph::End{"a", "out"} && !graph::parse_end("a.b.c") && graph::parse_address("edge.e2")->kind == graph::Address::Kind::edge);
    };

    "a layered layout: every edge along the flow, nothing overlapping, the fewest crossings found, the same twice"_test = [] {
        // Two sources, a diamond, a long edge across three layers, and a cycle back to the start.
        const Value value = Value{}
                                .set("nodes", Value::List{node("a"), node("b"), node("c"), node("d"), node("e"), node("f")})
                                .set("edges", Value::List{edge("a", "c"), edge("b", "d"), edge("a", "d"), edge("c", "e"), edge("d", "e"), edge("a", "f"), edge("e", "f"), edge("f", "a")});
        graph::Graph g = *graph::read(value);
        for (const auto direction : {graph::Direction::down, graph::Direction::right}) {
            const auto places = graph::layered(g, {.direction = direction});
            const auto again = graph::layered(g, {.direction = direction});
            expect(eq(places.size(), g.nodes.size()));
            bool same = places.size() == again.size();
            for (std::size_t index = 0; same && index < places.size(); ++index) same = places[index] == again[index];
            expect(same) << "the same places twice";
            graph::Graph placed = g;
            for (std::size_t index = 0; index < places.size(); ++index) placed.nodes[index].at = places[index];
            for (std::size_t one = 0; one < placed.nodes.size(); ++one)
                for (std::size_t other = one + 1; other < placed.nodes.size(); ++other)
                    expect(!overlap(placed.nodes[one], placed.nodes[other])) << placed.nodes[one].id << " and " << placed.nodes[other].id;
            // Along the flow, but the one edge the cycle reverses (f → a).
            for (const graph::Edge& e : placed.edges) {
                if (e.from.node == "f" && e.to.node == "a") continue;
                const graph::Node& from = *placed.node(e.from.node);
                const graph::Node& to = *placed.node(e.to.node);
                expect(direction == graph::Direction::down ? from.at.y < to.at.y : from.at.x < to.at.x) << e.from.node << " → " << e.to.node;
            }
        }
        // Two layers whose given order would cross: laid out, they do not.
        const graph::Graph crossed = *graph::read(Value{}
                                                     .set("nodes", Value::List{node("a"), node("b"), node("c"), node("d")})
                                                     .set("edges", Value::List{edge("a", "d"), edge("b", "c")}));
        graph::Graph naive = crossed;
        naive.nodes[0].at = {0, 0}, naive.nodes[1].at = {220, 0}, naive.nodes[2].at = {0, 120}, naive.nodes[3].at = {240, 140};
        expect(eq(graph::crossings(naive, graph::Direction::down), std::size_t{1})) << "in the order given, the two edges cross";
        graph::Graph untangled = crossed;
        const auto places = graph::layered(crossed);
        for (std::size_t index = 0; index < places.size(); ++index) untangled.nodes[index].at = places[index];
        expect(eq(graph::crossings(untangled, graph::Direction::down), std::size_t{0})) << "laid out, none";
    };

    "a person's drag of a node is one edit: snapped, undone with one Ctrl+Z"_test = [] {
        Editor e;
        const std::string original = e.text();
        const Point from = *e.editor().position_of("node.hover");
        drag(e, from, {from.x + 43, from.y + 21});
        expect(e.model_node("hover").at == graph::Vec{280, 24}) << e.model_node("hover").at.x << "," << e.model_node("hover").at.y << " (snapped to 8)";
        expect(e.edits.size() == 1 && e.edits[0] == "move_node node.hover") << "one edit";
        expect(e.changing >= 1 && eq(e.editor().props.selected, std::string("node.hover")));
        e.h.step({press(Key::z, Modifier::ctrl), release(Key::z, Modifier::ctrl)});
        expect(eq(e.text(), original)) << "one Ctrl+Z puts back the very numbers";
    };

    "an edge drawn from an output to a node, and from a port to an input; one edit each, undone exactly"_test = [] {
        Editor e;
        const std::string original = e.text();
        const Point out = *e.editor().port_on_screen("split", "no", true);
        const Point into = *e.editor().position_of("node.pressed");
        drag(e, out, into);
        expect(e.edits.size() == 1 && e.edits[0] == "connect edge.e4") << (e.edits.empty() ? std::string("none") : e.edits.back());
        const graph::Edge* made = e.editor().model().edge("e4");
        expect(made && made->from == graph::End{"split", "no"} && made->to == graph::End{"pressed", ""});
        expect(e.act("undo"));
        expect(eq(e.text(), original)) << "taken back to the very value";
        // A press on a node's body moves it; a drag from its output draws.
        drag(e, *e.editor().port_on_screen("idle", "", true), *e.editor().position_of("node.split"));
        expect(e.editor().model().edges.size() == 4 && e.editor().model().edges.back().to.node == "split");
    };

    "an agent's actions: add, connect, rename, remove with its edges, lay out; refusals say what to do; each undone"_test = [] {
        Editor e;
        const std::string original = e.text();
        expect(e.act("add_node", Value{}.set("node", Value{}.set("id", "idle").set("label", "Gone"))));
        expect(e.editor().model().node("idle-2") != nullptr) << "a taken id gets a number";
        expect(e.act("connect", Value{}.set("from", "idle-2").set("to", "idle").set("label", "back")));
        expect(e.failure("main", "connect", Value{}.set("from", "split.maybe").set("to", "idle").set("label", "")).contains("no output `maybe`"));
        expect(e.act("relabel", Value{}.set("item", "node.idle").set("label", "Resting")) && e.model_node("idle").label == "Resting");
        const std::size_t edges = e.editor().model().edges.size();
        expect(e.act("remove_node", Value{}.set("node", "idle")));
        expect(e.editor().model().edges.size() == edges - 3) << "its edges with it";
        expect(e.act("layout"));
        for (const graph::Node& one : e.editor().model().nodes)
            for (const graph::Node& other : e.editor().model().nodes)
                if (&one != &other) expect(!overlap(one, other)) << one.id << " " << other.id;
        for (int undo = 0; undo < 5; ++undo) expect(e.act("undo"));
        expect(eq(e.text(), original)) << "five steps back: the very value";
        expect(e.failure("main", "nudge", Value{}.set("dx", 8).set("dy", 0)).contains("`select` a node"));
    };

    "the keyboard: Tab from node to node in reading order, arrows nudge, Enter opens, Delete takes it out"_test = [] {
        Editor e;
        e.h.step({press(Key::tab), release(Key::tab)});
        expect(eq(e.editor().props.selected, std::string("node.idle")));
        e.h.step({press(Key::tab), release(Key::tab)});
        expect(eq(e.editor().props.selected, std::string("node.hover"))) << "rows top to bottom, each left to right";
        e.h.step({press(Key::right), release(Key::right)});
        expect(e.model_node("hover").at == graph::Vec{248, 0}) << "nudged by the snap";
        e.h.step({press(Key::enter), release(Key::enter)});
        expect(e.opened.size() == 1 && e.opened[0] == "node.hover");
        e.h.step({press(Key::delete_), release(Key::delete_)});
        expect(e.editor().model().node("hover") == nullptr && e.editor().model().edges.size() == 1) << "taken out with its two edges";
    };

    "a node a person is dragging is held, the others are not: an agent moves another meanwhile"_test = [] {
        Editor e;
        const Point from = *e.editor().position_of("node.hover");
        e.h.step({pointer(from, PointerKind::down), pointer({from.x + 30, from.y + 10}, PointerKind::move)});
        expect(e.act("main/node.split", "move_to", Value{}.set("x", 40).set("y", 300))) << e.failure("main/node.split", "move_to", Value{}.set("x", 40).set("y", 300));
        const std::string held = e.failure("main/node.hover", "move_to", Value{}.set("x", 0).set("y", 0));
        expect(held.contains("is dragging")) << held;
        e.h.step({pointer({from.x + 30, from.y + 10}, PointerKind::up)});
        expect(e.act("main/node.hover", "move_to", Value{}.set("x", 300).set("y", 40))) << "let go, it is anyone's";
    };

    "items: each node and edge with its role, its name, its actions; a screen reader reads them"_test = [] {
        Editor e;
        const auto hover = e.node("main/node.hover");
        expect(hover.has_value() && hover->name == "hover" && hover->description.contains("1 edges in, 1 out"));
        expect(e.act("main/node.hover", "move_to", Value{}.set("x", 300).set("y", 40)) && e.model_node("hover").at == graph::Vec{300, 40});
        expect(e.act("main/edge.e1", "rename", Value{}.set("label", "hovered")) && e.editor().model().edge("e1")->label == "hovered");
        expect(e.act("main/node.idle", "connect", Value{}.set("to", "split")));
        a11y::Mirror mirror(e.h.runtime());
        const auto tree = mirror.refresh();
        const a11y::Node* split = nullptr;
        for (const a11y::Node& n : tree.nodes)
            if (n.key == a11y::key_of("main/node.split")) split = &n;
        expect(split != nullptr && split->label == "split") << "the node in the tree it serves";
    };

    "edges between the same two nodes run side by side, each to the right of its way, with its own head and label"_test = [] {
        for (const bool down : {false, true}) {
            const auto direction = down ? graph::Direction::down : graph::Direction::right;
            const auto a = std::pair{0.0, 0.0}, b = down ? std::pair{0.0, 220.0} : std::pair{360.0, 0.0};
            const auto read = graph::read(Value{}.set("nodes", Value::List{node("a", a), node("b", b)})
                                              .set("edges", Value::List{edge("a", "b").set("id", "one"), edge("b", "a").set("id", "back"), edge("a", "b").set("id", "two")}));
            expect(fatal(read.has_value())) << (read ? "" : read.error());
            std::vector<graph::Route> routes;
            for (const graph::Edge& each : read->edges) routes.push_back(graph::route_of(*read, each, direction));
            expect(std::ranges::all_of(routes, [](const graph::Route& route) { return route.count == 1; })) << "all straight";
            // Across the lines: across the page `y`, down it `x`; the right of a way east is south, of a way south west.
            const double middle = down ? 80 : 24;
            const auto across = [down](const graph::Route& route) { return down ? route.middle().x : route.middle().y; };
            const double to_the_right = down ? -1 : 1;
            expect((across(routes[0]) - middle) * to_the_right > 0) << across(routes[0]);
            expect((across(routes[1]) - middle) * to_the_right < 0) << across(routes[1]);
            expect((across(routes[2]) - across(routes[0])) * to_the_right >= 14) << "a third, further out: " << across(routes[2]);
            for (std::size_t one = 0; one < routes.size(); ++one) {
                for (std::size_t other = 0; other < routes.size(); ++other)
                    if (one != other) expect(graph::distance_to(routes[other], routes[one].middle()) >= 14) << one << " and " << other;
                const double aside = routes[one].side.x * (routes[one].middle().x - (down ? 80 : 260)) + routes[one].side.y * (routes[one].middle().y - (down ? 134 : 24));
                expect(aside > 0) << "its label on its own side: " << one;
            }
            // Picked on its own line, by a press and under the pointer.
            Editor e(graph::write(*read), down ? "down" : "right");
            for (const std::string_view id : {"one", "back", "two"}) {
                const auto at = e.editor().position_of(std::format("edge.{}", id));
                expect(fatal(at.has_value())) << id;
                e.h.step({pointer(*at, PointerKind::down), pointer(*at, PointerKind::up)});
                expect(eq(e.editor().props.selected, std::format("edge.{}", id))) << id;
            }
        }
    };

    "a way back past other nodes goes round inside what the view holds: under them across the page, beside them down it"_test = [] {
        for (const bool down : {false, true}) {
            const auto direction = down ? graph::Direction::down : graph::Direction::right;
            const auto place = [down](double along) { return down ? std::pair{0.0, along / 2} : std::pair{along, 0.0}; };
            const auto read = graph::read(Value{}.set("nodes", Value::List{node("idle", place(0)), node("hover", place(300)), node("pressed", place(600))})
                                              .set("edges", Value::List{edge("idle", "hover"), edge("hover", "pressed"),
                                                                        edge("pressed", "idle").set("id", "back").set("label", "released")}));
            expect(fatal(read.has_value())) << (read ? "" : read.error());
            const graph::Route route = graph::route_of(*read, *read->edge("back"), direction);
            expect(fatal(eq(route.count, std::size_t{3})));
            const graph::Bounds held = graph::extent_of(*read, direction);
            const double end_of_row = down ? read->node("pressed")->at.y + 48 : read->node("pressed")->at.x + 160;
            for (const auto& curve : route.cubics())
                for (int step = 0; step <= 32; ++step) {
                    const graph::Vec point = graph::cubic_point(curve, step / 32.0);
                    for (const graph::Node& each : read->nodes)
                        expect(!(point.x > each.at.x + 1 && point.x < each.at.x + each.size.x - 1 && point.y > each.at.y + 1 && point.y < each.at.y + each.size.y - 1))
                            << "through " << each.id;
                    expect(point.x >= held.low.x && point.x <= held.high.x && point.y >= held.low.y && point.y <= held.high.y) << "outside the view";
                    // It reaches no more than its turn past the row's ends.
                    expect((down ? point.y : point.x) <= end_of_row + 36 && (down ? point.y : point.x) >= -36);
                }
            const graph::Vec middle = route.middle();
            expect(down ? middle.x > 160 : middle.y > 48) << "beyond the nodes";
            expect(down ? held.high.x >= middle.x + 9 + 2 * 28 : held.high.y >= middle.y + 18) << "with its label";
        }
    };

    "a view no graph can be drawn in is brought into one, and the frame ends"_test = [] {
        for (const auto& [x, y, zoom] : {std::tuple{1e20, 0.0, 1.0}, std::tuple{0.0, std::numeric_limits<double>::infinity(), 1.0}, std::tuple{5.0, 5.0, 1e300},
                                        std::tuple{std::numeric_limits<double>::quiet_NaN(), 0.0, 1.0}}) {
            Editor e;
            e.editor().props.x = x, e.editor().props.y = y, e.editor().props.zoom = zoom;
            e.h.runtime().invalidate_paint(e.h.runtime().find("main"));
            e.h.step();
            (void)e.pixels();
            expect(e.h.tree().node("main").has_value());
        }
    };

    "pinned: the grid, four nodes and their ports, three edges, the chosen one"_test = [] {
        Editor e;
        expect(e.act("select", Value{}.set("item", "edge.e2")));
        e.h.step();
        expect(e.h.save_png(scratch_dir("ui-graph") / "graph.png").has_value());
        const std::uint64_t px = e.pixels();
        std::println("    graph editor {:016x}", px);
        expect(eq(px, std::uint64_t{0x1b2845374dc52217}));  // pinned on GCC here; the matrix checks the other compilers
    };
}};
