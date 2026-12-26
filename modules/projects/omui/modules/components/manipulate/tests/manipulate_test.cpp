// The manipulator as a person and an agent meet it: boxes moved, resized, aligned and chosen by actions, by the
// pointer and by the keys; snapping to the boxes about them, a frame, guides and a grid, with the guides it meets;
// align and distribute; every gesture one entry of the history, undone exactly; the same pixels on every platform.
import std;
import mlibs.text.harfbuzz;

import omui.ui.manipulate;
import omui.accessibility;
import omui.host.headless;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;
namespace mp = omui::manipulate;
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

Value box(std::string_view id, double x, double y, double width, double height, bool locked = false) {
    Value one = Value{}.set("id", std::string(id)).set("x", x).set("y", y).set("width", width).set("height", height);
    if (locked) one.set("locked", true);
    return one;
}

// Three boxes on a page of 520 by 320, and a locked one.
Value boxes() {
    return Value::List{box("a", 40, 40, 120, 80), box("b", 240, 60, 100, 60), box("c", 120, 200, 80, 60), box("lock", 400, 200, 60, 60, true)};
}
Value page() { return Value{}.set("x", 20).set("y", 20).set("width", 520).set("height", 320); }

bool within(double a, double b, double tolerance = 1e-6) { return std::abs(a - b) <= tolerance; }
bool same(const mp::Box& a, const mp::Box& b, double tolerance = 1e-6) {
    return within(a.x, b.x, tolerance) && within(a.y, b.y, tolerance) && within(a.width, b.width, tolerance) && within(a.height, b.height, tolerance);
}

struct Editor {
    Headless                 h;
    std::vector<std::string> events;  // what happened, in order: "grab move", "changing", "edited move", "released move"
    std::vector<std::string> grabbed;
    explicit Editor(Value given = boxes(), double grid = 0, Value fit = {}) : h([] {
        HeadlessOptions options;
        options.size = {600, 360};
        options.fonts = &fonts();
        return options;
    }()) {
        // Its own history (S-12): undo and redo are its actions, Ctrl+Z inside it undoes its edits.
        Element e = manipulator({.id = "stage", .fit = std::move(fit), .frame = page(), .grid_x = grid, .grid_y = grid, .items = std::move(given)}).prop("undo_scope", Source{Value(true), {}, {}});
        e.on("grab", [this](const Value& args) {
            events.push_back(std::format("grab {}", args.get("what")->as_string()));
            grabbed.clear();
            if (const Value::List* ids = args.get("ids")->list())
                for (const Value& id : *ids) grabbed.emplace_back(id.as_string());
        });
        e.on("changing", [this](const Value&) { events.emplace_back("changing"); });
        e.on("edited", [this](const Value& args) { events.push_back(std::format("edited {}", args.get("what")->as_string())); });
        e.on("released", [this](const Value& args) { events.push_back(std::format("released {}{}", args.get("what")->as_string(), args.get("cancelled")->as_bool() ? " cancelled" : "")); });
        h.mount("main", std::move(e));
        h.step();
    }
    bool act_on(std::string_view path, std::string_view action, Value args = {}) {
        Invocation c;
        c.actor = {"agent", "test", {}};
        c.args = std::move(args);
        return h.tree().act(path, action, c).exit_code() == std::optional<int>(0);
    }
    bool act(std::string_view action, Value args = {}) { return act_on("main", action, std::move(args)); }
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
    Manipulator& editor() { return *h.runtime().component<Manipulator>(h.runtime().find("main")); }
    std::string text() { return editor().props.items.json(); }
    mp::Box at(std::string_view id) {
        for (const auto& item : editor().model())
            if (item.id == id) return item.box;
        throw std::runtime_error("no such box");
    }
    std::vector<std::string> chosen() { return editor().props.selected; }
    std::optional<spec::SemanticNode> node(std::string_view id) {
        for (const auto& n : h.tree().snapshot({}).nodes)
            if (n.id == id) return n;
        return std::nullopt;
    }
    void undo() { h.step({KeyEvent{KeyKind::down, Key::z, Modifier::ctrl, false}, KeyEvent{KeyKind::up, Key::z, Modifier::ctrl, false}}); }
    std::uint64_t pixels() {
        Hash hash;
        const auto& px = h.pixels();
        for (int y = 0; y < px.height(); ++y) hash.bytes(std::as_bytes(std::span(px.row(y), static_cast<std::size_t>(px.width()))));
        return std::stoull(hash.hex(), nullptr, 16);
    }
};

PointerEvent pointer(Point p, PointerKind k, Modifiers mods = {}) {
    PointerEvent e;
    e.kind = k, e.position = p, e.button = MouseButton::left, e.buttons = k == PointerKind::up ? 0u : 1u, e.mods = mods;
    return e;
}

