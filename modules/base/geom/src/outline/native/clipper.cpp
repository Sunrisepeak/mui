// The one unit that names Clipper2 (D-83): outlines flattened with marks, combined on an integer
// grid.
module mlibs.geom.outline;

import std;
import mlibs.geom;
import mcpplibs.mwrap.clipper2.usingz;

namespace mlibs::geom {

namespace {

namespace clip = Clipper2Lib;

struct Point2 {
    double x = 0, y = 0;
};

Point2 at(const Point& point) noexcept {
    return {point.x, point.y};
}

// A quadratic or cubic at t, from its Bernstein form (the same arithmetic everywhere: no
// contraction here).
Point2 bezier(std::span<const Point2> control, double t) noexcept {
    const double u = 1 - t;
    if (control.size() == 3)
        return {u * u * control[0].x + 2 * u * t * control[1].x + t * t * control[2].x,
                u * u * control[0].y + 2 * u * t * control[1].y + t * t * control[2].y};
    return {u * u * u * control[0].x + 3 * u * u * t * control[1].x + 3 * u * t * t * control[2].x +
                t * t * t * control[3].x,
            u * u * u * control[0].y + 3 * u * u * t * control[1].y + 3 * u * t * t * control[2].y +
                t * t * t * control[3].y};
}

// How many chords a curve needs for `tolerance` (Wang's bound on the second differences), at most
// 1024.
std::size_t chords(std::span<const Point2> control, double tolerance) noexcept {
    double most = 0;
    for (std::size_t at = 0; at + 2 < control.size(); ++at) {
        const double dx = control[at].x - 2 * control[at + 1].x + control[at + 2].x;
        const double dy = control[at].y - 2 * control[at + 1].y + control[at + 2].y;
        most = std::max(most, std::sqrt(dx * dx + dy * dy));
    }
    const double degree = static_cast<double>(control.size() - 1);
    const double needed = std::ceil(std::sqrt(degree * (degree - 1) / 8 * most / tolerance));
    return static_cast<std::size_t>(std::clamp(needed, 1.0, 1024.0));
}

// The flattened points of both outlines, each with its origin; a polygon is a run of them.
struct Marked {
    std::vector<Origin> origins;
    std::vector<Point2> points;
    std::vector<std::size_t> starts,
        closes;  // each contour's first point, and the verb that closes it
};

std::expected<clip::Paths64, std::string> flatten(PathView path, Origin::Source source,
                                                  double tolerance, double grid, Marked& marked) {
    if (const auto checked = inspect_path(path); !checked)
        return std::unexpected(std::format("the {} outline is not a path: {}",
                                           source == Origin::Source::first ? "first" : "second",
                                           describe(checked.error().code).text));
    clip::Paths64 out;
    clip::Path64* contour = nullptr;
    Point2 current{}, start{};
    std::size_t point = 0;
    const double limit = 4.0e18 * grid;  // keeps x / grid well inside int64
    std::string refused;
    const auto add = [&](Point2 where, std::size_t verb, double t) {
        if (!(std::abs(where.x) < limit && std::abs(where.y) < limit)) {
            refused = std::format("verb {}: a coordinate too large for a grid of {}", verb, grid);
            return;
        }
        const auto index = static_cast<clip::z_type>(marked.origins.size());
        const auto own = marked.origins.size();
        marked.origins.push_back({source, verb, t, {own, own, own, own}});
        marked.points.push_back(where);
        contour->emplace_back(static_cast<std::int64_t>(std::llround(where.x / grid)),
                              static_cast<std::int64_t>(std::llround(where.y / grid)), index);
    };
    // A drawing verb after a close begins a new contour at the closed one's start (the paths'
    // rule).
    const auto open_contour = [&] {
        out.emplace_back();
        contour = &out.back();
        marked.starts.push_back(marked.origins.size());
        marked.closes.push_back(path.verbs.size());
    };
    const auto begin_after_close = [&](std::size_t verb) {
        if (contour)
            return;
        open_contour();
        add(start, verb, 0);
    };
    for (std::size_t verb = 0; verb < path.verbs.size() && refused.empty(); ++verb) {
        switch (path.verbs[verb]) {
            case PathVerb::move:
                current = start = at(path.points[point++]);
                open_contour();
                add(current, verb, 0);
                break;
            case PathVerb::line:
                begin_after_close(verb);
                current = at(path.points[point++]);
                add(current, verb, 1);
                break;
            case PathVerb::quad:
            case PathVerb::cubic:
                {
                    begin_after_close(verb);
                    const std::size_t count = path.verbs[verb] == PathVerb::quad ? 2 : 3;
                    std::array<Point2, 4> control{current};
                    for (std::size_t at_control = 0; at_control < count; ++at_control)
                        control[at_control + 1] = at(path.points[point++]);
                    const std::span<const Point2> curve(control.data(), count + 1);
                    const std::size_t steps = chords(curve, tolerance);
                    for (std::size_t step = 1; step <= steps; ++step) {
                        const double t = static_cast<double>(step) / static_cast<double>(steps);
                        add(step == steps ? curve.back() : bezier(curve, t), verb, t);
                    }
                    current = curve.back();
                    break;
                }
            case PathVerb::close:
                current = start;
                if (contour)
                    marked.closes.back() = verb;
                contour = nullptr;
                break;
        }
    }
    if (!refused.empty())
        return std::unexpected(refused);
    std::erase_if(out, [](const clip::Path64& one) { return one.size() < 3; });
    return out;
}

clip::FillRule rule_of(FillRule rule) noexcept {
    return rule == FillRule::even_odd ? clip::FillRule::EvenOdd : clip::FillRule::NonZero;
}

clip::ClipType type_of(Combine2D how) noexcept {
    switch (how) {
        case Combine2D::unite:
            return clip::ClipType::Union;
        case Combine2D::subtract:
            return clip::ClipType::Difference;
        case Combine2D::intersect:
            return clip::ClipType::Intersection;
        case Combine2D::exclude:
            return clip::ClipType::Xor;
    }
    return clip::ClipType::Union;
}

// What Clipper2 asks for each point it makes: a crossing's origin, the two segments it lies on; its
// Z is its place among the crossings, negated, from 1.
clip::ZCallback64 recorder(std::vector<Origin>& crossings) {
    return [&crossings](const clip::Point64& first_bottom, const clip::Point64& first_top,
                        const clip::Point64& second_bottom, const clip::Point64& second_top,
                        clip::Point64& made) {
        Origin crossing{Origin::Source::crossing, 0, 0, {}};
        const auto end = [](const clip::Point64& point) {
            return point.z >= 0 ? static_cast<std::size_t>(point.z)
                                : std::numeric_limits<std::size_t>::max();
        };
        crossing.ends = {end(first_bottom), end(first_top), end(second_bottom), end(second_top)};
        crossings.push_back(crossing);
        made.z = -static_cast<clip::z_type>(crossings.size());
    };
}

Combined combined_of(const clip::Paths64& result, const Marked& marked,
                     const std::vector<Origin>& crossings, double grid) {
    Combined out;
    out.ends = marked.origins;
    out.contour_starts = marked.starts;
    out.contour_closes = marked.closes;
    out.grid = grid;
    for (const auto& contour : result) {
        for (std::size_t at = 0; at < contour.size(); ++at) {
            const auto& point = contour[at];
            out.path.verbs.push_back(at == 0 ? PathVerb::move : PathVerb::line);
            out.path.points.push_back({static_cast<float>(static_cast<double>(point.x) * grid),
                                       static_cast<float>(static_cast<double>(point.y) * grid)});
            if (point.z >= 0 && static_cast<std::size_t>(point.z) < marked.origins.size())
                out.origins.push_back(marked.origins[static_cast<std::size_t>(point.z)]);
            else if (point.z < 0 && static_cast<std::size_t>(-point.z) <= crossings.size())
                out.origins.push_back(crossings[static_cast<std::size_t>(-point.z) - 1]);
            else
                out.origins.push_back({Origin::Source::crossing,
                                       0,
                                       0,
                                       {std::numeric_limits<std::size_t>::max(),
                                        std::numeric_limits<std::size_t>::max(),
                                        std::numeric_limits<std::size_t>::max(),
                                        std::numeric_limits<std::size_t>::max()}});
        }
        if (!contour.empty())
            out.path.verbs.push_back(PathVerb::close);
    }
    return out;
}

}  // namespace

std::expected<Combined, std::string> combine(PathView first, PathView second, Combine2D how,
                                             FillRule rule, OutlineOptions options) {
    if (!(options.tolerance > 0) || !(options.grid > 0))
        return std::unexpected(std::string("a tolerance and a grid above 0"));
    Marked marked;
    auto subject = flatten(first, Origin::Source::first, options.tolerance, options.grid, marked);
    if (!subject)
        return std::unexpected(subject.error());
    auto other = flatten(second, Origin::Source::second, options.tolerance, options.grid, marked);
    if (!other)
        return std::unexpected(other.error());

    // A crossing's origin: the two segments it lies on. Clipper2 asks for each point it makes.
    std::vector<Origin> crossings;
    clip::Clipper64 clipper;
    clipper.SetZCallback(recorder(crossings));
    clipper.AddSubject(*subject);
    clipper.AddClip(*other);
    clip::Paths64 result;
    if (!clipper.Execute(type_of(how), rule_of(rule), result))
        return std::unexpected(std::string("the outlines could not be combined"));

    return combined_of(result, marked, crossings, options.grid);
}

std::expected<Combined, std::string> offset(PathView outline, double distance,
                                            OffsetOptions options) {
    const OutlineOptions& outline_options = options.outline;
    if (!(outline_options.tolerance > 0) || !(outline_options.grid > 0))
        return std::unexpected(std::string("a tolerance and a grid above 0"));
    if (!std::isfinite(distance))
        return std::unexpected(std::format("an offset of {} (a finite distance)", distance));
    if (!(options.miter_limit >= 1))
        return std::unexpected(
            std::format("a miter limit of {} (at least 1)", options.miter_limit));
    Marked marked;
    auto paths = flatten(outline, Origin::Source::first, outline_options.tolerance,
                         outline_options.grid, marked);
    if (!paths)
        return std::unexpected(paths.error());
    if (options.ends != Ends::closed) {
        // An open line keeps its every point (a two-point line is a line).
        paths.value().clear();
        clip::Path64* contour = nullptr;
        for (std::size_t index = 0; index < marked.points.size(); ++index) {
            if (std::ranges::binary_search(marked.starts, index)) {
                paths->emplace_back();
                contour = &paths->back();
            }
            contour->emplace_back(static_cast<std::int64_t>(
                                      std::llround(marked.points[index].x / outline_options.grid)),
                                  static_cast<std::int64_t>(
                                      std::llround(marked.points[index].y / outline_options.grid)),
                                  static_cast<clip::z_type>(index));
        }
        std::erase_if(*paths, [](const clip::Path64& one) { return one.size() < 2; });
    }
    const auto join = [&] {
        switch (options.join) {
            case Join::round:
                return clip::JoinType::Round;
            case Join::bevel:
                return clip::JoinType::Bevel;
            case Join::square:
                return clip::JoinType::Square;
            case Join::miter:
                break;
        }
        return clip::JoinType::Miter;
    }();
    const auto ends = [&] {
        switch (options.ends) {
            case Ends::joined:
                return clip::EndType::Joined;
            case Ends::butt:
                return clip::EndType::Butt;
            case Ends::square:
                return clip::EndType::Square;
            case Ends::round:
                return clip::EndType::Round;
            case Ends::closed:
                break;
        }
        return clip::EndType::Polygon;
    }();
    std::vector<Origin> crossings;
    clip::ClipperOffset offsetter(options.miter_limit,
                                  outline_options.tolerance / outline_options.grid);
    offsetter.SetZCallback(recorder(crossings));
    offsetter.AddPaths(*paths, join, ends);
    clip::Paths64 result;
    offsetter.Execute(distance / outline_options.grid, result);
    return combined_of(result, marked, crossings, outline_options.grid);
}

double enclosed_area(PathView outline, FillRule rule, float tolerance) {
    // A grid well below the tolerance, so the area is the flattening's to within it.
    const double grid = std::min(1.0 / 4096, static_cast<double>(tolerance) / 16);
    Marked marked;
    auto paths = flatten(outline, Origin::Source::first, tolerance, grid, marked);
    if (!paths)
        return 0;
    clip::Clipper64 clipper;
    clipper.AddSubject(*paths);
    clip::Paths64 merged;
    clipper.Execute(clip::ClipType::Union, rule_of(rule), merged);
    double area = 0;
    for (const auto& contour : merged)
        area += clip::Area(contour);
    return std::abs(area) * grid * grid;
}

}  // namespace mlibs::geom
