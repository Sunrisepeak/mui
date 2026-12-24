// What a modelling program's viewport is held to (D-415): a ball's edge is the ball's at every distance, by the share of
// each pixel it covers; a zoom from ten million units away to a hundred-thousandth shows every frame, with nothing lost and
// nothing jumping; a corner ten kilometres from the origin stands on its pixel where a tenth of a millimetre fills the view;
// two faces a ten-thousandth of the way apart keep their order at every scale. All of it against doubles, not against
// another picture. And the outline under the pointer, which is the overlay's and draws no picture.
import std;
import mlibs.text.harfbuzz;

import omui.ui.viewport;
import omui.host.headless;
import mlibs.geom;
import mlibs.math;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace omui;
namespace math = mlibs::math;
using math::Vec3d;

namespace {

constexpr int wide = 320, high = 200;

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection once = [] {
        mlibs::text::FontCollection made{mlibs::text::harfbuzz::shaper()};
        (void)made.add_defaults();
        return made;
    }();
    return once;
}

Value triple(double x, double y, double z) { return Value(Value::List{Value(x), Value(y), Value(z)}); }
Value object(std::string_view id, std::string_view form, Vec3d at, Vec3d size, Vec3d colour = {0.8, 0.3, 0.2}) {
    return Value{}.set("id", std::string(id)).set("mesh", std::string(form)).set("position", triple(at.x, at.y, at.z)).set("scale", triple(size.x, size.y, size.z)).set("colour", triple(colour.x, colour.y, colour.z));
}

struct Looking {
    Headless h;
    explicit Looking(Value::List objects, bool grid = false) : h([] {
        HeadlessOptions options;
        options.size = {static_cast<float>(wide), static_cast<float>(high)};
        options.fonts = &fonts();
        return options;
    }()) {
        h.mount("main", scene_viewport({.id = "view", .grid = grid, .scene = Value{}.set("objects", Value(std::move(objects)))}));
        h.step();
    }
    SceneViewport& view() { return *h.runtime().component<SceneViewport>(h.runtime().find("main")); }
    void from(double yaw, double pitch, double distance, Vec3d at) {
        Invocation call;
        call.actor = {"agent", "test", {}};
        call.args = Value{}.set("yaw", yaw).set("pitch", pitch).set("distance", distance).set("x", at.x).set("y", at.y).set("z", at.z);
        expect(h.tree().act("main", "set_camera", call).exit_code() == std::optional<int>(0));
        h.step();
    }
    // How much of each pixel something covers.
    std::vector<float> covered() {
        std::vector<float> out = view().reference().clear;
        for (float& one : out) one = 1 - one;
        return out;
    }
};
// How many pixels a thing 1 across is, 1 away.
double focal() { return high * 0.5 / std::tan(25 * std::numbers::pi / 180); }

}  // namespace

