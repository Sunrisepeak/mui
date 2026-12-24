// The point brush as a person and an agent meet it: a stroke by the pointer handed out whole, the same however often
// the pointer was heard; its result shown while it is drawn; a dab and the brush by the keys; an agent's stroke and
// brush; what it refuses, with why; the same pixels on every platform.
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
    static mlibs::text::FontCollection held = [] {
        mlibs::text::FontCollection made{mlibs::text::harfbuzz::shaper()};
        (void)made.add_defaults();
        return made;
    }();
    return held;
}

Value list(std::initializer_list<double> numbers) {
    Value::List out;
    for (const double number : numbers) out.emplace_back(number);
    return Value(std::move(out));
}

// A strip of two triangles, 100 by 20: its left end held whole, its right end not at all.
Value strip() { return Value::List{list({0, 0, 1}), list({100, 0, 0}), list({100, 20, 0}), list({0, 20, 1})}; }

struct Painter {
    Headless                 h;
    std::vector<Value>       painted;
    std::vector<std::string> events;
    explicit Painter(Value points = strip(), bool disabled = false) : h([] {
        HeadlessOptions options;
        options.size = {600, 240};
        options.fonts = &fonts();
        return options;
    }()) {
        Value bone = Value{}.set("from", list({0, 10})).set("to", list({100, 10})).set("strong", true);
        // Shown 5 to a unit: the strip's corner (0, 0) at (50, 70).
        Element e = point_brush({.id = "weights", .disabled = disabled, .lines = Value::List{std::move(bone)}, .points = std::move(points), .radius = 10, .strength = 1,
                                 .triangles = list({0, 1, 2, 0, 2, 3}), .view = Value{}.set("x", -10).set("y", -14).set("width", 120).set("height", 48)});
        e.on("grab", [this](const Value&) { events.emplace_back("grab"); });
        e.on("painted", [this](const Value& args) { painted.push_back(args), events.emplace_back("painted"); });
        e.on("released", [this](const Value& args) { events.emplace_back(args.get("cancelled")->as_bool() ? "released cancelled" : "released"); });
        h.mount("main", std::move(e));
        h.step();
    }
    PointBrush& brush() { return *h.runtime().component<PointBrush>(h.runtime().find("main")); }
    std::string failure(std::string_view action, Value args = {}) {
        Invocation call;
        call.actor = {"agent", "test", {}};
        call.args = std::move(args);
        const Envelope answer = h.tree().act("main", action, call);
        for (const auto& record : answer.records())
            if (record.kind == spec::RecordKind::error) return record.json();
        return answer.exit_code() == std::optional<int>(0) ? "" : "failed";
    }
    PointerEvent pointer(double x, double y, PointerKind kind, Modifiers mods = {}) {
        PointerEvent e;
        e.kind = kind, e.position = brush().drawn({x, y}), e.button = MouseButton::left, e.buttons = kind == PointerKind::up ? 0u : 1u, e.mods = mods;
        return e;
    }
    void key(Key which, Modifiers mods = {}) { h.step({KeyEvent{KeyKind::down, which, mods, false}, KeyEvent{KeyKind::up, which, mods, false}}); }
    std::uint64_t pixels() {
        Hash hash;
        const auto& drawn = h.pixels();
        for (int y = 0; y < drawn.height(); ++y) hash.bytes(std::as_bytes(std::span(drawn.row(y), static_cast<std::size_t>(drawn.width()))));
        return std::stoull(hash.hex(), nullptr, 16);
    }
};

bool close(double a, double b, double by = 1e-9) { return std::abs(a - b) <= by; }

}  // namespace

