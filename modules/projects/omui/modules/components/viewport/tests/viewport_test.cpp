// The 3D viewport as a person and an agent meet it: a scene read with its problems at their places; a picture of it
// drawn once and not again for a gesture on the overlay; a click on a pixel that names the object that drew it; a
// drag on a handle — an arrow, a plane, a ring, a cube — that is ONE entry of the history and undone to the very
// numbers; a view along the axis that refuses to throw the object away; the camera orbited, panned and dollied; an
// agent's actions on the node and on every object and handle as an item of its own, each refused with a way out.
import std;
import mlibs.text.harfbuzz;

import omui.ui.viewport;
import mrender.overlay;
import omui.host.headless;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;
namespace vp = omui::viewport;
namespace math = mlibs::math;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

// A camera to put: the turn and height, the rest left as it is.
Value camera(double yaw, double pitch) {
    return Value{}.set("yaw", yaw).set("pitch", pitch).set("distance", Value()).set("x", Value()).set("y", Value()).set("z", Value());
}

Value triple(double x, double y, double z) { return Value(Value::List{Value(x), Value(y), Value(z)}); }

Value object(std::string_view id, std::string_view mesh, double x, double y, double z, double r, double g, double b) {
    return Value{}.set("id", std::string(id)).set("mesh", std::string(mesh)).set("position", triple(x, y, z)).set("colour", triple(r, g, b));
}

// A box at the middle, a ball beside it, a post behind: as the viewport writes a scene (every field, its numbers
// the floats' own), so that what an undo puts back compares equal to what was given.
Value yard() {
    const Value given = Value{}.set("objects", Value::List{object("crate", "box", 0, 0.5, 0, 0.8, 0.25, 0.2), object("ball", "sphere", 2.2, 0.5, 0.4, 0.2, 0.45, 0.85), object("post", "cylinder", -2.2, 0.5, -1, 0.9, 0.75, 0.25)});
    return vp::write(*vp::read(given));
}

struct Viewer {
    Headless                 h;
    std::vector<std::string> edits;    // what `edited` told: "what item"
    std::vector<std::string> picks;    // what `picked` told
    std::vector<std::string> hovers;   // what `hovered` told
    int                      changing = 0;
    explicit Viewer(std::string tool = "translate", Value given = yard()) : h([] {
        HeadlessOptions options;
        options.size = {640, 400};
        options.fonts = &fonts();
        return options;
    }()) {
        Element e = scene_viewport({.id = "view", .distance = 9, .pitch = 25, .scene = std::move(given), .snap = 0.25, .tool = std::move(tool), .yaw = 35})
                        .prop("undo_scope", Source{Value(true), {}, {}});
        e.on("edited", [this](const Value& args) { edits.push_back(std::format("{} {}", args.get("what")->as_string(), args.get("item")->as_string())); });
        e.on("picked", [this](const Value& args) { picks.push_back(std::string(args.get("item")->as_string())); });
        e.on("changing", [this](const Value&) { ++changing; });
        e.on("hovered", [this](const Value& args) { hovers.push_back(std::string(args.get("item")->as_string())); });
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
    SceneViewport& view() { return *h.runtime().component<SceneViewport>(h.runtime().find("main")); }
    std::string text() { return view().props.scene.json(); }
    const vp::Object& at(std::string_view id) { return *view().model().find(id); }
    std::optional<spec::SemanticNode> node(std::string_view id) {
        for (const auto& n : h.tree().snapshot({}).nodes)
            if (n.id == id) return n;
        return std::nullopt;
    }
    void undo() { h.step({press(Key::z, Modifier::ctrl), release(Key::z, Modifier::ctrl)}); }
    static PointerEvent pointer(Point p, PointerKind k, MouseButton button = MouseButton::left, Modifiers mods = {}) {
        PointerEvent e;
        e.kind = k, e.position = p, e.button = button, e.buttons = k == PointerKind::up ? 0u : 1u, e.mods = mods;
        return e;
    }
    static KeyEvent press(Key k, Modifiers mods = {}) {
        KeyEvent e;
        e.kind = KeyKind::down, e.key = k, e.mods = mods;
        return e;
    }
    static KeyEvent release(Key k, Modifiers mods = {}) {
        KeyEvent e = press(k, mods);
        e.kind = KeyKind::up;
        return e;
    }
    void click(Point at, MouseButton button = MouseButton::left) { h.step({pointer(at, PointerKind::down, button), pointer(at, PointerKind::up, button)}); }
    void drag(Point from, Point to, MouseButton button = MouseButton::left, Modifiers mods = {}) {
        const Point a{from.x + (to.x - from.x) / 3, from.y + (to.y - from.y) / 3}, b{from.x + 2 * (to.x - from.x) / 3, from.y + 2 * (to.y - from.y) / 3};
        h.step({pointer(from, PointerKind::down, button, mods), pointer(a, PointerKind::move, button, mods), pointer(b, PointerKind::move, button, mods), pointer(to, PointerKind::move, button, mods),
                pointer(to, PointerKind::up, button, mods)});
    }
    std::uint64_t pixels() {
        Hash hash;
        const auto& px = h.pixels();
        for (int y = 0; y < px.height(); ++y) hash.bytes(std::as_bytes(std::span(px.row(y), static_cast<std::size_t>(px.width()))));
        return std::stoull(hash.hex(), nullptr, 16);
    }
};

}  // namespace

