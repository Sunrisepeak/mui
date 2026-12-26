// The dope sheet as a person and an agent meet it: rows of keys read and written as they came; keys chosen by
// address, by a box and by clicks; the chosen keys moved together and their times scaled, each row kept in order and
// each key's other members carried along; every gesture one entry of the history, undone exactly; a screen reader's
// reading of every key; the same pixels on every platform.
import std;
import mlibs.text.harfbuzz;

import omui.ui.timeline;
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
    static mlibs::text::FontCollection collection = [] {
        mlibs::text::FontCollection made{mlibs::text::harfbuzz::shaper()};
        (void)made.add_defaults();
        return made;
    }();
    return collection;
}

Value key(double at, double value, std::string_view ease = {}) {
    Value one;
    one.set("at", at).set("value", value);
    if (!ease.empty()) one.set("ease", std::string(ease));
    return one;
}

// A clip's opacity and x, and a locked background: 160 pixels a second from x = 132 in a 772-pixel window.
Value rows() {
    return Value::List{
        Value{}.set("id", "opacity").set("name", "Opacity").set("keys", Value::List{key(0, 0), key(0.5, 1, "out_cubic"), key(2, 1)}),
        Value{}.set("id", "x").set("keys", Value::List{key(0.5, 0), key(1.5, 100)}),
        Value{}.set("id", "bg").set("name", "Background").set("locked", true).set("keys", Value::List{key(1, 0)}),
    };
}

struct Sheet {
    Headless                 h;
    std::vector<std::string> edits;  // what `edited` told
    int                      changing = 0;
    explicit Sheet(Value given = rows(), bool disabled = false) : h([] {
        HeadlessOptions options;
        options.size = {772, 104};
        options.fonts = &fonts();
        return options;
    }()) {
        // Its own history (S-12): undo and redo are its actions, Ctrl+Z inside it undoes its edits.
        Element e = dope_sheet({.id = "keys", .disabled = disabled, .rows = std::move(given)}).prop("undo_scope", Source{Value(true), {}, {}});
        e.on("edited", [this](const Value& args) { edits.emplace_back(args.get("what")->as_string()); });
        e.on("changing", [this](const Value&) { ++changing; });
        h.mount("main", std::move(e));
        h.step();
    }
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
    bool act(std::string_view path, std::string_view action, Value args = {}) { return failure(path, action, std::move(args)).empty(); }
    bool act(std::string_view action, Value args = {}) { return act("main", action, std::move(args)); }
    DopeSheet& sheet() { return *h.runtime().component<DopeSheet>(h.runtime().find("main")); }
    std::string text() { return sheet().props.rows.json(); }
    std::optional<spec::SemanticNode> node(std::string_view id) {
        for (const auto& n : h.tree().snapshot({}).nodes)
            if (n.id == id) return n;
        return std::nullopt;
    }
    double at(std::string_view row, std::size_t index) {
        for (const auto& one : sheet().model())
            if (one.id == row) return one.keys.at(index).at;
        throw std::runtime_error("no such row");
    }
    std::vector<std::string> chosen() {
        std::vector<std::string> out;
        for (const auto& address : sheet().chosen()) out.push_back(dope::address_of(address));
        return out;
    }
    Point of(std::string_view address) { return *sheet().position_of(address); }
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

// A press, a few moves and a release: one gesture.
void drag(Sheet& s, Point from, Point to, Modifiers mods = {}) {
    std::vector<InputEvent> events{pointer(from, PointerKind::down, mods)};
    for (int step = 1; step <= 4; ++step) {
        const float part = static_cast<float>(step) / 4;
        events.emplace_back(pointer({from.x + (to.x - from.x) * part, from.y + (to.y - from.y) * part}, PointerKind::move, mods));
    }
    events.emplace_back(pointer(to, PointerKind::up, mods));
    s.h.step(std::move(events));
}

bool close_to(double a, double b, double within = 1e-9) { return std::abs(a - b) <= within; }

}  // namespace

