// A part by its steps (`:steps`): a plate with four holes from a sketch with dimensions, measured in closed form to 10⁻⁹;
// a dimension changed, everything following and every face keeping its name; combined with a region; the shape a view
// shows; the refusals with the step they are of.
import std;
import mlibs.shape;
import mlibs.math;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace shape = mlibs::shape;
namespace geom = mlibs::geom;
namespace math = mlibs::math;
using shape::Id, shape::Relation, math::Vec2d;

namespace {

constexpr double pi = std::numbers::pi;
bool close_to(double value, double wanted, double share = 1e-9) { return std::abs(value - wanted) <= share * std::max(1.0, std::abs(wanted)); }

// A plate "width" by "height" with its sides "front", "right", "back" and "left", drawn roughly.
shape::Sketch outline() {
    shape::Sketch s;
    const Id a = s.point({0, 0}), b = s.point({100, 1}), c = s.point({101, 70}), d = s.point({1, 69});
    const Id front = s.line(a, b, "front"), right = s.line(b, c, "right"), back = s.line(c, d, "back"), left = s.line(d, a, "left");
    s.constrain(Relation::horizontal, front), s.constrain(Relation::horizontal, back);
    s.constrain(Relation::vertical, right), s.constrain(Relation::vertical, left);
    s.dimension(Relation::distance, "width", a, b), s.dimension(Relation::distance, "height", a, d);
    // Four holes, "hole" across, "inset" from the sides they are near.
    const std::array<std::pair<Id, Id>, 4> near{{{front, left}, {front, right}, {back, right}, {back, left}}};
    const std::array<Vec2d, 4> drawn{{{9, 9}, {91, 11}, {90, 61}, {11, 59}}};
    for (std::size_t each = 0; each < 4; ++each) {
        const Id middle = s.point(drawn[each]);
        const Id hole = s.circle(middle, 3, std::format("hole-{}", each + 1));
        s.dimension(Relation::radius, "hole", hole);
        s.dimension(Relation::distance, "inset", middle, near[each].first), s.dimension(Relation::distance, "inset", middle, near[each].second);
    }
    return s;
}
shape::Steps plate() {
    shape::Steps out{.steps = {{outline()}}, .thickness = "thick"};
    out.set("width", 120), out.set("height", 80), out.set("inset", 10), out.set("hole", 4), out.set("thick", 6);
    return out;
}
std::set<std::string> faces(const shape::Evaluated& part) { return {part.region.parts.begin(), part.region.parts.end()}; }

}  // namespace