UTest cases{"ui.manipulate.point_brush", [] {

    "the arithmetic: the share falls evenly from the stroke's line, adds to what is lacked and takes of what is held; a stroke heard as more places is the same"_test = [] {
        const mp::Brush add{.radius = 10, .strength = 0.5}, take{.radius = 10, .strength = 0.5, .erase = true};
        expect(close(mp::share(add, 0), 0.5) && close(mp::share(add, 5), 0.25) && mp::share(add, 10) == 0 && mp::share(add, 11) == 0);
        expect(close(mp::stroked(0.2, add, 0), 0.6) && close(mp::stroked(0.8, take, 0), 0.4) && mp::stroked(1, add, 0) == 1 && mp::stroked(0, take, 0) == 0);
        const std::vector<mp::Vec> few{{0, 0}, {30, 0}, {30, 30}};
        std::vector<mp::Vec> many;
        for (int step = 0; step <= 30; ++step) many.push_back({static_cast<double>(step), 0});
        for (int step = 0; step <= 30; ++step) many.push_back({30, static_cast<double>(step)});
        for (int x = -5; x <= 40; x += 3)
            for (int y = -5; y <= 40; y += 3) expect(close(mp::distance_to(few, {double(x), double(y)}), mp::distance_to(many, {double(x), double(y)}))) << x << ", " << y;
        expect(mp::simplified(many, 0.01) == few) << "only the places it turns at are left";
        expect(close(mp::distance_to(std::vector<mp::Vec>{{3, 4}}, {0, 0}), 5)) << "one place: a dab";
    };

    "a person's stroke is handed out whole when the hand lets go, what it would leave shown while it is drawn; however often the pointer was heard, the same places"_test = [] {
        const auto stroke = [](int heard) {
            Painter p;
            p.h.step({p.pointer(60, 0, PointerKind::down)});
            for (int step = 1; step <= heard; ++step) p.h.step({p.pointer(60 + 40.0 * step / heard, 0, PointerKind::move)});
            expect(close(p.brush().shown(1), 1, 1e-4) && p.brush().shown(2) == 0 && p.brush().points()[1].value == 0) << "the corner passed over shows what it will have; the points are not changed here";
            p.h.step({p.pointer(100, 0, PointerKind::up)});
            expect(p.events == std::vector<std::string>{"grab", "painted", "released"});
            expect(p.brush().shown(1) == 0) << "who holds the values answers with new ones";
            return p.painted.empty() ? std::string("none") : p.painted.front().get("stroke")->json();
        };
        const std::string once = stroke(1), often = stroke(25);
        expect(once == often) << once << " and " << often;
        expect(once == "[[60,0],[100,0]]") << once;
    };

    "Alt draws the other way; Escape leaves the stroke; a disabled one is not painted"_test = [] {
        Painter p;
        p.h.step({p.pointer(0, 0, PointerKind::down, Modifier::alt)});
        expect(p.brush().shown(0) < 0.01) << "taken";
        p.h.step({p.pointer(0, 0, PointerKind::up, Modifier::alt)});
        expect(p.painted.size() == 1u && p.painted.front().get("erase")->as_bool()) << "and the brush itself adds still";
        expect(!p.brush().props.erase);
        p.h.step({p.pointer(50, 0, PointerKind::down)});
        p.key(Key::escape);
        expect(p.painted.size() == 1u && p.events.back() == "released cancelled");
        Painter still(strip(), true);
        still.h.step({still.pointer(50, 0, PointerKind::down), still.pointer(50, 0, PointerKind::up)});
        expect(still.painted.empty() && still.failure("dab").contains("disabled"));
    };

    "the keyboard alone: the arrows move the brush, Space paints there, the brackets change its size"_test = [] {
        Painter p;
        p.h.step({KeyEvent{KeyKind::down, Key::tab, {}, false}, KeyEvent{KeyKind::up, Key::tab, {}, false}});
        expect(p.brush().brush_at() == mp::Vec{50, 10}) << "in the middle until it is moved";
        p.key(Key::right), p.key(Key::right, Modifier::shift), p.key(Key::up);
        expect(close(p.brush().brush_at().x, 62.5) && close(p.brush().brush_at().y, 7.5));
        p.key(Key::space);
        expect(p.painted.size() == 1u && p.painted.front().get("stroke")->json() == "[[62.5,7.5]]") << "a dab";
        p.key(Key::left_bracket);
        expect(close(p.brush().props.radius, 8));
        p.key(Key::right_bracket);
        expect(close(p.brush().props.radius, 10));
    };

    "an agent paints and sets the brush by the same actions; what cannot be is refused with why; what does not read says where"_test = [] {
        Painter p;
        const std::string said = p.failure("stroke", Value{}.set("through", Value::List{list({0, 0}), list({100, 0})}).set("radius", 4).set("strength", Value{}).set("erase", true));
        expect(said.empty()) << said;
        expect(p.painted.size() == 1u && close(p.painted.front().get("radius")->as_double(), 4) && close(p.painted.front().get("strength")->as_double(), 1) && p.painted.front().get("erase")->as_bool());
        expect(p.failure("set_brush", Value{}.set("radius", Value{}).set("strength", 0.25).set("erase", Value{})).empty() && close(p.brush().props.strength, 0.25) && close(p.brush().props.radius, 10));
        expect(p.failure("set_brush", Value{}.set("radius", 0).set("strength", Value{}).set("erase", Value{})).contains("above 0"));
        const Value brush = Value{}.set("radius", Value{}).set("strength", Value{}).set("erase", Value{});
        expect(p.failure("stroke", Value(brush).set("through", Value(Value::List{}))).contains("goes through places"));
        expect(p.failure("stroke", Value(brush).set("through", Value::List{list({0})})).contains("through[0]"));
        Painter wrong(Value(Value::List{list({0, 0, 2})}));
        expect(wrong.brush().problem().contains("points[0]")) << wrong.brush().problem();
    };

    "a screen reader hears how many points there are, what is held and where the brush is"_test = [] {
        Painter p;
        a11y::Mirror mirror(p.h.runtime());
        const auto tree = mirror.refresh();
        const a11y::Node* node = nullptr;
        for (const a11y::Node& one : tree.nodes)
            if (one.key == a11y::key_of("main")) node = &one;
        expect(fatal(node != nullptr));
        expect(node->label == "Values" && node->description.contains("4 points, 2 above 0") && node->description.contains("a brush of 10 at 50, 10, adding 1")) << node->description;
    };

    "pinned: the strip shaded by value, the bone, each point by its value; a stroke under way"_test = [] {
        Painter p;
        const std::uint64_t rest = p.pixels();
        p.h.step({p.pointer(60, 0, PointerKind::down)});
        p.h.step({p.pointer(100, 0, PointerKind::move)});
        const std::uint64_t drawing = p.pixels();
        expect(p.h.save_png(scratch_dir("ui-point-brush") / "drawing.png").has_value());
        std::println("    point brush {:016x} {:016x}", rest, drawing);
        expect(eq(rest, std::uint64_t{0x1ff2368ac792a0fe}) && eq(drawing, std::uint64_t{0x8fb513461c6f192b}));  // pinned on GCC here; the matrix checks the other compilers
    };
}};