UTest cases{"ui.timeline.dope", [] {

    "rows read and written as they came; what is wrong is said at its place"_test = [] {
        const auto read = dope::read(rows());
        expect(read.has_value() && read->size() == 3 && (*read)[2].locked) << "three rows, the last locked";
        expect(eq(dope::write(*read).json(), rows().json())) << "written back to the byte, each key's value and ease with it";
        const auto said = [](Value given) {
            const auto made = dope::read(given);
            return made ? std::string("read") : made.error();
        };
        expect(said(Value::List{Value{}.set("keys", Value::List{})}).starts_with("rows[0].id:")) << "a row without an id";
        expect(said(Value::List{Value{}.set("id", "a"), Value{}.set("id", "a")}).contains("named twice")) << "an id twice";
        expect(said(Value::List{Value{}.set("id", "a").set("keys", Value::List{key(-1, 0)})}).starts_with("rows[0].keys[0].at:")) << "a time before 0";
        expect(said(Value::List{Value{}.set("id", "a").set("keys", Value::List{key(1, 0), key(0.5, 0)})}).contains("in time order")) << "keys out of order";
        expect(dope::parse_address("opacity.k12") == dope::Address{"opacity", 12} && !dope::parse_address("opacity.kx") && !dope::parse_address(".k1"));
        // Mounted: what an agent sees, and a value that does not read told to it.
        Sheet s;
        const auto root = s.node("main");
        expect(root && root->role == Role::canvas && root->description.contains("3 rows, 6 keys, 0 chosen")) << (root ? root->description : "none");
        expect(root && eq(root->value.get("rows")->json(), rows().json()));
        Sheet bad(Value::List{Value{}.set("id", "a").set("keys", Value::List{key(1, 0), key(0.5, 0)})});
        expect(bad.node("main")->description.contains("rows[0].keys[1].at")) << bad.node("main")->description;
    };

    "an agent chooses keys by a box, moves them together and scales their times; each edit undone and redone exactly"_test = [] {
        Sheet s;
        const std::string original = s.text();
        expect(s.act("select_box", Value{}.set("from", 0.4).set("to", 1.6).set("first_row", 0).set("last_row", 2)));
        expect(eq(s.chosen(), std::vector<std::string>{"opacity.k1", "x.k0", "x.k1"})) << "the locked row's key left out";
        expect(s.act("move_keys", Value{}.set("by", 0.5)));
        expect(close_to(s.at("opacity", 1), 1.0) && close_to(s.at("x", 0), 1.0) && close_to(s.at("x", 1), 2.0) && close_to(s.at("bg", 0), 1.0)) << "moved together; the locked key stays";
        expect(eq(std::string(s.sheet().model()[0].keys[1].rest.get("ease")->as_string()), std::string("out_cubic"))) << "its ease rides along";
        expect(s.act("scale_keys", Value{}.set("factor", 2.0).set("about", 1.0)));
        expect(close_to(s.at("opacity", 1), 1.0) && close_to(s.at("x", 0), 1.0) && close_to(s.at("x", 1), 3.0)) << "twice as long about the earliest";
        expect(eq(s.edits, std::vector<std::string>{"move_keys", "scale_keys"}));
        const std::string edited = s.text();
        expect(s.act("undo") && s.act("undo") && eq(s.text(), original)) << "two undos: the very numbers";
        expect(eq(s.chosen(), std::vector<std::string>{"opacity.k1", "x.k0", "x.k1"})) << "and the choice with them";
        expect(s.act("redo") && s.act("redo") && eq(s.text(), edited));
        // Past a neighbour: the key chosen follows itself to its new place in the row.
        expect(s.act("select", Value{}.set("items", Value::List{Value("opacity.k0")})) && s.act("move_keys", Value{}.set("by", 2.5)));
        expect(eq(s.chosen(), std::vector<std::string>{"opacity.k2"}) && close_to(s.at("opacity", 2), 2.5)) << "the first key now the last";
        // As a block: it stops at 0 rather than squeezing its earliest key.
        expect(s.act("select_all") && s.act("move_keys", Value{}.set("by", -10.0)));
        expect(close_to(s.at("opacity", 0), 0.0) && close_to(s.at("x", 1), 2.0)) << "the earliest at 0, the rest a block with it";
        // What an agent is told when it cannot.
        expect(s.act("deselect") && s.failure("main", "move_keys", Value{}.set("by", 1.0)).contains("select")) << "nothing chosen: the way out named";
        expect(s.act("select_all") && s.failure("main", "scale_keys", Value{}.set("factor", 0.0).set("about", 0.0)).contains("above 0"));
        Sheet shown(rows(), true);
        const std::string refused = shown.failure("main", "move_keys", Value{}.set("by", 1.0));
        expect(refused.contains("disabled")) << "disabled: shown, not edited: " << refused;
    };

    "a person: a click chooses a key, Shift adds one, a drag moves the chosen keys together by whole frames, Ctrl+Z takes it back"_test = [] {
        Sheet s;
        const std::string original = s.text();
        s.h.step({pointer(s.of("opacity.k1"), PointerKind::down), pointer(s.of("opacity.k1"), PointerKind::up)});
        s.h.step({pointer(s.of("x.k1"), PointerKind::down, Modifier::shift), pointer(s.of("x.k1"), PointerKind::up, Modifier::shift)});
        expect(eq(s.chosen(), std::vector<std::string>{"opacity.k1", "x.k1"}));
        // Half a second and a pixel more (160 pixels a second): the nearest frame, 0.5 s.
        const Point from = s.of("opacity.k1");
        drag(s, from, {from.x + 81, from.y + 2});
        expect(close_to(s.at("opacity", 1), 1.0) && close_to(s.at("x", 1), 2.0) && close_to(s.at("x", 0), 0.5)) << std::format("{} {}", s.at("opacity", 1), s.at("x", 1));
        expect(s.changing >= 1 && eq(s.edits, std::vector<std::string>{"move_keys"})) << "`changing` while it went, one edit at its end";
        s.h.step({press(Key::z, Modifier::ctrl), release(Key::z, Modifier::ctrl)});
        expect(eq(s.text(), original)) << "one Ctrl+Z: the gesture was one entry of the history";
        // With Ctrl held it is free of the frames; the arrows nudge a frame, Shift ten.
        drag(s, s.of("opacity.k1"), {s.of("opacity.k1").x + 7, s.of("opacity.k1").y}, Modifier::ctrl);
        expect(close_to(s.at("opacity", 1), 0.5 + 7.0 / 160, 1e-6)) << s.at("opacity", 1);
        s.h.step({press(Key::z, Modifier::ctrl), release(Key::z, Modifier::ctrl)});
        s.h.step({press(Key::right, Modifier::shift), release(Key::right, Modifier::shift), press(Key::left), release(Key::left)});
        expect(close_to(s.at("opacity", 1), 0.5 + 9.0 / 30, 1e-9) && close_to(s.at("x", 1), 1.5 + 9.0 / 30, 1e-9)) << "ten frames on, one back";
        // A locked row's key is chosen by no click and moves with no drag.
        const std::string before = s.text();
        drag(s, s.of("bg.k0"), {s.of("bg.k0").x + 80, s.of("bg.k0").y});
        expect(eq(s.text(), before) && s.chosen().empty());
    };

    "a box dragged over keys chooses them; Alt held while dragging scales their times about the earliest chosen key"_test = [] {
        Sheet s;
        const std::string original = s.text();
        // From 0.4 s on the opacity row to 1.6 s on the background's: the keys inside, the locked one left out.
        const float row = DopeSheet::row_height, top = DopeSheet::ruler;
        drag(s, {132 + 160 * 0.4f, top + row * 0.3f}, {132 + 160 * 1.6f, top + row * 2.5f});
        expect(eq(s.chosen(), std::vector<std::string>{"opacity.k1", "x.k0", "x.k1"})) << "chosen by the box";
        expect(s.edits.empty()) << "a choice is no edit";
        // x.k1 (1.5 s) dragged to 2.5 s with Alt: twice the length about 0.5 s.
        const Point held = s.of("x.k1");
        drag(s, held, {held.x + 160, held.y}, Modifier::alt);
        expect(close_to(s.at("opacity", 1), 0.5) && close_to(s.at("x", 0), 0.5) && close_to(s.at("x", 1), 2.5)) << std::format("{} {}", s.at("x", 0), s.at("x", 1));
        expect(eq(s.edits, std::vector<std::string>{"scale_keys"})) << "one edit";
        s.h.step({press(Key::z, Modifier::ctrl), release(Key::z, Modifier::ctrl)});
        expect(eq(s.text(), original));
        // Escape chooses nothing; Ctrl+A every key that is not locked.
        s.h.step({press(Key::escape), release(Key::escape)});
        expect(s.chosen().empty());
        s.h.step({press(Key::a, Modifier::ctrl), release(Key::a, Modifier::ctrl)});
        expect(eq(s.chosen().size(), std::size_t{5}));
    };

    "an agent's action on a key leaves what the person chose, which follows its own keys"_test = [] {
        Sheet s;
        s.h.step({pointer(s.of("opacity.k1"), PointerKind::down), pointer(s.of("opacity.k1"), PointerKind::up)});
        expect(eq(s.chosen(), std::vector<std::string>{"opacity.k1"}));
        expect(s.act("main/x.k0", "increment", Value{}));
        expect(close_to(s.at("x", 0), 0.5 + 1.0 / 30) && eq(s.chosen(), std::vector<std::string>{"opacity.k1"})) << "it moves the key it names";
        expect(!s.act("main/bg.k0", "nudge", Value{})) << "a locked row";
        expect(!s.act("main/x.k1", "set_value", Value{}.set("value", "soon")));
        expect(eq(s.chosen(), std::vector<std::string>{"opacity.k1"})) << "a refusal changes nothing chosen";
        // Moved past the person's key: theirs is still chosen, at the place it has now.
        expect(s.act("main/opacity.k0", "set_value", Value{}.set("value", 1.0)));
        expect(close_to(s.at("opacity", 0), 0.5) && close_to(s.at("opacity", 1), 1.0)) << std::format("{} {}", s.at("opacity", 0), s.at("opacity", 1));
        expect(eq(s.chosen(), std::vector<std::string>{"opacity.k0"}));
        expect(s.act("undo") && eq(s.chosen(), std::vector<std::string>{"opacity.k1"}) && close_to(s.at("opacity", 0), 0.0));
    };

    "a view and a rate no sheet can draw are brought into theirs"_test = [] {
        Sheet s;
        const NodeId main = s.h.runtime().find("main");
        s.h.runtime().set(main, "start", Value(-std::numeric_limits<double>::infinity()));
        s.h.runtime().set(main, "end", Value(std::numeric_limits<double>::infinity()));
        s.h.runtime().set(main, "rate", Value(1e300));
        (void)s.pixels();  // drawn: a frame that ends
        s.h.runtime().set(main, "start", Value(1e300));
        s.h.runtime().set(main, "end", Value(2e300));
        (void)s.pixels();
        expect(s.node("main").has_value());
    };

    "a screen reader reads every key as a slider of its time, steps it a frame and sets it; a locked key is read only"_test = [] {
        Sheet s;
        const auto item = s.node("main/opacity.k1");
        expect(item && item->role == Role::slider && item->name == "Opacity, key 2" && item->description.contains("0.500 s")) << (item ? item->name : "none");
        expect(item && item->bounds && close_to(item->bounds->x + item->bounds->width / 2, 132 + 80, 0.5)) << "where it is drawn";
        a11y::Mirror mirror(s.h.runtime());
        (void)mirror.refresh();
        expect(mirror.perform({.target = a11y::key_of("main/opacity.k1"), .action = a11y::Action::increment}).exit_code() == std::optional<int>(0));
        expect(close_to(s.at("opacity", 1), 0.5 + 1.0 / 30)) << "a frame on";
        expect(mirror.perform({.target = a11y::key_of("main/opacity.k1"), .action = a11y::Action::set_value, .number = 1.25}).exit_code() == std::optional<int>(0));
        expect(close_to(s.at("opacity", 1), 1.25)) << "set";
        const a11y::Node locked = a11y::describe(*s.node("main/bg.k0"));
        expect(locked.disabled && !locked.has(a11y::Action::increment)) << "read, not stepped";
        expect(s.act("undo") && s.act("undo") && eq(s.text(), rows().json())) << "each step an entry of the history";
    };

    "pinned: the ruler, three rows with their names, keys chosen and not, a locked row"_test = [] {
        Sheet s;
        expect(s.act("select", Value{}.set("items", Value::List{Value("opacity.k1"), Value("x.k1")})));
        s.h.step();
        expect(s.h.save_png(scratch_dir("ui-timeline") / "dope-sheet.png").has_value());
        const std::uint64_t px = s.pixels();
        std::println("    dope sheet {:016x}", px);
        expect(eq(px, std::uint64_t{0xf0ee6d46747e6246}));
    };
}};