static UTest cases{"mlibs.shape part", [] {

    "a plate with four holes: its area, volume, centroid, pitch and radius in closed form"_test = [] {
        const auto part = shape::evaluate(plate());
        expect(part.has_value()) << (part ? "" : part.error().reason);
        if (!part) return;
        const double face = 120 * 80 - 4 * pi * 16;
        expect(close_to(shape::area(*part), face)) << shape::area(*part);
        expect(close_to(shape::volume(*part), face * 6)) << shape::volume(*part);
        expect(faces(*part) == std::set<std::string>{"front", "right", "back", "left", "hole-1", "hole-2", "hole-3", "hole-4"});
        for (const std::string_view hole : {"hole-1", "hole-2", "hole-3", "hole-4"}) expect(close_to(*shape::radius(*part, hole), 4));
        const Vec2d one = *shape::middle(*part, "hole-1"), two = *shape::middle(*part, "hole-2");
        expect(close_to(std::hypot(two.x - one.x, two.y - one.y), 100)) << std::hypot(two.x - one.x, two.y - one.y);
        expect(close_to(shape::distance(*part, "hole-1", "left")->length, 6) && close_to(shape::distance(*part, "hole-1", "hole-2")->length, 92));
        expect(close_to(shape::distance(*part, "left", "right")->length, 120));
        expect(close_to(shape::distance(*part, "top", "bottom")->length, 6) && shape::distance(*part, "top", "hole-1")->length == 0);
        // The face's middle: the four holes are symmetric about it.
        const Vec2d corner = *shape::middle(*part, "hole-1");
        const math::Vec3d centre = shape::centroid(*part);
        expect(close_to(centre.x, corner.x + 50) && close_to(centre.y, corner.y + 30) && close_to(centre.z, 3));
        expect(!shape::radius(*part, "left").has_value() && shape::radius(*part, "left").error().contains("not round"));
        expect(!shape::radius(*part, "hole-9").has_value() && shape::radius(*part, "hole-9").error().contains("there are top, bottom, "));
        expect(!shape::distance(*part, "left", "left").has_value());
    };

    "a dimension changed: the outline, the solid and the measures follow, each face keeps its name; twice the same bits"_test = [] {
        shape::Steps steps = plate();
        const auto before = shape::evaluate(steps);
        steps.set("width", 150), steps.set("thick", 3), steps.set("hole", 5);
        const auto after = shape::evaluate(steps, &*before);
        expect(after.has_value()) << (after ? "" : after.error().reason);
        if (!after) return;
        expect(faces(*after) == faces(*before));
        expect(close_to(shape::area(*after), 150 * 80 - 4 * pi * 25) && close_to(shape::volume(*after), 3 * (150 * 80 - 4 * pi * 25))) << shape::area(*after);
        expect(close_to(shape::distance(*after, "hole-1", "hole-2")->length, 130 - 10)) << shape::distance(*after, "hole-1", "hole-2")->length;
        expect(close_to(*shape::radius(*after, "hole-3"), 5));
        const auto once = shape::evaluate(plate()), twice = shape::evaluate(plate());
        expect(once->region == twice->region && once->sketches[0].sketch == twice->sketches[0].sketch) << "the same bits";
    };

    "steps in one list: a sketch, a region taken from it, one added; flat without a thickness"_test = [] {
        shape::Steps steps = plate();
        steps.steps.push_back({geom::disc({60, 40}, 15, "bore"), geom::Combine::subtract});
        steps.steps.push_back({geom::rectangle({200, 0}, {210, 10}), geom::Combine::unite});
        steps.thickness = 0;
        const auto flat = shape::evaluate(steps);
        expect(flat.has_value()) << (flat ? "" : flat.error().reason);
        if (!flat) return;
        expect(eq(flat->thickness, 0.0) && close_to(shape::area(*flat), 120 * 80 - 4 * pi * 16 - pi * 225 + 100));
        expect(shape::volume(*flat) == 0 && faces(*flat).contains("bore") && faces(*flat).contains("lower"));
        // Two sketches whose elements are alike are told apart by their steps' names.
        shape::Sketch dot, other;
        dot.circle(dot.point({30, 40}), 2);
        other.circle(other.point({90, 40}), 2);
        shape::Steps two{.steps = {{outline()}, {dot, geom::Combine::subtract, "drill"}, {other, geom::Combine::subtract, "pin"}}};
        two.set("width", 120), two.set("height", 80), two.set("inset", 10), two.set("hole", 4);
        const auto named = shape::evaluate(two);
        expect(named.has_value()) << (named ? "" : named.error().reason);
        if (named) expect(faces(*named).contains("drill.circle-2") && faces(*named).contains("pin.circle-2")) << faces(*named).size();
    };

    "the shape a view shows: its faces named, the same names before and after a dimension changes"_test = [] {
        shape::Steps steps = plate();
        const auto before = shape::evaluate(steps);
        steps.set("width", 140);
        const auto after = shape::evaluate(steps);
        for (const shape::Evaluated* part : {&*before, &*after}) {
            const auto view = part->shape();
            const auto drawn = view->drawn_for({.eye = {60, 40, 400}, .pixels = 900}, nullptr);
            std::set<std::string> names;
            for (std::uint32_t triangle = 0; triangle < drawn->mesh.mesh.triangles(); ++triangle) names.insert(view->part_name(geom::part_of(drawn->mesh, triangle)));
            std::set<std::string> wanted = faces(*part);
            wanted.insert("top"), wanted.insert("bottom");
            expect(names == wanted) << names.size();
        }
        expect(close_to(before->shape()->bounds().high.x - before->shape()->bounds().low.x, 120, 1e-6));
    };

    "what is wrong is told with its step"_test = [] {
        shape::Steps steps = plate();
        steps.set("width", 120);
        std::get<shape::Sketch>(steps.steps[0].drawn).dimension(Relation::distance, 100, 1, 2);
        const auto conflict = shape::evaluate(steps);
        expect(!conflict.has_value() && conflict.error().reason.starts_with("step 1: these constraints cannot all hold") && conflict.error().contradicting.size() == 2u) << conflict.error().reason;
        shape::Steps thin = plate();
        thin.thickness = "depth";
        expect(shape::evaluate(thin).error().reason.contains("\"depth\""));
        thin.thickness = -1;
        expect(shape::evaluate(thin).error().reason.contains("0 (flat) or more"));
        shape::Sketch open;
        open.line(open.point({0, 0}), open.point({1, 0}));
        const auto refused = shape::evaluate({.steps = {{geom::disc({0, 0}, 5)}, {open, geom::Combine::unite, "slot"}}});
        expect(!refused && refused.error().reason.starts_with("step 2 (slot): ")) << refused.error().reason;
    };

    "a plate less two hundred holes: a run of one kind combined at once, the same as one step after another"_test = [] {
        shape::Steps steps{.steps = {{geom::rectangle({0, 0}, {400, 200})}}, .thickness = 6};
        for (std::size_t each = 0; each < 200; ++each) {
            const Vec2d middle{10 + 20.0 * static_cast<double>(each % 20), 10 + 20.0 * static_cast<double>(each / 20)};
            steps.steps.push_back({geom::disc(middle, 4, std::format("hole-{}", each + 1)), geom::Combine::subtract});
        }
        // Another kind after them, and the first again: each run ends where the kind changes.
        steps.steps.push_back({geom::disc({400, 100}, 30, "lug"), geom::Combine::unite});
        steps.steps.push_back({geom::disc({410, 100}, 8, "eye"), geom::Combine::subtract});
        const auto begun = std::chrono::steady_clock::now();
        const auto part = shape::evaluate(steps);
        const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count();
        expect(part.has_value()) << (part ? "" : part.error().reason);
        if (!part) return;
        geom::Region folded;
        for (const shape::Step& step : steps.steps) folded = *geom::combine(folded, std::get<geom::Region>(step.drawn), folded.contours.empty() ? geom::Combine::unite : step.how);
        const double after = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count() - took;
        std::println("    203 steps: {:.2f} ms combined in runs, {:.2f} ms one after another", took, after);
        expect(part->region.parts == folded.parts) << part->region.parts.size() << " parts, " << folded.parts.size();
        expect(part->region.contours.size() == folded.contours.size()) << part->region.contours.size();
        expect(close_to(geom::area(part->region), geom::area(folded))) << geom::area(part->region) << " and " << geom::area(folded);
        const Vec2d one = geom::centroid(part->region), other = geom::centroid(folded);
        expect(close_to(one.x, other.x) && close_to(one.y, other.y));
    };
}};