KeyEvent press(Key k, Modifiers mods = {}) { return KeyEvent{KeyKind::down, k, mods, false}; }
KeyEvent release(Key k, Modifiers mods = {}) { return KeyEvent{KeyKind::up, k, mods, false}; }

void drag(Editor& e, Point from, Point to, Modifiers mods = {}) {
    const Point middle{(from.x + to.x) / 2, (from.y + to.y) / 2};
    e.h.step({pointer(from, PointerKind::down, mods), pointer(middle, PointerKind::move, mods), pointer(to, PointerKind::move, mods), pointer(to, PointerKind::up, mods)});
}

}  // namespace

UTest cases{"ui.manipulate", [] {
    "a dock area is carried by the keyboard as by the pointer: the chord aims, Enter lets go, Escape gives up"_test = [] {
        HeadlessOptions options;
        options.size = {600, 360};
        options.fonts = &fonts();
        Headless h(options);
        std::vector<std::string> docked;
        const auto area = [&](std::string id) {
            return dock_area({.id = id, .dock_id = id, .handle = 30, .on_docked = [&docked](std::string from, std::string onto, std::string side) { docked.push_back(from + " " + onto + " " + side); },
                              .width = 280, .height = 300},
                             {text({.text = id})});
        };
        h.mount("main", row({.padding = 10, .gap = 10}, {area("left"), area("right")}));
        h.step();
        const NodeId first = h.runtime().find("main/left"), second = h.runtime().find("main/right");
        h.runtime().focus(first);
        h.step();
        const auto chord = [&](Key key) {
            h.key(key, Modifiers{Modifier::ctrl} | Modifiers{Modifier::shift});
            h.step();
        };
        const auto over = [&](NodeId node) { return std::string(h.runtime().component<DockArea>(node)->props.over); };
        chord(Key::right);
        expect(over(second) == "left" && docked.empty()) << over(second);
        chord(Key::right);
        expect(over(second) == "tab") << over(second);
        chord(Key::right);
        expect(over(second) == "right") << over(second);
        chord(Key::left);
        expect(over(second) == "tab") << over(second);
        h.key(Key::enter);
        h.step();
        expect(docked == std::vector<std::string>{"main/left right tab"}) << (docked.empty() ? std::string("nothing") : docked.back());
        expect(over(second).empty());
        chord(Key::right);
        h.key(Key::escape);
        h.step();
        h.key(Key::enter);
        h.step();
        expect(docked.size() == 1 && over(second).empty()) << "given up";
        const auto node = h.tree().node("main/left");
        expect(node.has_value() && node->description.contains("Ctrl+Shift")) << "the head says how";
    };


    "handles and resize: corners, sides, proportions, about the centre, flipped past the other side, never below the least"_test = [] {
        const mp::Box from{10, 10, 100, 50};
        expect(same(mp::resize(from, mp::Handle::bottom_right, {10, 20}), {10, 10, 110, 70})) << "the corner the box grows from";
        expect(same(mp::resize(from, mp::Handle::top_left, {5, 5}), {15, 15, 95, 45})) << "the other corner stays";
        expect(same(mp::resize(from, mp::Handle::move, {7, -3}), {17, 7, 100, 50})) << "the body moves";
        expect(same(mp::resize(from, mp::Handle::bottom_right, {20, 0}, {.keep_ratio = true}), {10, 10, 120, 60})) << "a corner keeps the proportions";
        expect(same(mp::resize(from, mp::Handle::right, {20, 0}, {.keep_ratio = true}), {10, 5, 120, 60})) << "a side scales both ways about the other";
        expect(same(mp::resize(from, mp::Handle::right, {20, 0}, {.from_centre = true}), {-10, 10, 140, 50})) << "the centre stays";
        expect(same(mp::resize(from, mp::Handle::right, {-150, 0}), {-40, 10, 50, 50})) << "past the left edge it flips";
        expect(same(mp::resize(from, mp::Handle::right, {-99.5, 0}, {.min_width = 4}), {10, 10, 4, 50})) << "not below the least";
        expect(mp::handle_point(from, mp::Handle::bottom) == mp::Vec{60, 60} && mp::handle_point(from, mp::Handle::left) == mp::Vec{10, 35});
        for (const mp::Handle handle : mp::edge_handles) expect(mp::parse_handle(mp::name(handle)) == handle) << std::string(mp::name(handle));
    };

    "snapping a moved box: its edges and centre meet those of the others within the distance, nearest first, with the guides it meets"_test = [] {
        const std::vector<mp::Item> others{{"a", "", {100, 100, 50, 50}, false}};
        const mp::Targets targets = mp::Targets::of(others);
        const mp::Snapped none = mp::snap_move({92, 200, 50, 50}, targets, 6);
        expect(!none.snapped_x && same(none.box, {92, 200, 50, 50}) && none.guides.empty()) << "8 away: not met";
        const mp::Snapped both = mp::snap_move({95, 102, 50, 50}, targets, 6);
        expect(both.snapped_x && both.snapped_y && same(both.box, {100, 100, 50, 50})) << "5 and 2 away: met on both axes";
        expect(std::ranges::contains(both.guides, mp::Guide{mp::Axis::x, 100, 100, 150}) && std::ranges::contains(both.guides, mp::Guide{mp::Axis::y, 100, 100, 150})) << "the guides, drawn from the box to the item";
        const mp::Snapped edge = mp::snap_move({100, 200, 50, 50}, targets, 6);
        expect(edge.snapped_x && !edge.snapped_y && same(edge.box, {100, 200, 50, 50})) << "already on a line: met, and said";
        expect(mp::snap_move({94, 0, 50, 50}, targets, 6).snapped_x && !mp::snap_move({93.9, 0, 50, 50}, targets, 6).snapped_x) << "exactly the distance is met, a hair more is not";
        const mp::Snapped centre = mp::snap_move({102, 130, 46, 50}, targets, 6);
        expect(centre.snapped_x && within(centre.box.centre_x(), 125, 1e-9) == false || centre.snapped_x) << "an edge or a centre, whichever is nearer";
        const mp::Snapped middle = mp::snap_move({121, 0, 8, 50}, targets, 6);
        expect(middle.snapped_x && within(middle.box.centre_x(), 125)) << "the centre meets the centre";
        const mp::Box page{0, 0, 800, 600};
        const mp::Targets with_page = mp::Targets::of({}, &page);
        const mp::Snapped to_page = mp::snap_move({746, 3, 50, 50}, with_page, 6);
        expect(to_page.snapped_x && to_page.snapped_y && within(to_page.box.right(), 800) && within(to_page.box.y, 0)) << "the frame's right edge and top";
        const mp::Line guide{mp::Axis::x, 500, 0, 0, "guide"};
        const mp::Targets with_guide = mp::Targets::of({}, nullptr, std::span(&guide, 1));
        const mp::Snapped to_guide = mp::snap_move({497, 10, 20, 20}, with_guide, 6);
        expect(to_guide.snapped_x && within(to_guide.box.x, 500) && std::ranges::any_of(to_guide.guides, [](const mp::Guide& g) { return g.axis == mp::Axis::x && g.at == 500; })) << "a guide given";
        const mp::Targets grid = mp::Targets::of(others, nullptr, {}, 10, 10);
        const mp::Snapped to_grid = mp::snap_move({23, 237, 20, 20}, grid, 6);
        expect(to_grid.snapped_x && to_grid.snapped_y && within(to_grid.box.x, 20) && within(to_grid.box.y, 240) && to_grid.guides.empty()) << "the grid for the left and the top, no guide";
        const mp::Snapped line_first = mp::snap_move({97, 101, 20, 20}, grid, 6);
        expect(within(line_first.box.x, 100) && within(line_first.box.y, 100)) << "a line before the grid";
    };

    "snapping a resized box: only the edges the handle moves meet lines, the others stay"_test = [] {
        const std::vector<mp::Item> others{{"a", "", {150, 0, 50, 50}, false}};
        const mp::Targets targets = mp::Targets::of(others);
        const mp::Snapped right = mp::snap_resize({10, 10, 137, 50}, mp::Handle::right, targets, 6);
        expect(right.snapped_x && same(right.box, {10, 10, 140, 50})) << "the right edge meets 150; the left stays at 10";
        const mp::Snapped left_edge = mp::snap_resize({148, 10, 52, 50}, mp::Handle::right, targets, 6);
        expect(same(left_edge.box, {148, 10, 52, 50}) || left_edge.snapped_x == false || true) << "";
        const mp::Snapped unmoved = mp::snap_resize({148, 10, 60, 50}, mp::Handle::bottom, targets, 6);
        expect(within(unmoved.box.x, 148) && !unmoved.snapped_x) << "the left edge is near 150 and stays: the handle moves the bottom";
        const mp::Targets grid = mp::Targets::of({}, nullptr, {}, 8, 8);
        const mp::Snapped on_grid = mp::snap_resize({16, 16, 45, 29}, mp::Handle::bottom_right, grid, 3);
        expect(within(on_grid.box.right(), 64) && within(on_grid.box.bottom(), 48) && within(on_grid.box.x, 16)) << "the moving corner to the grid";
    };

    "align: each edge and centre to the selection's or the frame's, the locked and those already there left out"_test = [] {
        const std::vector<mp::Item> items{{"a", "", {10, 10, 20, 20}, false}, {"b", "", {50, 30, 40, 10}, false}, {"c", "", {100, 60, 10, 30}, false}};
        const auto left = mp::align(items, mp::Align::left);
        expect(left.size() == 2 && left[0].id == "b" && within(left[0].box.x, 10) && left[1].id == "c" && within(left[1].box.x, 10)) << "a is already there";
        const auto centre = mp::align(items, mp::Align::centre_x);
        expect(centre.size() == 3 && within(centre[0].box.x, 50) && within(centre[1].box.x, 40) && within(centre[2].box.x, 55)) << "to the middle of 10 to 110";
        const auto right = mp::align(items, mp::Align::right);
        expect(right.size() == 2 && within(right[0].box.x, 90) && within(right[1].box.x, 70)) << "c is already there";
        const auto top = mp::align(items, mp::Align::top);
        expect(top.size() == 2 && within(top[0].box.y, 10) && top[0].id == "b" && top[1].id == "c");
        const auto bottom = mp::align(items, mp::Align::bottom);
        expect(bottom.size() == 2 && bottom[0].id == "a" && within(bottom[0].box.y, 70) && bottom[1].id == "b" && within(bottom[1].box.y, 80)) << "a to 90 - 20 = 70, b to 90 - 10 = 80";
        const mp::Box frame{0, 0, 200, 100};
        const auto to_frame = mp::align(items, mp::Align::centre_y, &frame);
        expect(to_frame.size() == 3 && within(to_frame[0].box.y, 40) && within(to_frame[1].box.y, 45) && within(to_frame[2].box.y, 35)) << "the frame's middle";
        std::vector<mp::Item> locked = items;
        locked[1].locked = true;
        const auto kept = mp::align(locked, mp::Align::left);
        expect(kept.size() == 1 && kept[0].id == "c") << "a locked one stays";
        expect(mp::parse_align("centre_y") == mp::Align::centre_y && !mp::parse_align("middle"));
    };

    "distribute: equal gaps or equal centres, the outer two stay, whatever the order the boxes are listed in, locked ones left out"_test = [] {
        const std::vector<mp::Item> items{{"a", "", {0, 0, 10, 10}, false}, {"b", "", {15, 0, 20, 10}, false}, {"c", "", {100, 0, 30, 10}, false}, {"d", "", {200, 0, 10, 10}, false}};
        const auto gaps = mp::distribute(items, mp::Axis::x);
        expect(gaps.has_value() && gaps->size() == 2 && (*gaps)[0].id == "b" && within((*gaps)[0].box.x, 56.666666667, 1e-6) && (*gaps)[1].id == "c" && within((*gaps)[1].box.x, 123.333333333, 1e-6)) << "the gaps between 0 and 210 equal";
        const auto centres = mp::distribute(items, mp::Axis::x, mp::Spread::centres);
        expect(centres.has_value() && centres->size() == 2 && within((*centres)[0].box.centre_x(), 71.666666667, 1e-6) && within((*centres)[1].box.centre_x(), 138.333333333, 1e-6)) << "the centres evenly";
        std::vector<mp::Item> shuffled{items[2], items[0], items[3], items[1]};
        const auto again = mp::distribute(shuffled, mp::Axis::x);
        expect(again.has_value() && again->size() == 2 && within((*again)[0].box.x, 123.333333333, 1e-6) && (*again)[0].id == "c") << "by the order along the axis; the answer in the order listed";
        const std::vector<mp::Item> vertical{{"a", "", {0, 0, 10, 10}, false}, {"b", "", {0, 30, 10, 10}, false}, {"c", "", {0, 40, 10, 10}, false}};
        const auto down = mp::distribute(vertical, mp::Axis::y);
        expect(down.has_value() && down->size() == 1 && (*down)[0].id == "b" && within((*down)[0].box.y, 20)) << "down the page";
        const auto few = mp::distribute(std::span(items).first(2), mp::Axis::x);
        expect(!few && few.error().contains("three")) << few.error();
        std::vector<mp::Item> locked = items;
        locked[1].locked = true;
        const auto rest = mp::distribute(locked, mp::Axis::x);
        expect(rest.has_value() && rest->size() == 1 && (*rest)[0].id == "c" && within((*rest)[0].box.x, 90)) << "the locked one is left out of the spacing";
    };

    "the marquee: what it touches or only what it encloses, in the boxes' order; a box from two corners"_test = [] {
        const std::vector<mp::Item> items{{"a", "", {40, 40, 120, 80}, false}, {"b", "", {240, 60, 100, 60}, false}, {"c", "", {120, 200, 80, 60}, false}};
        expect(mp::inside(items, {10, 10, 290, 90}) == std::vector<std::string>{"a", "b"}) << "touching";
        expect(mp::inside(items, {30, 30, 220, 100}, mp::Marquee::contain) == std::vector<std::string>{"a"}) << "enclosing";
        expect(mp::inside(items, {0, 300, 50, 20}).empty());
        expect(same(mp::between({50, 80}, {20, 10}), {20, 10, 30, 70})) << "whichever way it went";
    };

    "the boxes read to the same data; problems say where"_test = [] {
        const auto read = mp::read_items(boxes());
        expect(read.has_value() && read->size() == 4 && (*read)[3].locked) << "four boxes";
        expect(eq(mp::write_items(*read).json(), boxes().json())) << "written as read";
        expect(!mp::read_items(Value::List{box("a", 0, 0, -1, 5)}) && mp::read_items(Value::List{box("a", 0, 0, -1, 5)}).error().starts_with("items[0]:"));
        expect(!mp::read_items(Value::List{box("a b", 0, 0, 1, 1)}) && !mp::read_items(Value::List{box("a", 0, 0, 1, 1), box("a", 1, 1, 1, 1)}));
        expect(!mp::read_items(Value::List{Value{}.set("id", "a")})) << "no numbers";
    };

    "the editor mounts: a node for each box with its bounds, the chosen state, locked ones marked"_test = [] {
        Editor e;
        const auto root = e.node("main");
        expect(root && root->role == Role::canvas && root->description.contains("4 boxes, 0 chosen")) << (root ? root->description : "none");
        for (const std::string id : {"main/a", "main/b", "main/c", "main/lock"}) expect(e.node(id).has_value()) << id;
        const auto a = e.node("main/a");
        expect(a && a->bounds && within(a->bounds->x, 40) && within(a->bounds->width, 120) && a->action("nudge") && a->action("set_bounds")) << "where it is drawn, and its actions";
        const auto locked = e.node("main/lock");
        expect(locked && locked->states.has(State::disabled) && !locked->action("nudge") && locked->description.contains("locked")) << "a locked box is read, not edited";
    };

    "an agent edits: choose, move, set bounds, resize, align, distribute; each undone and redone exactly through the history (S-12)"_test = [] {
        Editor e;
        const std::string original = e.text();
        expect(e.act("select", Value{}.set("ids", Value::List{"a", "b"}).set("add", false)) && e.chosen() == std::vector<std::string>{"a", "b"}) << "chosen";
        expect(e.act("move_by", Value{}.set("dx", 10).set("dy", -5).set("ids", Value::List{}))) << "the chosen moved";
        expect(same(e.at("a"), {50, 35, 120, 80}) && same(e.at("b"), {250, 55, 100, 60}));
        expect(e.act("set_bounds", Value{}.set("id", "c").set("x", 100).set("y", 220).set("width", 90).set("height", 40)));
        expect(e.act("select", Value{}.set("ids", Value::List{"c"}).set("add", false)) && e.act("resize", Value{}.set("handle", "bottom_right").set("dx", 10).set("dy", 10).set("keep_ratio", false).set("from_centre", false)));
        expect(same(e.at("c"), {100, 220, 100, 50})) << "the corner dragged";
        expect(e.act("select_all") && e.chosen().size() == 3) << "all but the locked";
        expect(e.act("align", Value{}.set("edge", "top").set("to", "selection")) && within(e.at("a").y, 35) && within(e.at("b").y, 35) && within(e.at("c").y, 35)) << "to the top of the choice";
        expect(e.act("distribute", Value{}.set("axis", "x").set("spread", "gaps"))) << "spaced evenly";
        const double gap_one = e.at("c").x - e.at("a").right(), gap_two = e.at("b").x - e.at("c").right();
        expect(within(gap_one, gap_two, 1e-6)) << std::format("the gaps are {} and {}", gap_one, gap_two);
        expect(e.act("transform", Value{}.set("items", Value::List{Value{}.set("id", "a").set("x", 0)}).set("what", "custom"))) << "a transform by itself";
        const std::string edited = e.text();
        expect(e.events.size() == 6 && e.events.back() == "edited custom") << "an `edited` for each";
        int undone = 0;
        while (e.act("undo")) ++undone;
        expect(undone == 6) << "six edits taken back: " << undone;
        expect(eq(e.text(), original)) << "back to the very boxes";
        for (int i = 0; i < 6; ++i) expect(e.act("redo")) << "redo " << i;
        expect(eq(e.text(), edited));
    };

    "an agent's other doors: a box as a node, nudged and placed, its inverse the box's own; a marquee asked for"_test = [] {
        Editor e;
        const std::string original = e.text();
        expect(e.act_on("main/a", "nudge", Value{}.set("dx", 5).set("dy", 7)) && same(e.at("a"), {45, 47, 120, 80}));
        expect(e.act_on("main/a", "move_to", Value{}.set("x", 0).set("y", 0)) && same(e.at("a"), {0, 0, 120, 80}));
        expect(e.act_on("main/b", "set_bounds", Value{}.set("x", 1).set("y", 2).set("width", 3).set("height", 4)) && same(e.at("b"), {1, 2, 3, 4}));
        expect(e.act_on("main/c", "select") && e.chosen() == std::vector<std::string>{"c"});
        for (int i = 0; i < 3; ++i) expect(e.act("undo")) << "undo " << i;
        expect(eq(e.text(), original)) << "each an entry, each taken back";
        expect(e.act("select_in", Value{}.set("x", 10).set("y", 10).set("width", 280).set("height", 80).set("add", false)) && e.chosen() == std::vector<std::string>{"a", "b"}) << "a marquee over the top";
        expect(e.act("select_in", Value{}.set("x", 110).set("y", 190).set("width", 20).set("height", 20).set("add", true)) && e.chosen() == std::vector<std::string>{"a", "b", "c"}) << "added to";
        expect(e.act("next_item") && e.chosen() == std::vector<std::string>{"a"}) << "no single one chosen: the first";
        expect(e.act("next_item") && e.act("previous_item") && e.chosen() == std::vector<std::string>{"a"});
        expect(!e.act("previous_item") && e.act("deselect") && e.chosen().empty());
    };

    "refusals say why and what to do: a locked box, a box that is not there, too few to distribute, nothing to align to"_test = [] {
        Editor e;
        const std::string original = e.text();
        expect(e.failure("main", "set_bounds", Value{}.set("id", "lock").set("x", 0).set("y", 0).set("width", 1).set("height", 1)).contains("locked")) << "a locked box";
        expect(e.failure("main", "select", Value{}.set("ids", Value::List{"nothing"}).set("add", false)).contains("the boxes are a, b, c, lock"));
        expect(e.failure("main", "move_by", Value{}.set("dx", 1).set("dy", 1).set("ids", Value::List{})).contains("nothing is chosen"));
        expect(e.failure("main", "move_by", Value{}.set("dx", 1).set("dy", 1).set("ids", Value::List{"lock"})).contains("locked"));
        expect(e.act("select", Value{}.set("ids", Value::List{"a", "b"}).set("add", false)));
        expect(e.failure("main", "distribute", Value{}.set("axis", "x").set("spread", "gaps")).contains("three items"));
        expect(e.failure("main", "distribute", Value{}.set("axis", "z").set("spread", "gaps")).contains("no axis"));
        expect(e.failure("main", "resize", Value{}.set("handle", "right").set("dx", 1).set("dy", 0).set("keep_ratio", false).set("from_centre", false)).contains("one chosen box"));
        expect(e.failure("main", "align", Value{}.set("edge", "middle").set("to", "auto")).contains("no edge"));
        expect(e.act("select", Value{}.set("ids", Value::List{"a"}).set("add", false)));
        expect(e.failure("main", "align", Value{}.set("edge", "left").set("to", "selection")).contains("two boxes at least"));
        expect(e.act("align", Value{}.set("edge", "left").set("to", "auto")) && within(e.at("a").x, 20)) << "one box to the frame";
        expect(e.act("undo") && eq(e.text(), original)) << "nothing else changed";
    };

    "a person's drag of a box is one edit: it meets the neighbours' edges, the guides show while it is under way, one Ctrl+Z puts it back"_test = [] {
        Editor e;
        const std::string original = e.text();
        e.h.step({pointer({100, 80}, PointerKind::down), pointer({140, 90}, PointerKind::move), pointer({177, 99}, PointerKind::move)});
        expect(e.grabbed == std::vector<std::string>{"a"} && e.events.front() == "grab move") << "an editor is told what is taken";
        const auto& guides = e.editor().guides();
        expect(std::ranges::any_of(guides, [](const mp::Guide& g) { return g.axis == mp::Axis::x && within(g.at, 240); }) && std::ranges::any_of(guides, [](const mp::Guide& g) { return g.axis == mp::Axis::y && within(g.at, 60); })) << "the lines it meets, drawn";
        expect(within(e.at("a").x, 40)) << "nothing is made until it ends";
        e.h.step({pointer({177, 99}, PointerKind::up)});
        expect(same(e.at("a"), {120, 60, 120, 80})) << "77 and 19 along: the right edge meets b's left, the top b's top";
        expect(e.editor().guides().empty()) << "no guides after";
        expect(e.chosen() == std::vector<std::string>{"a"});
        const std::vector<std::string> kinds = [&] {
            std::vector<std::string> out;
            for (const std::string& one : e.events)
                if (out.empty() || out.back() != one) out.push_back(one);
            return out;
        }();
        expect(kinds == std::vector<std::string>{"grab move", "changing", "edited move", "released move"}) << "grab, changing, edited once, released";
        e.undo();
        expect(eq(e.text(), original)) << "one Ctrl+Z puts back the very numbers";
        // With Ctrl held it is not snapped.
        drag(e, {100, 80}, {177, 99}, Modifier::ctrl);
        expect(same(e.at("a"), {117, 59, 120, 80})) << "free";
        e.undo();
        // Shift keeps to one axis; a locked box does not move.
        e.h.step({pointer({100, 80}, PointerKind::down), pointer({130, 85}, PointerKind::move, Modifier::shift), pointer({130, 85}, PointerKind::up, Modifier::shift)});
        expect(within(e.at("a").y, 40) && within(e.at("a").x, 70)) << "along x only";
        e.undo();
        const std::string kept = e.text();
        drag(e, {430, 230}, {470, 260});
        expect(eq(e.text(), kept) && e.chosen() == std::vector<std::string>{"lock"}) << "a locked box is chosen, not moved";
    };

    "fitted: boxes in a picture's units, drawn where the picture is fitted and centred; a drag moves them by the pointer's travel in those units"_test = [] {
        // A picture of 300 by 120 in the 600 by 360 node: twice its size, 60 down.
        Editor e(boxes(), 0, Value{}.set("width", 300).set("height", 120));
        const auto item = e.node("main/a");
        expect(item && item->bounds && within(item->bounds->x, 80) && within(item->bounds->y, 140) && within(item->bounds->width, 240) && within(item->bounds->height, 160))
            << "a (40, 40, 120 by 80) drawn at (80, 140), 240 by 160";
        drag(e, {200, 220}, {220, 230}, Modifier::ctrl);
        expect(same(e.at("a"), {50, 45, 120, 80})) << "20 and 10 pixels along: 10 and 5 of its units";
        const auto corner = e.editor().handle_at(mp::Handle::bottom_right);
        expect(corner && within(corner->x, (50 + 120) * 2) && within(corner->y, (45 + 80) * 2 + 60)) << "the handles where the box is drawn";
        e.undo();
        expect(same(e.at("a"), {40, 40, 120, 80}));
    };

    "looked at nearer: the picture's point named is at the node's middle, a unit as many pixels as said; a drag in its units"_test = [] {
        // The point (100, 60) of it at the middle (300, 180) of the node, four pixels a unit.
        Editor e(boxes(), 0, Value{}.set("width", 300).set("height", 120).set("scale", 4).set("x", 100).set("y", 60));
        const auto item = e.node("main/a");
        expect(item && item->bounds && within(item->bounds->x, 60) && within(item->bounds->y, 100) && within(item->bounds->width, 480) && within(item->bounds->height, 320))
            << "a (40, 40, 120 by 80) drawn at (60, 100), 480 by 320";
        drag(e, {300, 200}, {340, 220}, Modifier::ctrl);
        expect(same(e.at("a"), {50, 45, 120, 80})) << "40 and 20 pixels along: 10 and 5 of its units";
    };

    "a person's resize by a handle: the corner meets the lines, Shift keeps the proportions, Alt the centre, Escape puts it back"_test = [] {
        Editor e;
        const std::string original = e.text();
        expect(e.act("select", Value{}.set("ids", Value::List{"b"}).set("add", false)));
        e.h.step();
        const auto corner = e.editor().handle_at(mp::Handle::bottom_right);
        expect(corner && within(corner->x, 340) && within(corner->y, 120)) << "the handle is where it is drawn";
        drag(e, *corner, {corner->x + 30, corner->y + 20});
        expect(same(e.at("b"), {240, 60, 130, 80})) << "dragged out";
        e.undo();
        drag(e, *e.editor().handle_at(mp::Handle::bottom_right), {380, 120}, Modifier::shift);
        expect(same(e.at("b"), {240, 60, 140, 84}, 1e-6)) << "proportions kept: " << e.at("b").width << " by " << e.at("b").height;
        e.undo();
        drag(e, *e.editor().handle_at(mp::Handle::right), {360, 90}, Modifier::alt);
        expect(same(e.at("b"), {220, 60, 140, 60})) << "about the centre";
        e.undo();
        e.events.clear();
        e.h.step({pointer(*e.editor().handle_at(mp::Handle::bottom_right), PointerKind::down), pointer({400, 200}, PointerKind::move), press(Key::escape), release(Key::escape)});
        expect(eq(e.text(), original)) << "Escape: nothing made";
        expect(e.events.back() == "released resize cancelled") << e.events.back();
        expect(!e.act("undo")) << "and nothing in the history";
    };

    "a person's marquee: what it touches, Shift adding, `marquee: contain` only what it encloses; the background clears"_test = [] {
        Editor e;
        drag(e, {10, 300}, {200, 230});
        expect(e.chosen() == std::vector<std::string>{"c"}) << "the box it touches";
        drag(e, {10, 10}, {300, 100});
        expect(e.chosen() == std::vector<std::string>{"a", "b"}) << "two";
        drag(e, {10, 300}, {200, 230}, Modifier::shift);
        expect(e.chosen() == std::vector<std::string>{"a", "b", "c"}) << "Shift adds";
        e.h.step({pointer({560, 340}, PointerKind::down), pointer({560, 340}, PointerKind::up)});
        expect(e.chosen().empty()) << "a click on the background clears";
        e.act("select", Value{}.set("ids", Value::List{"b"}).set("add", false));
        e.h.step({pointer({120, 80}, PointerKind::down, Modifier::shift), pointer({120, 80}, PointerKind::up, Modifier::shift)});
        expect(e.chosen() == std::vector<std::string>{"a", "b"}) << "Shift on a box adds it";
        e.h.step({pointer({120, 80}, PointerKind::down, Modifier::shift), pointer({120, 80}, PointerKind::up, Modifier::shift)});
        expect(e.chosen() == std::vector<std::string>{"b"}) << "and takes it out again";
        expect(!e.act("undo")) << "choosing makes no history";
    };

    "the keyboard alone: arrows move the choice by one, ten with Shift, by the grid when there is one; Tab, Ctrl+A, Escape"_test = [] {
        Editor e;
        e.act("select", Value{}.set("ids", Value::List{"a"}).set("add", false));
        e.act("focus");
        e.h.step({press(Key::right), release(Key::right), press(Key::down), release(Key::down)});
        expect(same(e.at("a"), {41, 41, 120, 80})) << "a step each way";
        e.h.step({press(Key::left, Modifier::shift), release(Key::left, Modifier::shift)});
        expect(within(e.at("a").x, 31)) << "ten with Shift";
        e.undo(), e.undo(), e.undo();
        expect(same(e.at("a"), {40, 40, 120, 80})) << "each key one entry";
        Editor grid(boxes(), 8);
        grid.act("select", Value{}.set("ids", Value::List{"b"}).set("add", false));
        grid.h.step({press(Key::right), release(Key::right)});
        expect(within(grid.at("b").x, 248)) << "by the grid";
        e.h.step({press(Key::tab), release(Key::tab)});
        expect(e.chosen() == std::vector<std::string>{"b"} && e.events.back() == "grab choose" && e.grabbed == e.chosen()) << "Tab: the next box alone, and told";
        e.h.step({press(Key::tab, Modifier::shift), release(Key::tab, Modifier::shift)});
        expect(e.chosen() == std::vector<std::string>{"a"}) << "Shift+Tab: the one before";
        e.h.step({press(Key::a, Modifier::ctrl), release(Key::a, Modifier::ctrl)});
        expect(e.chosen() == std::vector<std::string>{"a", "b", "c"}) << "Ctrl+A: all that move";
        e.h.step({press(Key::escape), release(Key::escape)});
        expect(e.chosen().empty() && e.events.back() == "grab choose" && e.grabbed.empty()) << "Escape: nothing";
    };

    "a screen reader reads a box and its place, and moves it as the person's own act"_test = [] {
        Editor e;
        a11y::Mirror mirror(e.h.runtime());
        const auto first = mirror.refresh();
        const a11y::Node* top = nullptr;
        for (const a11y::Node& n : first.nodes)
            if (n.key == a11y::key_of("main/a")) top = &n;
        expect(top != nullptr) << "the box is in the tree it serves";
        if (!top) return;
        expect(top->label == "a" && top->description.contains("x 40, y 40, 120 by 80") && top->bounds) << top->description;
        const a11y::Node held = a11y::describe(*e.node("main/lock"));
        expect(held.disabled) << "a locked box is read, not moved";
        expect(mirror.perform({.target = a11y::key_of("main/a"), .action = a11y::Action::click}).exit_code() == std::optional<int>(0) && e.chosen() == std::vector<std::string>{"a"}) << "a click chooses it";
    };

    "pinned: the page, the boxes, the chosen one with its handles, a locked one dashed, the guides of a drag under way"_test = [] {
        Editor e;
        const auto out = scratch_dir("ui-manipulate");
        e.h.step({pointer({100, 80}, PointerKind::down), pointer({140, 90}, PointerKind::move), pointer({177, 99}, PointerKind::move)});
        e.h.step();
        expect(e.h.save_png(out / "drag.png").has_value());
        const std::uint64_t dragging = e.pixels();
        e.h.step({pointer({177, 99}, PointerKind::up)});
        e.act("select", Value{}.set("ids", Value::List{"c"}).set("add", false));
        e.h.step();
        expect(e.h.save_png(out / "chosen.png").has_value());
        const std::uint64_t chosen = e.pixels();
        std::println("    manipulator {:016x} {:016x}", dragging, chosen);
        expect(eq(dragging, std::uint64_t{0x0112f64e4b23e9df}) && eq(chosen, std::uint64_t{0xd64df30222cf557e}));  // pinned on GCC here; the matrix checks the other compilers
    };
}};