static UTest cases{"ui.viewport precision", [] {

    "a ball's edge is the ball's: each pixel as much as the ball covers of it, however near the edge is looked at"_test = [] {
        Looking looking({object("ball", "sphere", {0, 0, 0}, {1, 1, 1})});
        for (const double distance : {4.0, 1.0, 0.1, 1e-2, 1e-3, 1e-4, 1e-5}) {
            // Straight along −z past its side: the place looked at is on the ball where the view grazes it.
            const Vec3d at{0.5 / std::sqrt(2.0), 0.5 / std::sqrt(2.0), 0}, eye{at.x, at.y, distance};
            looking.from(0, 0, distance, at);
            const auto drawn = looking.covered();
            // The truth, in doubles: whether the way from the eye through a place of the picture meets the ball.
            const auto meets = [&](double x, double y) {
                const Vec3d along{(x - wide / 2.0) / focal(), (high / 2.0 - y) / focal(), -1};
                const double square = along.x * along.x + along.y * along.y + 1, half = eye.x * along.x + eye.y * along.y - eye.z;
                return half < 0 && half * half - square * distance * distance > 0;  // |eye|² − ¼ is distance², exactly
            };
            double off = 0, worst = 0;
            std::size_t edge = 0;
            for (int y = 0; y < high; ++y)
                for (int x = 0; x < wide; ++x) {
                    int inside = 0;
                    const int corners = meets(x, y) + meets(x + 1, y) + meets(x, y + 1) + meets(x + 1, y + 1);
                    if (corners == 0 || corners == 4) inside = corners * 16;
                    else
                        for (int down = 0; down < 8; ++down)
                            for (int across = 0; across < 8; ++across) inside += meets(x + (across + 0.5) / 8, y + (down + 0.5) / 8);
                    const double apart = std::abs(drawn[static_cast<std::size_t>(y * wide + x)] - inside / 64.0);
                    worst = std::max(worst, apart);
                    if (inside > 0 && inside < 64) ++edge, off += apart;
                }
            std::println("    from {:g}: {} edge pixels, off by {:.3f} of a pixel on average, {:.3f} at most", distance, edge, off / static_cast<double>(std::max<std::size_t>(edge, 1)), worst);
            expect(gt(edge, std::size_t{100})) << distance;
            // Four looks tell a share to a quarter; the mesh is within a tenth of a pixel of the ball.
            expect(lt(off, 0.12 * static_cast<double>(edge)) && lt(worst, 0.36)) << distance;
        }
    };

    "from ten million units away to a hundred-thousandth: every frame there, the place looked at the same face in the same light"_test = [] {
        Looking looking({object("crate", "box", {0, 0.5, 0}, {1, 1, 1}), object("ball", "sphere", {2.2, 0.5, 0.4}, {1, 1, 1}), object("post", "cylinder", {-2.2, 0.5, -1}, {1, 1, 1})}, true);
        const Point middle{wide / 2.0f, high / 2.0f};
        std::uint64_t before = looking.view().pictures_drawn();
        std::array<std::uint8_t, 3> colour{};
        int frames = 0, seen = 0, lit = 0;
        double slowest = 0;
        for (double distance = 1e7; distance >= 1e-5; distance *= 0.8, ++frames) {
            const auto began = std::chrono::steady_clock::now();
            looking.from(35, 25, distance, {0.1, 1, 0.2});  // on the crate's top
            slowest = std::max(slowest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
            expect(eq(looking.view().pictures_drawn(), before + 1)) << distance;
            before = looking.view().pictures_drawn();
            if (distance > 60) continue;  // the crate is some pixels and more from here on
            ++seen;
            expect(eq(looking.view().object_at(middle).value_or(""), std::string("crate"))) << distance;
            const Value said = looking.view().shown_at(middle, {});
            expect(said.get("part") && said.get("part")->as_string() == "top") << distance << " " << said.json();
            // What is looked at is a million times as far as the nearest that is drawn, at every distance.
            const double depth = said.get("depth") ? said.get("depth")->as_double() : 0;
            expect(std::abs(depth - 1e-6) < 2e-8) << distance << " " << depth;
            if (distance > 12) continue;  // the crate's top is a few pixels: the middle one shares its light with an edge
            const auto picture = looking.view().reference();
            const std::size_t pixel = (static_cast<std::size_t>(high) / 2 * wide + wide / 2) * 4;
            const std::array<std::uint8_t, 3> now{picture.colour[pixel], picture.colour[pixel + 1], picture.colour[pixel + 2]};
            if (++lit > 1)
                for (std::size_t channel = 0; channel < 3; ++channel) expect(std::abs(now[channel] - colour[channel]) <= 1) << distance;
            colour = now;
        }
        std::println("    {} frames, {} of them on the crate's top; the slowest {:.1f} ms by the reference", frames, seen, slowest);
        expect(frames > 120 && seen > 60 && lit > 55);
    };

    "a corner ten kilometres from the origin, a tenth of a millimetre of it in view: on its pixel, and a pixel on as the view goes a pixel on"_test = [] {
        const Vec3d corner{1e4 + 0.5, 1, 1e4 + 0.5};
        Looking looking({object("crate", "box", {1e4, 0.5, 1e4}, {1, 1, 1})});
        const double distance = 1.07e-4, pixel = distance / focal();
        for (int step = 0; step < 12; ++step) {
            // The eye goes left and down, so that of the crate its front alone is seen.
            const Vec3d at{corner.x - step * pixel, corner.y - step * pixel, corner.z};
            looking.from(0, 0, distance, at);
            const auto on = looking.view().screen_of(corner);
            expect(on && std::abs(on->x - (wide / 2.0 + step)) < 1.0 / 64 && std::abs(on->y - (high / 2.0 - step)) < 1.0 / 64) << step << (on ? std::format(": {} {}", on->x, on->y) : "");
            // Below and left of the corner all crate, elsewhere none of it.
            const auto drawn = looking.covered();
            std::size_t wrong = 0;
            for (int y = 0; y < high; ++y)
                for (int x = 0; x < wide; ++x) wrong += drawn[static_cast<std::size_t>(y * wide + x)] != (x < wide / 2 + step && y >= high / 2 - step ? 1.0f : 0.0f);
            expect(eq(wrong, std::size_t{0})) << step;
        }
    };

    "of two faces a ten-thousandth of the way apart the nearer is seen, whole, near and far"_test = [] {
        for (const double distance : {1e-3, 1.0, 1e3, 1e6}) {
            Looking looking({object("behind", "box", {0, 0, -0.25 * distance}, {0.5 * distance, 0.5 * distance, 0.5 * distance}, {0.1, 0.2, 0.9}),
                             object("before", "box", {0, 0, (1e-4 - 0.15) * distance}, {0.3 * distance, 0.3 * distance, 0.3 * distance})});
            looking.from(30, 20, distance, {0, 0, 0});
            int mistaken = 0;
            for (int row = 0; row < 40; ++row)
                for (int column = 0; column < 40; ++column) {
                    const auto on = looking.view().screen_of({(column / 39.0 - 0.5) * 0.29 * distance, (row / 39.0 - 0.5) * 0.29 * distance, 1e-4 * distance});
                    mistaken += !on || looking.view().object_at(*on) != std::optional<std::string>("before");
                }
            expect(eq(mistaken, 0)) << distance;
        }
    };

    "what is under the pointer is outlined, by the overlay alone; what a part is called is the shape's to say"_test = [] {
        Looking looking({object("crate", "box", {0, 0.5, 0}, {1, 1, 1}), object("post", "cylinder", {2, 0.5, 0}, {1, 1, 1})});
        looking.from(35, 25, 6, {0, 0.5, 0});
        const std::uint64_t drawn = looking.view().pictures_drawn();
        const auto move = [&](Point at, PointerKind kind) {
            PointerEvent event;
            event.kind = kind, event.position = at;
            looking.h.step({event});
        };
        const auto shown = [&] {
            std::vector<Color> out;
            const auto& pixels = looking.h.pixels();
            for (int y = 0; y < pixels.height(); ++y)
                for (int x = 0; x < pixels.width(); ++x) out.push_back(Color{static_cast<float>(pixels.row(y)[x].r), static_cast<float>(pixels.row(y)[x].g), static_cast<float>(pixels.row(y)[x].b), 1});
            return out;
        };
        const auto rest = shown();
        const Point crate = *looking.view().screen_of({0, 0.5, 0}), post = *looking.view().screen_of({2, 0.5, 0});
        move(crate, PointerKind::move);
        const auto over = shown();
        expect(over != rest) << "the crate under the pointer is outlined";
        move(post, PointerKind::move);
        expect(shown() != over && shown() != rest) << "then the post";
        move({2, 2}, PointerKind::move);
        expect(shown() == rest) << "nothing under it, nothing outlined";
        expect(eq(looking.view().pictures_drawn(), drawn)) << "the picture stays";
        expect(looking.view().shown_at(post, {}).get("part")->as_string() == "side");
    };
}};
