// mlibs.shape:steps — the list evaluated, and the measures.
module mlibs.shape;

import std;
import mlibs.geom;
import mlibs.math;
import mlibs.message;

namespace mlibs::shape {

namespace text = mlibs::message;

namespace {

namespace geom = mlibs::geom;

struct Edged {
    Vec2d      from;
    geom::Edge edge;
};
// The edges of one part, or why there are none.
std::expected<std::vector<Edged>, std::string> edges_of(const Evaluated& part, std::string_view face) {
    std::vector<Edged> out;
    for (const geom::Contour& contour : part.region.contours) {
        Vec2d from = contour.from;
        for (const geom::Edge& edge : contour.edges) {
            if (part.region.parts[edge.part] == face) out.push_back({from, edge});
            from = edge.to;
        }
    }
    if (out.empty()) {
        std::string there = "top, bottom";
        for (const std::string& each : part.region.parts) there += ", " + each;
        return std::unexpected(text::format("there is no face \"{}\": there are {}", face, there));
    }
    return out;
}
// The circle all of a part is on.
struct Circle {
    Vec2d  middle;
    double radius = 0;
};
std::expected<Circle, std::string> circle_of(const Evaluated& part, std::string_view face) {
    const auto edges = edges_of(part, face);
    if (!edges) return std::unexpected(edges.error());
    std::optional<Circle> out;
    for (const Edged& each : *edges) {
        if (each.edge.kind != geom::Edge::Kind::arc) return std::unexpected(text::format("face \"{}\" is not round: measure its distance to another face", face));
        const double dx = each.from.x - each.edge.first.x, dy = each.from.y - each.edge.first.y, radius = std::sqrt(dx * dx + dy * dy);
        if (!out) out = {each.edge.first, radius};
        else if (std::abs(out->radius - radius) > 1e-9 * radius || std::abs(out->middle.x - each.edge.first.x) > 1e-9 * radius || std::abs(out->middle.y - each.edge.first.y) > 1e-9 * radius)
            return std::unexpected(text::format("face \"{}\" is of more than one circle: give its arcs names of their own", face));
    }
    return *out;
}

}  // namespace

void Steps::set(std::string_view parameter, double value) {
    for (Parameter& each : parameters)
        if (each.name == parameter) {
            each.value = value;
            return;
        }
    parameters.push_back({std::string(parameter), value});
}

std::expected<Evaluated, Unsolved> evaluate(const Steps& steps, const Evaluated* from) {
    Evaluated out;
    std::size_t sketched = 0;
    // What the steps before made, then what a run of steps of one `how` draws: combined at once when the run ends, for
    // what their edges cost, not once a step (a plate less forty holes is one combining, not forty).
    std::vector<geom::Region> run{geom::Region{}};
    geom::Combine how = geom::Combine::unite;
    std::size_t first = 0;
    const auto combined = [&](std::size_t end) -> std::expected<void, Unsolved> {
        if (run.size() == 1) return {};
        auto made = geom::combine(std::span<const geom::Region>(run), how);
        if (!made) {
            const std::string which = end == first + 1 ? text::format("step {}", end) : text::format("steps {} to {}", first + 1, end);
            return std::unexpected(Unsolved{which + ": " + made.error(), {}});
        }
        run.assign(1, std::move(*made));
        return {};
    };
    for (std::size_t at = 0; at < steps.steps.size(); ++at) {
        const Step& step = steps.steps[at];
        const std::string where = step.name.empty() ? text::format("step {}", at + 1) : text::format("step {} ({})", at + 1, step.name);
        const auto refused = [&](std::string reason, std::vector<Id> ids = {}) { return std::unexpected(Unsolved{where + ": " + std::move(reason), std::move(ids)}); };
        geom::Region drawn;
        if (const Sketch* given = std::get_if<Sketch>(&step.drawn)) {
            Sketch sketch = *given;
            for (const Parameter& parameter : steps.parameters) sketch.set(parameter.name, parameter.value);
            const Sketch* before = from && sketched < from->sketches.size() ? &from->sketches[sketched].sketch : nullptr;
            auto solved = solve(sketch, before);
            if (!solved) return refused(solved.error().reason, solved.error().contradicting);
            auto region = region_of(solved->sketch, step.name);
            if (!region) return refused(region.error());
            drawn = std::move(*region);
            out.sketches.push_back(std::move(*solved));
            ++sketched;
        } else {
            drawn = std::get<geom::Region>(step.drawn);
        }
        if (const auto good = geom::check(drawn); !good) return refused(good.error());
        const geom::Combine mine = at == 0 ? geom::Combine::unite : step.how;
        if (mine != how) {
            if (auto done = combined(at); !done) return std::unexpected(done.error());
            how = mine, first = at;
        }
        run.push_back(std::move(drawn));
    }
    if (auto done = combined(steps.steps.size()); !done) return std::unexpected(done.error());
    out.region = std::move(run.front());
    out.thickness = steps.thickness.number;
    if (!steps.thickness.parameter.empty()) {
        const auto found = std::ranges::find(steps.parameters, steps.thickness.parameter, &Parameter::name);
        if (found == steps.parameters.end()) return std::unexpected(Unsolved{text::format("the thickness is \"{}\", a parameter there is not: set it", steps.thickness.parameter), {}});
        out.thickness = found->value;
    }
    if (!(out.thickness >= 0) || !std::isfinite(out.thickness)) return std::unexpected(Unsolved{text::format("a thickness of {}: 0 (flat) or more", out.thickness), {}});
    return out;
}

double area(const Evaluated& part) { return geom::area(part.region); }
double volume(const Evaluated& part) { return geom::area(part.region) * part.thickness; }
mlibs::math::Vec3d centroid(const Evaluated& part) {
    const Vec2d flat = geom::centroid(part.region);
    return {flat.x, flat.y, part.thickness / 2};
}
std::expected<double, std::string> radius(const Evaluated& part, std::string_view face) {
    const auto circle = circle_of(part, face);
    if (!circle) return std::unexpected(circle.error());
    return circle->radius;
}
std::expected<Vec2d, std::string> middle(const Evaluated& part, std::string_view face) {
    const auto circle = circle_of(part, face);
    if (!circle) return std::unexpected(circle.error());
    return circle->middle;
}

std::expected<geom::Between, std::string> distance(const Evaluated& part, std::string_view one, std::string_view other) {
    if (one == other) return std::unexpected(text::format("\"{}\" twice: name two faces", one));
    const auto flat = [](std::string_view face) { return face == "top" || face == "bottom"; };
    if (flat(one) && flat(other)) return geom::Between{part.thickness, {}, {}};
    if (flat(one) || flat(other)) {
        const auto wall = edges_of(part, flat(one) ? other : one);
        if (!wall) return std::unexpected(wall.error());
        return geom::Between{0, wall->front().from, wall->front().from};
    }
    const auto first = edges_of(part, one), second = edges_of(part, other);
    if (!first) return std::unexpected(first.error());
    if (!second) return std::unexpected(second.error());
    geom::Between out{std::numeric_limits<double>::infinity(), {}, {}};
    for (const Edged& mine : *first)
        for (const Edged& theirs : *second)
            if (const geom::Between found = geom::distance_between(mine.from, mine.edge, theirs.from, theirs.edge); found.length < out.length) out = found;
    return out;
}

}  // namespace mlibs::shape
