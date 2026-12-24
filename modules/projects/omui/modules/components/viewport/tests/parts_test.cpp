// A plate in the viewport: a region of the plane with a thickness, said in the scene as text (mlibs.geom's), drawn from its
// exact edges, its faces named under the pointer, chosen by a press and by an agent, and outlined without another picture;
// a hole's rim, looked at from a hundredth of a unit, is the circle's.
import std;
import mlibs.text.harfbuzz;

import omui.ui.viewport;
import omui.host.headless;
import mlibs.geom;
import mlibs.math;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace mlibs::testing;
using namespace omui;
namespace geom = mlibs::geom;
namespace math = mlibs::math;

namespace {

constexpr int wide = 480, high = 300;

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection once = [] {
        mlibs::text::FontCollection made{mlibs::text::harfbuzz::shaper()};
        (void)made.add_defaults();
        return made;
    }();
    return once;
}

Value triple(double x, double y, double z) { return Value(Value::List{Value(x), Value(y), Value(z)}); }

// 120 × 80 with a hole of radius 4 at (30, 20), 6 thick.
Value plate(double thickness = 6) {
    const geom::Region region = *geom::combine(geom::rectangle({0, 0}, {120, 80}), geom::disc({30, 20}, 4, "hole-1"), geom::Combine::subtract);
    Value::List parts;
    for (const std::string& name : geom::names_of(region)) parts.emplace_back(name);
    return Value{}.set("path", geom::text_of(region)).set("parts", Value(std::move(parts))).set("thickness", thickness);
}
Value scene_of(Value mesh) {
    return Value{}.set("objects", Value(Value::List{Value{}.set("id", "plate").set("mesh", std::move(mesh)).set("colour", triple(0.7, 0.7, 0.72)),
                                                    Value{}.set("id", "crate").set("mesh", "box").set("position", triple(60, 40, 20)).set("scale", triple(10, 10, 10))}));
}

struct Looking {
    Headless                 h;
    std::vector<std::string> picked;
    explicit Looking(SceneViewportPicks picks = SceneViewportPicks::parts) : h([] {
        HeadlessOptions options;
        options.size = {static_cast<float>(wide), static_cast<float>(high)};
        options.fonts = &fonts();
        return options;
    }()) {
        Element element = scene_viewport({.id = "view", .grid = false, .handles = false, .picks = picks, .scene = scene_of(plate())});
        element.on("picked", [this](const Value& args) { picked.push_back(std::string(args.get("item")->as_string())); });
        h.mount("main", std::move(element));
        h.step();
    }
    SceneViewport& view() { return *h.runtime().component<SceneViewport>(h.runtime().find("main")); }
    Envelope act(std::string_view action, Value args) {
        Invocation call;
        call.actor = {"agent", "test", {}};
        call.args = std::move(args);
        Envelope answer = h.tree().act("main", action, call);
        h.step();
        return answer;
    }
    void from(double yaw, double pitch, double distance, math::Vec3d at) {
        expect(act("set_camera", Value{}.set("yaw", yaw).set("pitch", pitch).set("distance", distance).set("x", at.x).set("y", at.y).set("z", at.z)).exit_code() == std::optional<int>(0));
    }
    void pointer(Point at, PointerKind kind) {
        PointerEvent event;
        event.kind = kind, event.position = at, event.button = kind == PointerKind::move ? MouseButton::none : MouseButton::left;
        h.step({event});
    }
    std::string pixels() {
        std::string out;
        const auto& shown = h.pixels();
        for (int y = 0; y < shown.height(); ++y) out.append(reinterpret_cast<const char*>(shown.row(y)), static_cast<std::size_t>(shown.width()) * sizeof(*shown.row(y)));
        return out;
    }
};
std::string words(const Envelope& answer) {
    std::string out;
    for (const auto& record : answer.records()) out += record.json();
    return out;
}

}  // namespace

