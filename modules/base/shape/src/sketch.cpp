// mlibs.shape:sketch — a sketch's elements, and the region its lines, arcs and circles go round.
module mlibs.shape;

import std;
import mlibs.geom;
import mlibs.math;
import mlibs.message;

namespace mlibs::shape {

namespace text = mlibs::message;

namespace {

double apart(Vec2d one, Vec2d other) noexcept { return std::sqrt((other.x - one.x) * (other.x - one.x) + (other.y - one.y) * (other.y - one.y)); }

}  // namespace

std::string_view name_of(Relation relation) noexcept {
    constexpr std::array<std::string_view, 10> names{"coincident", "horizontal", "vertical", "parallel", "equal", "tangent", "distance", "radius", "angle", "fixed"};
    return names[static_cast<std::size_t>(relation) % names.size()];
}

Id Sketch::next() const noexcept {
    Id out = 0;
    for (const Element& element : elements) out = std::max(out, element.id);
    for (const Constraint& constraint : constraints) out = std::max(out, constraint.id);
    return out + 1;
}
Id Sketch::point(Vec2d at, std::string name) {
    elements.push_back({.id = next(), .kind = Kind::point, .at = at, .name = std::move(name)});
    return elements.back().id;
}
Id Sketch::line(Id from, Id to, std::string name) {
    elements.push_back({.id = next(), .kind = Kind::line, .of = {from, to, 0}, .name = std::move(name)});
    return elements.back().id;
}
Id Sketch::arc(Id middle, Id from, Id to, bool clockwise, std::string name) {
    elements.push_back({.id = next(), .kind = Kind::arc, .of = {middle, from, to}, .clockwise = clockwise, .name = std::move(name)});
    return elements.back().id;
}
Id Sketch::circle(Id middle, double radius, std::string name) {
    elements.push_back({.id = next(), .kind = Kind::circle, .of = {middle, 0, 0}, .radius = radius, .name = std::move(name)});
    return elements.back().id;
}
Id Sketch::constrain(Relation relation, Id first, Id second) {
    constraints.push_back({next(), relation, {first, second}, {}});
    return constraints.back().id;
}
Id Sketch::dimension(Relation relation, Value value, Id first, Id second) {
    constraints.push_back({next(), relation, {first, second}, std::move(value)});
    return constraints.back().id;
}
void Sketch::set(std::string_view parameter, double value) {
    for (Parameter& each : parameters)
        if (each.name == parameter) {
            each.value = value;
            return;
        }
    parameters.push_back({std::string(parameter), value});
}
const Element* Sketch::element(Id id) const noexcept {
    const auto found = std::ranges::find(elements, id, &Element::id);
    return found == elements.end() ? nullptr : &*found;
}
Element* Sketch::element(Id id) noexcept {
    const auto found = std::ranges::find(elements, id, &Element::id);
    return found == elements.end() ? nullptr : &*found;
}

std::expected<mlibs::geom::Region, std::string> region_of(const Sketch& sketch, std::string_view step) {
    namespace geom = mlibs::geom;
    // Where each element is, and how large the drawing.
    Vec2d low{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()}, high{-low.x, -low.y};
    for (const Element& element : sketch.elements) {
        if (element.kind != Kind::point) continue;
        low = {std::min(low.x, element.at.x), std::min(low.y, element.at.y)}, high = {std::max(high.x, element.at.x), std::max(high.y, element.at.y)};
    }
    double size = std::max(high.x - low.x, high.y - low.y);
    for (const Element& element : sketch.elements)
        if (element.kind == Kind::circle) size = std::max(size, element.radius);
    if (!(size > 0)) size = 1;

    // The places the edges end at: points that are one place (coincident, or shared) are one.
    std::vector<Vec2d> places;
    const auto place = [&](Vec2d at) {
        for (std::size_t which = 0; which < places.size(); ++which)
            if (apart(places[which], at) <= 1e-9 * size) return which;
        places.push_back(at);
        return places.size() - 1;
    };
    struct Drawn {
        const Element* element;
        std::size_t    from, to;
        Vec2d          middle;
    };
    std::vector<Drawn> drawn;
    geom::Region out;
    const auto name = [&](const Element& element) {
        constexpr std::array<std::string_view, 4> kinds{"point", "line", "arc", "circle"};
        std::string called = element.name.empty() ? text::format("{}-{}", kinds[static_cast<std::size_t>(element.kind)], element.id) : element.name;
        if (!step.empty()) called = std::string(step) + "." + called;
        const auto known = std::ranges::find(out.parts, called);
        const auto number = static_cast<std::uint32_t>(known - out.parts.begin());
        if (known == out.parts.end()) out.parts.push_back(std::move(called));
        return number;
    };
    const auto point_of = [&](const Element& element, std::size_t which) -> std::expected<Vec2d, std::string> {
        const Element* point = sketch.element(element.of[which]);
        if (!point || point->kind != Kind::point) return std::unexpected(text::format("element {} names point {}, which there is not", element.id, element.of[which]));
        return point->at;
    };
    for (const Element& element : sketch.elements) {
        if (element.kind == Kind::point) continue;
        if (element.kind == Kind::circle) {
            const auto middle = point_of(element, 0);
            if (!middle) return std::unexpected(middle.error());
            const Vec2d from{middle->x + element.radius, middle->y};
            out.contours.push_back({from, {{.kind = geom::Edge::Kind::arc, .to = from, .first = *middle, .part = name(element)}}});
            continue;
        }
        const std::size_t first = element.kind == Kind::line ? 0 : 1;
        const auto from = point_of(element, first), to = point_of(element, first + 1);
        if (!from) return std::unexpected(from.error());
        if (!to) return std::unexpected(to.error());
        Drawn one{&element, place(*from), place(*to), {}};
        if (element.kind == Kind::arc) {
            const auto middle = point_of(element, 0);
            if (!middle) return std::unexpected(middle.error());
            one.middle = *middle;
        }
        if (one.from == one.to) return std::unexpected(text::format("element {} has no length (its ends are one place): remove it, or draw a circle", element.id));
        drawn.push_back(one);
    }
    // An arc's end put on the circle its start is on (the solve leaves them as near as it solves).
    for (const Drawn& one : drawn) {
        if (one.element->kind != Kind::arc) continue;
        const double radius = apart(places[one.from], one.middle), end = apart(places[one.to], one.middle);
        if (std::abs(end - radius) > 1e-6 * size) return std::unexpected(text::format("arc {}: its ends are not as far from its middle: solve the sketch first", one.element->id));
        if (std::abs(end - radius) > 1e-12 * radius) places[one.to] = one.middle + (places[one.to] - one.middle) * (radius / end);
    }
    std::vector<std::vector<std::size_t>> at(places.size());
    for (std::size_t which = 0; which < drawn.size(); ++which) at[drawn[which].from].push_back(which), at[drawn[which].to].push_back(which);
    for (std::size_t where = 0; where < places.size(); ++where) {
        if (at[where].empty()) continue;
        if (at[where].size() == 1) return std::unexpected(text::format("element {} ends where nothing goes on: close the outline", drawn[at[where].front()].element->id));
        if (at[where].size() > 2)
            return std::unexpected(text::format("{} edges meet where element {} ends: which way the outline goes is not told; keep two there", at[where].size(), drawn[at[where].front()].element->id));
    }
    std::vector<bool> used(drawn.size(), false);
    for (std::size_t start = 0; start < drawn.size(); ++start) {
        if (used[start]) continue;
        geom::Contour contour{places[drawn[start].from], {}};
        std::size_t current = start, where = drawn[start].from;
        while (!used[current]) {
            used[current] = true;
            const Drawn& one = drawn[current];
            const bool forward = one.from == where;
            const std::size_t end = forward ? one.to : one.from;
            geom::Edge edge{.kind = geom::Edge::Kind::line, .to = places[end], .part = name(*one.element)};
            if (one.element->kind == Kind::arc) {
                edge.kind = geom::Edge::Kind::arc, edge.first = one.middle;
                edge.clockwise = forward ? one.element->clockwise : !one.element->clockwise;
            }
            contour.edges.push_back(edge);
            where = end;
            current = at[where][0] == current ? at[where][1] : at[where][0];
        }
        out.contours.push_back(std::move(contour));
    }
    // Drawn as `combine` draws: what the contours go round an odd number of times, outlines one way and holes the other.
    return geom::combine(out, {}, geom::Combine::unite);
}

}  // namespace mlibs::shape
