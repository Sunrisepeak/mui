// The curve editor as a person and an agent meet it: curves read into keys and handles that agents can see;
// keys and Bézier controls moved by actions, by the pointer and by the keys; every gesture one entry of the
// history, undone exactly; a screen reader's reading of every key; the same pixels on every platform.
import std;
import mlibs.text.harfbuzz;

import omui.ui.curve;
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

Value key(double at, double value, std::string_view ease = {}) {
    Value one;
    one.set("at", at).set("value", value);
    if (!ease.empty()) one.set("ease", std::string(ease));
    return one;
}

// An easing picker's curve, and a track's with three keys and a locked one.
Value curves() {
    return Value::List{
        Value{}.set("id", "ease").set("name", "Ease").set("keys", Value::List{key(0, 0, "cubic-bezier(0.2, 0, 0, 1)"), key(1, 1)}),
        Value{}.set("id", "fade").set("name", "Fade").set("color", "#10b981").set("keys", Value::List{key(0, 0, "out_cubic"), key(0.5, 1), key(1, 0.2)}),
        Value{}.set("id", "held").set("name", "Held").set("color", "#f59e0b").set("locked", true).set("keys", Value::List{key(0, 0.5), key(1, 0.5)}),
    };
}

struct Editor {
    Headless                 h;
    std::vector<std::string> edits;  // what `edited` told: "what item"
    int                      changing = 0;
    std::string              changing_said;  // the last `changing`: "what curve item"
    explicit Editor(Value given = curves(), double snap = 0) : h([] {
        HeadlessOptions options;
        options.size = {600, 360};
        options.fonts = &fonts();
        return options;
    }()) {
        // Its own history (S-12): undo and redo are its actions, Ctrl+Z inside it undoes its edits.
        Element e = curve_editor({.id = "ease", .curves = std::move(given), .snap_x = snap, .snap_y = snap}).prop("undo_scope", Source{Value(true), {}, {}});
        e.on("edited", [this](const Value& args) { edits.push_back(std::format("{} {}", args.get("what")->as_string(), args.get("item")->as_string())); });
        e.on("changing", [this](const Value& args) {
            ++changing;
            changing_said = std::format("{} {} {}", args.get("what")->as_string(), args.get("curve")->as_string(), args.get("item")->as_string());
        });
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
    CurveEditor& editor() { return *h.runtime().component<CurveEditor>(h.runtime().find("main")); }
    std::string text() { return editor().props.curves.json(); }
    std::optional<spec::SemanticNode> node(std::string_view id) {
        for (const auto& n : h.tree().snapshot({}).nodes)
            if (n.id == id) return n;
        return std::nullopt;
    }
    Point at(std::string_view address) { return *editor().position_of(address); }
    const curve::Curve& curve(std::string_view id) {
        for (const auto& c : editor().model())
            if (c.id == id) return c;
        throw std::runtime_error("no such curve");
    }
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

// Drags from a point to another.
void drag(Editor& e, Point from, Point to, Modifiers mods = {}) {
    const Point middle{(from.x + to.x) / 2, (from.y + to.y) / 2};
    e.h.step({pointer(from, PointerKind::down, mods), pointer(middle, PointerKind::move, mods), pointer(to, PointerKind::move, mods), pointer(to, PointerKind::up, mods)});
}

bool within(double a, double b, double tolerance = 1e-9) { return std::abs(a - b) <= tolerance; }

}  // namespace

UTest cases{"ui.curve", [] {
    "a view no curve can be drawn in is brought into one, and the frame ends"_test = [] {
        for (const auto& [low, high] : {std::pair{0.0, std::numeric_limits<double>::infinity()}, std::pair{1e20, 2e20}, std::pair{1e17, 1e17 + 64},
                                       std::pair{std::numeric_limits<double>::quiet_NaN(), 1.0}}) {
            Editor e;
            auto& editor = *e.h.runtime().component<CurveEditor>(e.h.runtime().find("main"));
            editor.props.x_min = low, editor.props.x_max = high, editor.props.y_min = low, editor.props.y_max = high;
            e.h.runtime().invalidate_paint(e.h.runtime().find("main"));
            e.h.step();
            (void)e.h.pixels();
            expect(e.h.tree().node("main").has_value());
        }
    };


    "the model: curves read and written to the very same value, problems said with their place"_test = [] {
        const auto read = curve::read(curves());
        expect(read.has_value() && read->size() == 3 && (*read)[1].keys.size() == 3) << "three curves";
        expect(eq(curve::write(*read).json(), curves().json())) << "written as it was read";
        expect(eq((*read)[0].keys[0].ease == hanim::ease::standard, true)) << "an easing read as hanim's";
        const auto late = curve::read(Value::List{Value{}.set("id", "a").set("keys", Value::List{key(1, 0), key(0.5, 1)})});
        expect(!late && late.error().starts_with("curves[0].keys[1].at:")) << late.error();
        const auto bad = curve::read(Value::List{Value{}.set("id", "a").set("keys", Value::List{key(0, 0, "wobble"), key(1, 1)})});
        expect(!bad && bad.error().starts_with("curves[0].keys[0].ease:") && bad.error().contains("wobble")) << bad.error();
        expect(!curve::read(Value::List{Value{}.set("id", "a").set("keys", Value::List{key(0, 0)})})) << "one key is no curve";
        expect(!curve::read(Value::List{Value{}.set("id", "a.b").set("keys", Value::List{key(0, 0), key(1, 1)})})) << "a dot is the address's";
        expect(!curve::read(Value::List{Value{}.set("id", "a").set("keys", Value::List{key(0, 0), key(1, 1)}), Value{}.set("id", "a").set("keys", Value::List{key(0, 0), key(1, 1)})})) << "an id twice";
    };

    "the model: addresses, the controls of an easing, their places in a stretch and back, snapping"_test = [] {
        for (const std::string text : {"ease", "ease.k0", "fade.k12", "ease.h0.1", "fade.h3.2"}) {
            const auto address = curve::parse_address(text);
            expect(address.has_value() && curve::address_of(*address) == text) << text;
        }
        for (const std::string text : {"", "a.x1", "a.k", "a.h1", "a.h1.3", "a.k1.1", "a.hx.1", ".k1", "a.k1x"}) expect(!curve::parse_address(text)) << text;
        const curve::Key from{2, 10, hanim::Ease::bezier(0.25, -0.5, 0.75, 1.5)}, to{4, 30};
        const auto one = curve::handle_position(from, to, 1), two = curve::handle_position(from, to, 2);
        expect(one && two && within(one->x, 2.5) && within(one->y, 0) && within(two->x, 3.5) && within(two->y, 40)) << "the controls in the units, overshooting";
        const auto square = curve::handle_square(from, to, *two);
        expect(square && within(square->x, 0.75) && within(square->y, 1.5)) << "and back into the square";
        expect(!curve::handle_square({0, 1}, {0, 2}, {0, 1}) && !curve::handle_square({0, 1}, {1, 1}, {0, 1})) << "no time or no change: no square";
        expect(within(curve::with_handle(hanim::ease::linear, 1, 0.3, 0.2).p[0], 0.3) && within(curve::with_handle(hanim::ease::linear, 2, 2.0, 0.9).p[2], 1.0)) << "x stays within 0 to 1";
        const hanim::Ease fitted = curve::fit_bezier(hanim::ease::linear);
        for (const double t : {0.0, 0.25, 0.5, 1.0}) expect(within(fitted(t), t, 1e-9)) << "a line fitted is a line";
        expect(within(curve::snap(0.1234, 0.05), 0.1) && within(curve::snap(0.1234, 0), 0.1234) && eq(curve::snap(0.3, 0.1), 0.3)) << "snapped to what a person would write";
        expect(within(curve::grid_step(1.3, 6), 0.2) && within(curve::grid_step(100, 4), 20)) << "round steps";
    };

    "a cubic easing cut where a key is added: the two halves draw the line the one drew"_test = [] {
        const hanim::Ease ease = hanim::Ease::bezier(0.2, 0.9, 0.7, 1.4);
        const double along = 0.4;
        const auto split = curve::split_bezier(ease, along);
        expect(split.has_value());
        if (!split) return;
        expect(within(split->progress, ease(along), 1e-7)) << "the new key lies on the line";
        for (const double u : {0.1, 0.35, 0.6, 0.9}) {
            expect(within(split->before(u), ease(u * along) / split->progress, 1e-6)) << std::format("before at {}", u);
            expect(within(split->after(u), (ease(along + u * (1 - along)) - split->progress) / (1 - split->progress), 1e-6)) << std::format("after at {}", u);
        }
        expect(!curve::split_bezier(hanim::ease::out_cubic, 0.5) && !curve::split_bezier(ease, 0)) << "no Bézier, or an end: no cut";
    };

    "the editor mounts: its curves, a node for each curve, key and handle, a locked curve's marked"_test = [] {
        Editor e;
        const auto root = e.node("main");
        expect(root && root->role == Role::canvas && root->description.contains("3 curves, 7 keys")) << (root ? root->description : "none");
        expect(eq(root->value.json(), curves().json())) << "its value: the curves as data";
        for (const std::string id : {"main/ease", "main/ease.k0", "main/ease.k1", "main/ease.h0.1", "main/ease.h0.2", "main/fade.k2", "main/held.k1"}) expect(e.node(id).has_value()) << id;
        expect(!e.node("main/fade.h0.1") && !e.node("main/fade.h1.1")) << "an easing that is no Bézier has no handles";
        const auto locked = e.node("main/held.k0");
        expect(locked && locked->states.has(State::disabled) && !locked->action("increment")) << "a locked key is read, not edited";
        const auto key_node = e.node("main/fade.k1");
        expect(key_node && key_node->role == Role::slider && key_node->name == "Fade, key 2" && key_node->action("increment") && key_node->action("nudge")) << "a key steps like a slider";
        expect(key_node && key_node->bounds && key_node->bounds->width > 0) << "and is where it is drawn";
    };

    "an agent edits: keys, controls and easings, each undone and redone exactly through the history (S-12)"_test = [] {
        Editor e;
        const std::string original = e.text();
        expect(e.act("move_key", Value{}.set("curve", "fade").set("key", 1).set("at", 0.6).set("value", 0.9))) << "a key moved";
        expect(within(e.curve("fade").keys[1].at, 0.6) && within(e.curve("fade").keys[1].value, 0.9));
        expect(e.act("move_key", Value{}.set("curve", "fade").set("key", 1).set("at", 5).set("value", 0.9))) << "its time kept between its neighbours'";
        expect(within(e.curve("fade").keys[1].at, 1.0)) << "by the next key's";
        expect(e.act("set_handle", Value{}.set("curve", "ease").set("key", 0).set("handle", 2).set("x", 0.6).set("y", 1.3))) << "a control moved";
        expect(e.curve("ease").keys[0].ease == hanim::Ease::bezier(0.2, 0, 0.6, 1.3)) << "the other control kept";
        expect(e.act("to_bezier", Value{}.set("curve", "fade").set("key", 0))) << "out_cubic made a Bézier to hold";
        expect(e.curve("fade").keys[0].ease.kind == hanim::EaseKind::cubic_bezier);
        expect(e.node("main/fade.h0.1").has_value()) << "and now it has handles";
        expect(e.act("set_ease", Value{}.set("curve", "fade").set("key", 1).set("ease", "steps(4)"))) << "an easing named";
        const std::string edited = e.text();
        for (int i = 0; i < 5; ++i) expect(e.act("undo")) << "undo " << i;
        expect(eq(e.text(), original)) << "back to the very curves";
        expect(!e.act("undo")) << "nothing more to undo";
        for (int i = 0; i < 5; ++i) expect(e.act("redo")) << "redo " << i;
        expect(eq(e.text(), edited));
        expect(e.edits.size() == 5 + 5 + 5) << "an `edited` for each make, undo and redo";
    };

    "an agent's edit is no choice: the key the person chose stays chosen when keys before it are put in or taken out"_test = [] {
        Editor e;
        expect(e.act("select", Value{}.set("item", "fade.k2")));
        expect(e.act("add_key", Value{}.set("curve", "fade").set("at", 0.25)));
        expect(eq(e.editor().props.selected, std::string("fade.k3"))) << "the same key, one later";
        expect(e.act("remove_key", Value{}.set("curve", "fade").set("key", 1)));
        expect(eq(e.editor().props.selected, std::string("fade.k2"))) << "and back";
        expect(e.act("remove_key", Value{}.set("curve", "fade").set("key", 0)));
        expect(eq(e.editor().props.selected, std::string("fade.k1")));
        expect(e.act("undo"));
        expect(eq(e.editor().props.selected, std::string("fade.k2"))) << "the undo put a key back before it";
        expect(e.act("remove_key", Value{}.set("curve", "fade").set("key", 2)));
        expect(eq(e.editor().props.selected, std::string("fade.k1"))) << "the chosen key itself went: the one at its place";
        expect(e.act("select", Value{}.set("item", "ease")));
        expect(e.act("add_key", Value{}.set("curve", "ease").set("at", 0.5)));
        expect(e.act("remove_key", Value{}.set("curve", "ease").set("key", 1)));
        expect(eq(e.editor().props.selected, std::string("ease"))) << "a chosen curve stays the curve";
    };

    "an agent adds and removes keys: the line stays where it was, and undo restores the keys to the byte"_test = [] {
        Editor e;
        const std::string original = e.text();
        const curve::Curve before = e.curve("ease");
        expect(e.act("add_key", Value{}.set("curve", "ease").set("at", 0.4))) << "a key on the easing";
        const curve::Curve& after = e.curve("ease");
        expect(after.keys.size() == 3 && within(after.keys[1].at, 0.4)) << "three keys";
        for (const double t : {0.05, 0.2, 0.4, 0.55, 0.8, 0.95}) expect(within(curve::value_at(after, t), curve::value_at(before, t), 1e-6)) << std::format("the line at {} is where it was", t);
        expect(within(after.keys[1].value, curve::value_at(before, 0.4), 1e-9)) << "the key on the line";
        expect(e.act("remove_key", Value{}.set("curve", "ease").set("key", 1)) && e.curve("ease").keys.size() == 2) << "and removed";
        expect(e.act("undo") && e.curve("ease").keys.size() == 3 && e.act("undo")) << "undone twice";
        expect(eq(e.text(), original)) << "exactly";
        // A key where an easing that is no Bézier is cut keeps it before the key; one added after the chosen key sits half-way.
        expect(e.act("add_key", Value{}.set("curve", "fade").set("at", 0.25)));
        expect(e.curve("fade").keys[0].ease == hanim::ease::out_cubic && e.curve("fade").keys[1].ease == hanim::ease::linear);
        expect(e.act("select", Value{}.set("item", "fade.k2")) && e.act("insert_key")) << "half-way after the chosen key";
        expect(e.curve("fade").keys.size() == 5 && within(e.curve("fade").keys[3].at, 0.75)) << "between 0.5 and 1";
        expect(eq(e.editor().props.selected, std::string("fade.k3"))) << "the new key is the chosen one";
    };

    "refusals say why and what to do: a locked curve, a key that is not there, an easing that does not read, a curve's last two keys"_test = [] {
        Editor e;
        const std::string original = e.text();
        expect(e.failure("main", "move_key", Value{}.set("curve", "held").set("key", 0).set("at", 0.2).set("value", 0.5)).contains("locked")) << "a locked curve";
        expect(e.failure("main", "move_key", Value{}.set("curve", "fade").set("key", 9).set("at", 0.2).set("value", 0)).contains("has 3 keys")) << "a key out of range";
        expect(e.failure("main", "move_key", Value{}.set("curve", "nothing").set("key", 0).set("at", 0).set("value", 0)).contains("no curve `nothing`"));
        expect(e.failure("main", "set_ease", Value{}.set("curve", "fade").set("key", 0).set("ease", "wobble")).contains("cannot read `wobble`"));
        expect(e.failure("main", "remove_key", Value{}.set("curve", "ease").set("key", 0)).contains("two keys"));
        expect(e.failure("main", "add_key", Value{}.set("curve", "ease").set("at", 7)).contains("outside"));
        expect(e.failure("main", "select", Value{}.set("item", "fade.k7")).contains("not an item of curve `fade`"));
        expect(e.failure("main", "nudge", Value{}.set("dx", 1).set("dy", 0)).contains("`select` a key"));
        expect(!e.failure("main/fade.h0.1", "increment").empty()) << "an item that is not there is refused";
        expect(eq(e.text(), original)) << "nothing was changed";
    };

    "a person's drag of a key is one edit: snapped to the grid, kept between its neighbours', undone with one Ctrl+Z"_test = [] {
        Editor e(curves(), 0.05);
        const std::string original = e.text();
        const Point from = e.at("fade.k1");
        const auto bounds = e.node("main")->bounds;
        expect(bounds && bounds->x == 0 && bounds->width == 600) << "the node fills the window, so a point of it is a point of the window";
        const Point goal = e.editor().point_of({0.7, 0.8}, {600, 360});
        drag(e, from, {goal.x + 2, goal.y - 1});
        expect(within(e.curve("fade").keys[1].at, 0.7) && within(e.curve("fade").keys[1].value, 0.8)) << std::format("{} {}", e.curve("fade").keys[1].at, e.curve("fade").keys[1].value);
        expect(e.edits.size() == 1 && e.edits[0] == "move_key fade.k1") << "one edit";
        expect(e.changing >= 1 && e.changing_said == "move_key fade fade.k1") << "`changing` while it was under way, saying what, which curve, which item: " << e.changing_said;
        expect(eq(e.editor().props.selected, std::string("fade.k1"))) << "the key is chosen";
        e.h.step({press(Key::z, Modifier::ctrl), release(Key::z, Modifier::ctrl)});
        expect(eq(e.text(), original)) << "one Ctrl+Z puts back the very numbers";
        // Past its neighbour: stopped at it. With Ctrl held it is not snapped.
        drag(e, e.at("fade.k1"), e.editor().point_of({3.0, 0.5}, {600, 360}));
        expect(within(e.curve("fade").keys[1].at, 1.0)) << "not past the next key";
        e.h.step({press(Key::z, Modifier::ctrl), release(Key::z, Modifier::ctrl)});
        const Point first = e.at("fade.k1");
        drag(e, first, {first.x + 7.0f, first.y - 11.0f}, Modifier::ctrl);
        expect(!within(e.curve("fade").keys[1].at, curve::snap(e.curve("fade").keys[1].at, 0.05), 1e-6)) << "free with Ctrl";
    };

    "a person's drag of a Bézier control: x within 0 and 1, y free; a locked curve does not move"_test = [] {
        Editor e;
        e.act("select", Value{}.set("item", "ease"));
        e.h.step();
        const std::string original = e.text();
        const Point control = e.at("ease.h0.1");
        const Point goal = e.editor().point_of({0.5, -0.1}, {600, 360});
        drag(e, control, goal);
        const auto bezier = *curve::bezier_of(e.curve("ease").keys[0].ease);
        expect(within(bezier[0], 0.5, 0.01) && within(bezier[1], -0.1, 0.01)) << std::format("{} {}", bezier[0], bezier[1]);
        expect(within(bezier[2], 0) && within(bezier[3], 1)) << "the other control stays";
        expect(e.edits.size() == 1 && e.edits[0] == "set_handle ease.h0.1");
        drag(e, e.at("ease.h0.2"), {e.at("ease.h0.2").x + 500, e.at("ease.h0.2").y});
        expect(within((*curve::bezier_of(e.curve("ease").keys[0].ease))[2], 1.0)) << "x stops at 1";
        e.act("select", Value{}.set("item", "held"));
        const std::string kept = e.text();
        drag(e, e.at("held.k0"), {e.at("held.k0").x, e.at("held.k0").y - 80});
        expect(eq(e.text(), kept)) << "a locked curve's key does not move";
        for (int i = 0; i < 2; ++i) e.h.step({press(Key::z, Modifier::ctrl), release(Key::z, Modifier::ctrl)});
        expect(eq(e.text(), original));
    };

    "a person's view: the background pans, the wheel zooms about the pointer (Shift: time, Alt: value), 0 fits, a double click on a line adds a key"_test = [] {
        Editor e;
        const double width = e.editor().props.x_max - e.editor().props.x_min;
        drag(e, {300, 200}, {350, 200});
        expect(e.editor().props.x_min < -0.05 && within(e.editor().props.x_max - e.editor().props.x_min, width)) << "panned, not scaled";
        e.act("pan", Value{}.set("dx", 0.05).set("dy", 0));
        expect(within(e.editor().props.x_min, -0.05, 1e-6) || e.editor().props.x_min > -0.2);
        const curve::Vec under = e.editor().units_at({300, 200}, {600, 360});
        WheelEvent wheel;
        wheel.position = {300, 200}, wheel.delta = {0, 300};
        e.h.step({wheel});
        const curve::Vec still = e.editor().units_at({300, 200}, {600, 360});
        expect(within(under.x, still.x, 1e-9) && within(under.y, still.y, 1e-9)) << "the point under the pointer stays";
        expect(e.editor().props.x_max - e.editor().props.x_min < width) << "zoomed in";
        const double y_before = e.editor().props.y_max - e.editor().props.y_min;
        wheel.mods = Modifier::shift;
        wheel.delta = {0, 300};
        e.h.step({wheel});
        expect(within(e.editor().props.y_max - e.editor().props.y_min, y_before)) << "Shift: the time only";
        e.h.step({press(Key::digit0), release(Key::digit0)});
        expect(within(e.editor().props.x_min, -0.08) && within(e.editor().props.x_max, 1.08) && within(e.editor().props.y_min, -0.08) && within(e.editor().props.y_max, 1.08)) << "0 fits every curve with room round them";
        // A double click on the fade curve between its keys.
        const curve::Vec on = {0.25, curve::value_at(e.curve("fade"), 0.25)};
        const Point where = e.editor().point_of(on, {600, 360});
        e.h.step({pointer(where, PointerKind::down, {}, 2), pointer(where, PointerKind::up, {}, 2)});
        expect(e.curve("fade").keys.size() == 4) << "a key added on the line";
    };

    "the keyboard alone: Tab through keys and controls, the arrows nudge by the snap step, Delete, Insert, PageDown, Escape"_test = [] {
        Editor e(curves(), 0.05);
        e.act("select", Value{}.set("item", "ease"));
        e.h.step({press(Key::tab), release(Key::tab)});
        expect(eq(e.editor().props.selected, std::string("ease.k0"))) << "Tab: the first item";
        for (const std::string next : {"ease.h0.1", "ease.h0.2", "ease.k1"}) {
            e.h.step({press(Key::tab), release(Key::tab)});
            expect(eq(e.editor().props.selected, next));
        }
        e.h.step({press(Key::tab), release(Key::tab)});
        expect(eq(e.editor().props.selected, std::string("ease.k1"))) << "past the last: the page's order goes on";
        e.h.step({press(Key::tab, Modifier::shift), release(Key::tab, Modifier::shift), press(Key::tab, Modifier::shift), release(Key::tab, Modifier::shift)});
        expect(eq(e.editor().props.selected, std::string("ease.h0.1"))) << "Shift+Tab goes back";
        const std::string original = e.text();
        e.h.step({press(Key::right), release(Key::right), press(Key::up), release(Key::up)});
        const auto bezier = *curve::bezier_of(e.curve("ease").keys[0].ease);
        expect(within(bezier[0], 0.25) && within(bezier[1], 0.05)) << std::format("a step each way: {} {}", bezier[0], bezier[1]);
        e.h.step({press(Key::left, Modifier::shift), release(Key::left, Modifier::shift)});
        expect(within((*curve::bezier_of(e.curve("ease").keys[0].ease))[0], 0.0)) << "Shift: ten steps, x held at 0";
        for (int i = 0; i < 3; ++i) e.h.step({press(Key::z, Modifier::ctrl), release(Key::z, Modifier::ctrl)});
        expect(eq(e.text(), original)) << "each key one entry";
        // Keys: Insert adds, Delete removes, PageDown the next curve, Escape nothing.
        e.act("select", Value{}.set("item", "fade.k0"));
        e.h.step({press(Key::insert), release(Key::insert)});
        expect(e.curve("fade").keys.size() == 4) << "Insert: a key after the chosen one";
        e.act("select", Value{}.set("item", "fade.k1"));
        e.h.step({press(Key::delete_), release(Key::delete_)});
        expect(e.curve("fade").keys.size() == 3) << "Delete: it is gone";
        e.h.step({press(Key::page_down), release(Key::page_down)});
        expect(eq(e.editor().props.selected, std::string("held"))) << "PageDown: the next curve";
        e.h.step({press(Key::escape), release(Key::escape)});
        expect(e.editor().props.selected.empty()) << "Escape: nothing chosen";
    };

    "a screen reader reads every key and control, steps a value as a slider's, and sets it"_test = [] {
        Editor e;
        a11y::Mirror mirror(e.h.runtime());
        const auto first = mirror.refresh();
        const a11y::Node* top = nullptr;
        for (const a11y::Node& n : first.nodes)
            if (n.key == a11y::key_of("main/fade.k1")) top = &n;
        expect(top != nullptr) << "the key is in the tree it serves";
        if (!top) return;
        expect(top->role == "Slider" && top->label == "Fade, key 2" && top->number && within(*top->number, 1.0) && top->min && top->max) << "a slider with its number and range";
        expect(top->description.contains("at 0.5") && top->has(a11y::Action::increment) && top->has(a11y::Action::decrement)) << top->description;
        const double step = top->step.value_or(0);
        expect(step > 0);
        expect(mirror.perform({.target = a11y::key_of("main/fade.k1"), .action = a11y::Action::decrement}).exit_code() == std::optional<int>(0)) << "stepped down";
        expect(within(e.curve("fade").keys[1].value, 1.0 - step, 1e-9)) << "by its step";
        expect(mirror.perform({.target = a11y::key_of("main/fade.k1"), .action = a11y::Action::set_value, .number = 0.4}).exit_code() == std::optional<int>(0));
        expect(within(e.curve("fade").keys[1].value, 0.4)) << "set";
        const auto handle = e.node("main/ease.h0.2");
        const a11y::Node control = a11y::describe(*handle);
        expect(control.role == "Slider" && control.label == "Ease, easing after key 1, control 2" && control.description.contains("x 0 ") && control.number && within(*control.number, 1.0)) << control.description;
        const a11y::Node held = a11y::describe(*e.node("main/held.k1"));
        expect(held.disabled && !held.has(a11y::Action::increment)) << "a locked key is read, not stepped";
        expect(e.act("undo") && e.act("undo")) << "and each step was an entry of the history";
    };

    "pinned: the grid, three curves, the chosen one's controls and stems"_test = [] {
        Editor e;
        expect(e.act("select", Value{}.set("item", "ease.h0.1")));
        e.h.step();
        expect(e.h.save_png(scratch_dir("ui-curve") / "curves.png").has_value());
        const std::uint64_t px = e.pixels();
        std::println("    curve editor {:016x}", px);
        expect(eq(px, std::uint64_t{0x23ca6e5b7641c5a7}));  // pinned on GCC here; the matrix checks the other compilers
    };
}};