static UTest cases{"ui.viewport parts", [] {

    "a plate said in a scene: read, written, read the same; what is wrong said at its place; its shape kept while its words are"_test = [] {
        namespace vp = omui::viewport;
        const auto read = vp::read(scene_of(plate()));
        expect(fatal(read.has_value())) << (read ? "" : read.error());
        const auto again = vp::read(vp::write(*read), &*read);
        expect(fatal(again.has_value()));
        expect(eq(vp::write(*again).json(), vp::write(*read).json()));
        expect(again->find("plate")->given->shape == read->find("plate")->given->shape) << "the same words: the same shape, not one made again";
        const auto thicker = vp::read(scene_of(plate(8)), &*read);
        expect(thicker && thicker->find("plate")->given->shape != read->find("plate")->given->shape);
        const auto wrong = [](Value mesh) {
            const auto said = vp::read(scene_of(std::move(mesh)));
            return said ? std::string("read") : said.error();
        };
        expect(wrong(Value{}.set("path", "M0 0 L10 0 L10 10")).starts_with("objects[0].mesh.path:")) << wrong(Value{}.set("path", "M0 0 L10 0 L10 10"));
        expect(wrong(plate().set("parts", Value(Value::List{Value("one")}))).starts_with("objects[0].mesh.path:"));
        expect(wrong(plate(-1)).starts_with("objects[0].mesh.thickness:"));
        // Turned about the y axis: a capsule, round at its ends, its parts named.
        const auto capsule = [](std::string_view path) {
            return Value{}.set("path", std::string(path)).set("parts", Value(Value::List{Value("lower-cap"), Value("side"), Value("upper-cap"), Value("axis")})).set("turned", true);
        };
        const auto turned = vp::read(scene_of(capsule("M0 -3 A1 1 0 0 1 1 -2 L1 2 A1 1 0 0 1 0 3 Z")));
        expect(fatal(turned.has_value())) << (turned ? "" : turned.error());
        const auto box = turned->find("plate")->given->shape->bounds();
        expect(std::abs(box.high.y - 3) < 1e-9 && std::abs(box.high.x - 1) < 1e-9 && std::abs(box.low.z + 1) < 1e-9);
        expect(eq(vp::write(*vp::read(vp::write(*turned))).json(), vp::write(*turned).json()));
        expect(wrong(capsule("M0 -3 A1 1 0 0 1 1 -2 L1 2 A1 1 0 0 1 0 3 Z").set("thickness", 2.0)).contains("turned or has a thickness"));
        expect(wrong(Value{}.set("path", "M-2 0 L2 0 L2 1 L-2 1 Z").set("turned", true)).contains("x ≥ 0"));
    };

    "its faces are named under the pointer, chosen by a press, outlined with no other picture; an agent chooses them by address"_test = [] {
        Looking looking;
        // From above and to a side, so that the far wall of the hole is seen.
        looking.from(25, 40, 60, {30, 20, 6});
        const auto name_at = [&](math::Vec3d place) {
            const auto on = looking.view().screen_of(place);
            const Value said = on ? looking.view().shown_at(*on, {}) : Value();
            return said.get("part") ? std::string(said.get("part")->as_string()) : std::string("nothing");
        };
        expect(eq(name_at({45, 30, 6}), std::string("top")));
        std::set<std::string> seen;
        for (double x = 25; x <= 35; x += 0.25)
            for (double y = 15; y <= 25; y += 0.25) seen.insert(name_at({x, y, 6}));
        expect(seen.contains("hole-1") && seen.contains("top")) << "the hole's wall is seen through its mouth";
        const std::uint64_t drawn = looking.view().pictures_drawn();
        const std::string rest = looking.pixels();
        const Point top = *looking.view().screen_of({45, 30, 6});
        looking.pointer(top, PointerKind::move);
        const std::string over = looking.pixels();
        expect(over != rest) << "the face under the pointer is outlined";
        looking.pointer(top, PointerKind::down), looking.pointer(top, PointerKind::up);
        expect(eq(looking.view().props.selected, std::string("object.plate/top")));
        expect(looking.picked.size() == 1 && looking.picked[0] == "object.plate/top");
        expect(looking.pixels() != over) << "chosen, the line is stronger";
        expect(eq(looking.view().pictures_drawn(), drawn)) << "the picture stays";
        // By address; a part it has not, with those it has.
        expect(looking.act("select", Value{}.set("item", "object.plate/hole-1")).exit_code() == std::optional<int>(0));
        expect(eq(looking.view().props.selected, std::string("object.plate/hole-1")));
        const std::string refused = words(looking.act("select", Value{}.set("item", "object.plate/hole-9")));
        expect(refused.contains("hole-1") && refused.contains("top") && refused.contains("bottom")) << refused;
        // Each part is an item of the node's, for an agent and a reader.
        bool item = false;
        for (const auto& node : looking.h.tree().snapshot({}).nodes) item = item || node.id == "main/object.plate/hole-1";
        expect(item);
    };

    "chosen, a thing keeps its edges: the line round a crate, a ball, a post and a hole is smooth, drawn at every place between two pixels (pictures kept)"_test = [] {
        Looking looking;
        const Value yard = Value{}.set("objects", Value(Value::List{
            Value{}.set("id", "plate").set("mesh", plate()).set("colour", triple(0.7, 0.7, 0.72)).set("position", triple(-60, 0, -40)),
            Value{}.set("id", "crate").set("mesh", "box").set("position", triple(-30, 40, 0)).set("scale", triple(30, 30, 30)).set("colour", triple(0.8, 0.35, 0.3)),
            Value{}.set("id", "ball").set("mesh", "sphere").set("position", triple(20, 45, 10)).set("scale", triple(34, 34, 34)).set("colour", triple(0.3, 0.55, 0.9)),
            Value{}.set("id", "post").set("mesh", "cylinder").set("position", triple(62, 40, 0)).set("scale", triple(20, 40, 20)).set("colour", triple(0.9, 0.8, 0.4))}));
        expect(looking.act("set_scene", Value{}.set("scene", yard)).exit_code() == std::optional<int>(0));
        const auto kept = scratch_dir("viewport-chosen");
        std::string rest;
        const auto accent = [&](const std::string& shown) {
            // How strong the line is where it changed the picture: a stepped line is all or nothing, a smooth one every shade.
            std::set<int> shades;
            for (std::size_t at = 0; at + 3 < shown.size(); at += 4) {
                const int blue = static_cast<unsigned char>(shown[at + 2]) - static_cast<unsigned char>(rest[at + 2]);
                if (blue > 4) shades.insert(blue / 8);
            }
            return shades.size();
        };
        for (const char* one : {"object.crate", "object.ball", "object.post", "object.plate", "object.plate/hole-1"}) {
            // The hole from closer by: its rim is a few pixels long from where the others are seen.
            const bool hole = std::string_view(one).contains('/');
            expect(looking.act("select", Value{}.set("item", "")).exit_code() == std::optional<int>(0));
            looking.from(hole ? -50 : 25, hole ? 10 : 25, hole ? 24 : 135, hole ? math::Vec3d{-30, 20, -34} : math::Vec3d{0, 35, 0});
            rest = looking.pixels();
            expect(looking.act("select", Value{}.set("item", one)).exit_code() == std::optional<int>(0)) << one;
            std::string name(one);
            std::ranges::replace(name, '/', '-');
            (void)looking.h.save_png(kept / (name + ".png"));
            expect(accent(looking.pixels()) > 8u) << one << " " << accent(looking.pixels());
        }
    };

    "where objects are picked a press chooses the whole plate"_test = [] {
        Looking looking(SceneViewportPicks::objects);
        looking.from(0, 0, 200, {60, 40, 6});
        const Point top = *looking.view().screen_of({100, 60, 6});
        looking.pointer(top, PointerKind::down), looking.pointer(top, PointerKind::up);
        expect(eq(looking.view().props.selected, std::string("object.plate")));
    };

    "the rim of the hole, near: each pixel as much as the plate covers of it, the circle's edge and not a polygon's"_test = [] {
        Looking looking;
        const double focal = high * 0.5 / std::tan(25 * std::numbers::pi / 180);
        for (const double distance : {40.0, 1.0, 0.01, 1e-4}) {
            looking.from(0, 0, distance, {34, 20, 6});  // on the rim, straight down
            const auto drawn = looking.view().reference().clear;
            double worst = 0, off = 0;
            std::size_t edge = 0, wrong = 0;
            for (int y = 0; y < high; ++y)
                for (int x = 0; x < wide; ++x) {
                    // The way down through a place of the picture meets the plate unless it is in the hole both where it goes
                    // in, 6 up, and where it comes out: between the two it meets a wall or nothing.
                    const auto on_plate = [&](double across, double down) {
                        const double right = (across - wide / 2.0) / focal, up = (high / 2.0 - down) / focal;
                        const auto in_hole = [&](double deep) { const double px = 4 + right * deep, py = up * deep; return px * px + py * py < 16; };  // from the hole's middle
                        const auto on_face = [&](double deep) { const double px = 34 + right * deep, py = 20 + up * deep; return px >= 0 && px <= 120 && py >= 0 && py <= 80; };
                        return on_face(distance) && !(in_hole(distance) && in_hole(distance + 6));
                    };
                    const int corners = on_plate(x, y) + on_plate(x + 1, y) + on_plate(x, y + 1) + on_plate(x + 1, y + 1);
                    const double covered = 1 - drawn[static_cast<std::size_t>(y * wide + x)];
                    if (corners == 0 || corners == 4) {
                        wrong += covered != (corners == 4 ? 1 : 0);
                        continue;
                    }
                    int inside = 0;
                    for (int down = 0; down < 8; ++down)
                        for (int across = 0; across < 8; ++across) inside += on_plate(x + (across + 0.5) / 8, y + (down + 0.5) / 8);
                    const double apart = std::abs(inside / 64.0 - covered);
                    worst = std::max(worst, apart), off += apart, ++edge;
                }
            std::println("    from {:g}: {} pixels on the rim, off by {:.3f} on average, {:.3f} at most; {} beside it wrong", distance, edge, off / static_cast<double>(std::max<std::size_t>(edge, 1)), worst, wrong);
            expect(gt(edge, std::size_t{50}) && lt(worst, 0.36) && eq(wrong, std::size_t{0})) << distance;
        }
    };
}};