UTest cases{"ui.viewport", [] {
    "the model: a scene read and written to the same value, its problems said with their place"_test = [] {
        const auto read = vp::read(yard());
        expect(read.has_value() && read->objects.size() == 3) << (read ? "" : read.error());
        if (!read) return;
        expect(eq(vp::write(*vp::read(vp::write(*read))).json(), vp::write(*read).json())) << "written, read, written: the same";
        const auto twice = vp::read(Value{}.set("objects", Value::List{object("a", "box", 0, 0, 0, 1, 1, 1), object("a", "box", 1, 0, 0, 1, 1, 1)}));
        expect(!twice && twice.error().starts_with("objects[1].id:")) << twice.error();
        const auto bad_mesh = vp::read(Value{}.set("objects", Value::List{object("a", "torus", 0, 0, 0, 1, 1, 1)}));
        expect(!bad_mesh && bad_mesh.error().starts_with("objects[0].mesh:") && bad_mesh.error().contains("torus")) << bad_mesh.error();
        const auto bad_place = vp::read(Value{}.set("objects", Value::List{Value{}.set("id", "a").set("position", Value(Value::List{Value(1.0), Value(2.0)}))}));
        expect(!bad_place && bad_place.error().starts_with("objects[0].position:")) << bad_place.error();
        const auto flat = vp::read(Value{}.set("objects", Value::List{Value{}.set("id", "a").set("scale", triple(1, 0, 1))}));
        expect(!flat && flat.error().contains("none of them 0")) << flat.error();
        const auto dotted = vp::read(Value{}.set("objects", Value::List{Value{}.set("id", "a.b")}));
        expect(!dotted && dotted.error().contains("without `.`")) << dotted.error();
        expect(vp::parse_address("object.crate") == std::optional<std::string>("crate") && !vp::parse_address("handle.x"));
        expect(vp::snapped(0.37, 0.25) == 0.25 && vp::snapped(0.38, 0.25) == 0.5 && vp::snapped(0.37, 0) == 0.37);
        // A quaternion read is of length 1, and one turned and turned back is the very bits.
        const vp::Object turned = [] {
            vp::Object one;
            one.rotation = math::Quat::about({0, 1, 0}, 0.5f);
            return one;
        }();
        expect(vp::quat_of(vp::quat_value(turned.rotation)) == std::optional<math::Quat>(turned.rotation));
    };

    "the picture is drawn once and not again for a gesture on the overlay; a click on a pixel names the object that drew it"_test = [] {
        Viewer v;
        const std::uint64_t drawn = v.view().pictures_drawn();
        expect(eq(drawn, std::uint64_t{1})) << "the picture, once";
        const auto crate = v.view().screen_of(v.at("crate").position);
        const auto ball = v.view().screen_of(v.at("ball").position);
        expect(fatal(crate.has_value() && ball.has_value()));
        expect(eq(v.view().object_at(*crate).value_or(""), std::string("crate"))) << "the pixel at the crate's middle";
        expect(eq(v.view().object_at(*ball).value_or(""), std::string("ball")));
        expect(!v.view().object_at({2, 2})) << "the corner is the background";
        v.click(*crate);
        expect(eq(v.view().props.selected, std::string("object.crate")));
        expect(v.picks.size() == 1 && v.picks[0] == "object.crate");
        v.click(*ball);
        expect(eq(v.view().props.selected, std::string("object.ball")) && v.picks.size() == 2);
        // frame.at on the pixel: the object, the part of its shape and the depth that drew it.
        const Value said = v.view().shown_at(*crate, {640, 400});
        expect(said.get("object") && said.get("object")->as_string() == "crate" && said.get("part") && said.get("depth")) << said.json();
        // The chosen object's own handle over a pixel is what that pixel shows.
        const Value handle = v.view().shown_at(*ball, {640, 400});
        expect(handle.get("handle") && handle.get("handle")->as_string() == "free" && handle.get("object")->as_string() == "ball") << handle.json();
        // Selecting redraws the overlay, not the picture.
        expect(eq(v.view().pictures_drawn(), drawn)) << "a choice is the overlay's";
        // The background: a click there chooses nothing, and says so.
        v.click({3, 3});
        expect(v.view().props.selected.empty() && v.picks.back().empty());
        // The same pixels twice.
        Viewer other;
        other.click(*other.view().screen_of(other.at("crate").position));
        v.click(*crate);
        expect(eq(v.pixels(), other.pixels())) << "the same scene, view and choice: the same pixels";
    };

    "what is under the pointer is told as it changes, the background as nothing"_test = [] {
        Viewer v;
        const auto over = [&](Point at) {
            PointerEvent e;
            e.kind = PointerKind::move, e.position = at;
            v.h.step({e});
        };
        const Point crate = *v.view().screen_of(v.at("crate").position), ball = *v.view().screen_of(v.at("ball").position);
        over(crate);
        over({crate.x + 2, crate.y});
        expect(v.hovers == std::vector<std::string>{"object.crate"}) << "once while over one";
        over(ball);
        over({4, 4});
        expect(v.hovers == std::vector<std::string>{"object.crate", "object.ball", ""});
        expect(v.view().props.selected.empty() && v.picks.empty()) << "hovering chooses nothing";
    };

    "a drag on a handle is one edit: snapped along its axis, nothing else moves, undone with one Ctrl+Z"_test = [] {
        Viewer v;
        v.click(*v.view().screen_of(v.at("crate").position));
        const std::string original = v.text();
        const auto grab = v.view().position_of("handle.x");
        expect(fatal(grab.has_value()));
        expect(v.view().handle_at(*grab) == mrender::overlay::Handle::x);
        const vp::Object before = v.at("crate");
        v.drag(*grab, {grab->x + 60, grab->y});
        const vp::Object after = v.at("crate");
        std::println("  the crate went {:.3f}, {:.3f}, {:.3f} → {:.3f}, {:.3f}, {:.3f}", before.position.x, before.position.y, before.position.z, after.position.x, after.position.y, after.position.z);
        expect(after.position.x > before.position.x + 0.5f && after.position.y == before.position.y && after.position.z == before.position.z);
        expect(std::abs(after.position.x * 4 - std::round(after.position.x * 4)) < 1e-5f) << "snapped to 0.25";
        expect(v.edits.size() == 1 && v.edits[0] == "move_object object.crate") << "one edit";
        expect(v.changing >= 2);
        expect(after.rotation == before.rotation && after.scale == before.scale);
        v.undo();
        expect(eq(v.text(), original)) << "one Ctrl+Z puts back the very numbers";
        // Ctrl held: free.
        const Modifiers ctrl = primary_modifier();
        v.drag(*grab, {grab->x + 45, grab->y}, MouseButton::left, ctrl);
        const float free_x = v.at("crate").position.x;
        expect(free_x > 0.3f && std::abs(free_x * 4 - std::round(free_x * 4)) > 1e-3f) << free_x;
        v.undo();
        expect(eq(v.text(), original));
    };

    "an object a person is dragging by a handle is held, the others are not"_test = [] {
        Viewer v;
        v.click(*v.view().screen_of(v.at("crate").position));
        const auto grab = *v.view().position_of("handle.y");
        v.h.step({Viewer::pointer(grab, PointerKind::down), Viewer::pointer({grab.x, grab.y - 40}, PointerKind::move)});
        const Value away = Value{}.set("dx", 1).set("dy", 0).set("dz", 0);
        expect(v.act("main/object.ball", "nudge", away)) << v.failure("main/object.ball", "nudge", away);
        const std::string object = v.failure("main/object.crate", "nudge", away);
        expect(object.contains("is dragging")) << object;
        const std::string handle = v.failure("main/handle.x", "drag", Value{}.set("by", 1));
        expect(handle.contains("is dragging")) << handle;
    };

    "while it is dragged the model is as it was and the picture follows the hand; at the end it is the edit"_test = [] {
        Viewer v;
        v.click(*v.view().screen_of(v.at("crate").position));
        const auto grab = *v.view().position_of("handle.y");
        const std::string original = v.text();
        const auto drawn = v.view().pictures_drawn();
        v.h.step({Viewer::pointer(grab, PointerKind::down), Viewer::pointer({grab.x, grab.y - 40}, PointerKind::move), Viewer::pointer({grab.x, grab.y - 60}, PointerKind::move)});
        expect(eq(v.text(), original)) << "the scene's value is not written while the hand is down";
        expect(v.view().pictures_drawn() > drawn) << "but the picture follows it";
        expect(v.edits.empty());
        v.h.step({Viewer::pointer({grab.x, grab.y - 60}, PointerKind::up)});
        expect(v.edits.size() == 1 && v.at("crate").position.y > 0.5f) << v.at("crate").position.y;
        v.undo();
        expect(eq(v.text(), original));
        // Cancelled (Escape in the host, a lost window): nothing is made.
        const std::size_t told = v.edits.size();
        v.h.step({Viewer::pointer(grab, PointerKind::down), Viewer::pointer({grab.x, grab.y - 60}, PointerKind::move), Viewer::pointer({grab.x, grab.y - 60}, PointerKind::cancel)});
        expect(eq(v.text(), original) && v.edits.size() == told) << "a cancelled drag leaves nothing";
    };

    "a plane handle moves along two directions; the rings turn by snapped angles; a cube scales; each one edit, undone exactly"_test = [] {
        Viewer plane;
        plane.click(*plane.view().screen_of(plane.at("crate").position));
        const std::string original = plane.text();
        const auto grab = plane.view().position_of("handle.zx");
        expect(fatal(grab.has_value()));
        expect(plane.view().handle_at(*grab) == mrender::overlay::Handle::zx);
        plane.drag(*grab, {grab->x + 40, grab->y + 30});
        const vp::Object moved = plane.at("crate");
        expect(std::abs(moved.position.x) > 0.2f && std::abs(moved.position.z) > 0.2f && moved.position.y == 0.5f) << moved.position.x << ", " << moved.position.z;
        expect(plane.edits.size() == 1);
        plane.undo();
        expect(eq(plane.text(), original));

        Viewer turn("rotate");
        turn.act("select", Value{}.set("item", "object.crate"));
        expect(turn.act("main", "set_camera", camera(20, 35)));
        turn.h.step();
        const std::string unturned = turn.text();
        const auto ring = turn.view().position_of("handle.y");
        expect(fatal(ring.has_value()));
        // The ring about y: pressed on it, dragged a quarter of the way round.
        const auto start = *ring;
        turn.drag(start, {start.x + 70, start.y + 10});
        const vp::Object turned = turn.at("crate");
        const float angle = 2 * std::acos(std::clamp(turned.rotation.w, -1.0f, 1.0f)) * 180.0f / 3.14159265f;
        std::println("  the ring turned the crate {:.2f} degrees", angle);
        expect(angle > 1 && std::abs(angle / 15 - std::round(angle / 15)) < 1e-3f) << "by a multiple of 15 degrees";
        expect(turn.edits.size() == 1 && turn.edits[0] == "rotate_object object.crate");
        expect(turned.position == turn.at("crate").position);
        turn.undo();
        expect(eq(turn.text(), unturned));

        Viewer cube("scale");
        cube.click(*cube.view().screen_of(cube.at("crate").position));
        const std::string unscaled = cube.text();
        const auto tip = cube.view().position_of("handle.x");
        expect(fatal(tip.has_value()));
        cube.drag(*tip, {tip->x + 40, tip->y});
        const vp::Object scaled = cube.at("crate");
        expect(scaled.scale.x > 1.1f && scaled.scale.y == 1 && scaled.scale.z == 1) << scaled.scale.x;
        expect(cube.edits.size() == 1 && cube.edits[0] == "scale_object object.crate");
        cube.undo();
        expect(eq(cube.text(), unscaled));
    };

    "the view along the axis refuses the drag: the object stays where it was, nothing is NaN"_test = [] {
        Viewer v;
        v.act("select", Value{}.set("item", "object.crate"));
        expect(v.act("main", "set_camera", camera(90, 0)));  // looking along x
        v.h.step();
        const std::string original = v.text();
        const vp::Object before = v.at("crate");
        const auto grab = v.view().position_of("handle.x");
        if (grab) {
            v.drag(*grab, {grab->x + 30, grab->y + 5});
        }
        const vp::Object after = v.at("crate");
        expect(std::isfinite(after.position.x) && std::isfinite(after.position.y) && std::isfinite(after.position.z));
        expect(std::abs(after.position.x - before.position.x) < 0.5f) << "the view is along x: it does not throw the object across the world";
        // Whatever was made is one edit at most, and undone exactly.
        expect(v.edits.size() <= 1);
        if (!v.edits.empty()) v.undo();
        expect(eq(v.text(), original));
    };

    "orbited for long, the picture's world lists what the last frame did to it and no more"_test = [] {
        Viewer v;
        const std::uint64_t drawn = v.view().pictures_drawn();
        for (int turn = 0; turn < 40; ++turn) {
            expect(v.act("orbit", Value{}.set("yaw", 3.0).set("pitch", 0.0)));
            v.h.step();
        }
        expect(fatal(v.view().pictures_drawn() >= drawn + 40u));
        // The yard is three objects: of each at most that it is another, and that it is elsewhere.
        expect(le(v.view().world_changes(), std::size_t{6})) << v.view().world_changes();
    };

    "the camera: orbited, panned and dollied by the pointer and the wheel; its actions taken back to the very numbers"_test = [] {
        Viewer v;
        const double yaw = v.view().props.yaw, pitch = v.view().props.pitch, distance = v.view().props.distance;
        const auto drawn = v.view().pictures_drawn();
        v.drag({20, 20}, {120, 70});
        expect(v.view().props.yaw < yaw - 10 && v.view().props.pitch > pitch + 5) << v.view().props.yaw << ' ' << v.view().props.pitch;
        expect(v.view().pictures_drawn() > drawn);
        expect(v.edits.empty()) << "the camera is not the document";
        v.h.step({[] {
            WheelEvent w;
            w.position = {320, 200}, w.delta = {0, 120};
            return InputEvent(w);
        }()});
        expect(v.view().props.distance < distance) << "the wheel up comes closer";
        const double panned_x = v.view().props.x;
        v.drag({300, 300}, {340, 300}, MouseButton::right);
        expect(v.view().props.x != panned_x || v.view().props.z != 0) << "a right-button drag pans";
        const double new_yaw = v.view().props.yaw;
        expect(v.act("orbit", Value{}.set("yaw", 10.0).set("pitch", -5.0)));
        expect(near(v.view().props.yaw, new_yaw + 10, 1e-9));
        v.undo();
        expect(near(v.view().props.yaw, new_yaw, 1e-9)) << "orbit taken back";
        const double before_distance = v.view().props.distance;
        expect(v.act("zoom_by", Value{}.set("factor", 2.0)));
        expect(near(v.view().props.distance, before_distance / 2, 1e-12));
        v.undo();
        expect(near(v.view().props.distance, before_distance, 1e-12));
        expect(v.act("frame_selected"));
        expect(near(v.view().props.x, 0.0, 1.0)) << "framed on the scene's middle";
        v.undo();
        expect(near(v.view().props.distance, before_distance, 1e-12));
        expect(v.failure("main", "zoom_by", Value{}.set("factor", -1.0)).contains("factor above 0"));
    };

    "an agent's actions: set, move, turn, scale, add, remove, drag a handle; refusals say what to do; each undone"_test = [] {
        Viewer v;
        const std::string original = v.text();
        expect(v.act("move_object", Value{}.set("object", "crate").set("x", 1.0).set("y", Value()).set("z", 2.0)));
        expect(v.at("crate").position == math::Vec3d(1, 0.5f, 2)) << "a coordinate left out stays";
        expect(v.act("rotate_object", Value{}.set("object", "crate").set("axis", "y").set("degrees", 90.0)));
        expect(near(v.at("crate").rotation.y, 0.70710678f, 1e-5f));
        expect(v.act("scale_object", Value{}.set("object", "crate").set("x", 2.0).set("y", 1.0).set("z", Value())));
        expect(v.at("crate").scale == math::Vec3(2, 1, 1));
        expect(v.act("add_object", Value{}.set("object", object("crate", "cylinder", 0, 0, 5, 1, 1, 1))));
        expect(v.view().model().find("crate-2") != nullptr && v.view().model().objects.size() == 4) << "an id already used gets a number";
        expect(v.act("remove_object", Value{}.set("object", "ball")));
        expect(v.view().model().find("ball") == nullptr);
        for (int step = 0; step < 5; ++step) expect(v.act("undo"));
        expect(eq(v.text(), original)) << "five undone, the very value";
        expect(v.failure("main", "move_object", Value{}.set("object", "nobody").set("x", 1.0).set("y", 1.0).set("z", 1.0)).contains("there is no object `nobody`"));
        expect(v.failure("main", "rotate_object", Value{}.set("object", "crate").set("axis", "w").set("degrees", 1.0)).contains("`x`, `y` or `z`"));
        expect(v.failure("main", "set_transform", Value{}.set("object", "crate").set("position", Value(Value::List{Value(1.0)})).set("rotation", Value()).set("scale", Value())).contains("three numbers"));
        expect(v.failure("main", "select", Value{}.set("item", "object.nobody")).contains("is no object"));
        expect(v.failure("main", "drag_handle", Value{}.set("handle", "x").set("by", 1.0).set("then", 0.0)).contains("nothing is chosen"));
        // A handle by the action: the edit the pointer makes, one action.
        expect(v.act("select", Value{}.set("item", "object.crate")));
        expect(v.act("drag_handle", Value{}.set("handle", "x").set("by", 1.5).set("then", 0.0)));
        expect(near(v.at("crate").position.x, 1.5f, 1e-6f) && v.edits.back() == "move_object object.crate");
        expect(v.act("drag_handle", Value{}.set("handle", "xy").set("by", 1.0).set("then", 2.0)));
        expect(near(v.at("crate").position.x, 2.5f, 1e-6f) && near(v.at("crate").position.y, 2.5f, 1e-6f));
        expect(v.failure("main", "drag_handle", Value{}.set("handle", "w").set("by", 1.0).set("then", 0.0)).contains("is no handle"));
        expect(v.act("undo") && v.act("undo"));
        expect(eq(v.text(), original));
        // Locked and disabled.
        Value locked = yard();
        Value::List objects = *locked.get("objects")->list();
        objects[0].set("locked", true);
        locked.set("objects", Value(std::move(objects)));
        Viewer fixed("translate", locked);
        expect(fixed.failure("main", "move_object", Value{}.set("object", "crate").set("x", 1.0).set("y", 1.0).set("z", 1.0)).contains("is locked"));
    };

    "what an agent and a reader are told: the objects and the chosen one's handles as items, each with its actions"_test = [] {
        Viewer v;
        const auto main = v.node("main");
        expect(fatal(main.has_value()));
        expect(main->description.contains("3 objects") && main->description.contains("tool translate")) << main->description;
        expect(v.node("main/object.crate").has_value() && v.node("main/object.ball").has_value());
        expect(!v.node("main/handle.x")) << "no handles before a choice";
        v.act("select", Value{}.set("item", "object.crate"));
        for (const char* handle : {"x", "y", "z", "xy", "yz", "zx", "free"}) expect(v.node(std::format("main/handle.{}", handle)).has_value()) << handle;
        const auto crate = v.node("main/object.crate");
        expect(crate && crate->states.has(State::selected) && crate->bounds.has_value());
        const auto has = [](const spec::SemanticNode& n, std::string_view name) { return std::ranges::any_of(n.actions, [&](const auto& a) { return a.name == name; }); };
        expect(crate && has(*crate, "move_to") && has(*crate, "nudge") && has(*crate, "select"));
        const auto arrow = v.node("main/handle.x");
        expect(arrow && has(*arrow, "drag") && arrow->name.contains("move along x"));
        // An item's action is the same edit.
        expect(v.act("main/handle.x", "drag", Value{}.set("by", 2.0)));
        expect(near(v.at("crate").position.x, 2.0f, 1e-6f));
        expect(v.act("main/object.ball", "move_to", Value{}.set("x", 0.0).set("y", 0.5).set("z", -3.0)));
        expect(v.at("ball").position == math::Vec3d{0, 0.5, -3});
        expect(v.act("undo") && v.act("undo"));
        v.h.step({Viewer::press(Key::e), Viewer::release(Key::e)});
        expect(!v.node("main/handle.free") && !v.node("main/handle.xy")) << "the ring tool has three rings";
        expect(v.node("main/handle.y")->name.contains("turn about y"));
    };

    "keys: W, E and R choose the tool; Tab goes from object to object; the arrows nudge; Escape lets go; F frames"_test = [] {
        Viewer v;
        v.click({3, 3});  // the page's focus is on the viewport: its keys, and the window's Ctrl+Z, are asked of it
        v.act("select", Value{}.set("item", "object.crate"));
        v.h.step({Viewer::press(Key::e), Viewer::release(Key::e)});
        expect(eq(v.view().props.tool, std::string("rotate")));
        v.h.step({Viewer::press(Key::r), Viewer::release(Key::r)});
        expect(eq(v.view().props.tool, std::string("scale")));
        v.h.step({Viewer::press(Key::w), Viewer::release(Key::w)});
        expect(eq(v.view().props.tool, std::string("translate")));
        v.h.step({Viewer::press(Key::tab), Viewer::release(Key::tab)});
        expect(eq(v.view().props.selected, std::string("object.ball")));
        v.h.step({Viewer::press(Key::right), Viewer::release(Key::right)});
        expect(near(v.at("ball").position.x, 2.45f, 1e-6f) && v.edits.back() == "move_object object.ball");
        v.undo();
        expect(near(v.at("ball").position.x, 2.2f, 1e-6f));
        v.h.step({Viewer::press(Key::escape), Viewer::release(Key::escape)});
        expect(v.view().props.selected.empty());
    };
}};
