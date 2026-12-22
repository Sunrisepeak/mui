// The one unit that names Clipper2 (D-83): an outline's chords moved on an integer grid.
module mlibs.geom.offset;

import std;
import mlibs.geom;
import mcpplibs.mwrap.clipper2;

namespace mlibs::geom {

namespace {

namespace clip = Clipper2Lib;

clip::JoinType join_of(Join join) noexcept {
    switch (join) {
    case Join::miter: return clip::JoinType::Miter;
    case Join::round: return clip::JoinType::Round;
    case Join::bevel: return clip::JoinType::Bevel;
    case Join::square: return clip::JoinType::Square;
    }
    return clip::JoinType::Miter;
}
clip::EndType end_of(Ends ends) noexcept {
    switch (ends) {
    case Ends::closed: return clip::EndType::Polygon;
    case Ends::joined: return clip::EndType::Joined;
    case Ends::butt: return clip::EndType::Butt;
    case Ends::square: return clip::EndType::Square;
    case Ends::round: return clip::EndType::Round;
    }
    return clip::EndType::Polygon;
}

}  // namespace

std::expected<PathData, std::string> offset(PathView outline, double distance, OffsetOptions options) {
    if (!(options.tolerance > 0) || !(options.grid > 0)) return std::unexpected(std::string("a tolerance and a grid above 0"));
    if (!std::isfinite(distance)) return std::unexpected(std::format("an offset of {} (a finite distance)", distance));
    if (!(options.miter_limit >= 1)) return std::unexpected(std::format("a miter limit of {} (at least 1)", options.miter_limit));
    if (const auto checked = inspect_path(outline); !checked) return std::unexpected(std::format("the outline is not a path: {}", describe(checked.error().code).text));

    PathPolylines lines;
    flatten_path(outline, {}, lines, options.tolerance);
    const double limit = 4.0e18 * options.grid;  // keeps a coordinate over the grid well inside an int64
    const std::size_t fewest = options.ends == Ends::closed ? 3 : 2;
    clip::Paths64 contours;
    for (std::size_t which = 0; which < lines.starts.size(); ++which) {
        const std::size_t last = which + 1 < lines.starts.size() ? lines.starts[which + 1] : lines.points.size();
        clip::Path64 contour;
        for (std::size_t at = lines.starts[which]; at < last; ++at) {
            const Point& point = lines.points[at];
            if (!(std::abs(point.x) < limit && std::abs(point.y) < limit)) return std::unexpected(std::format("a coordinate too large for a grid of {}: {} {}", options.grid, point.x, point.y));
            contour.emplace_back(static_cast<std::int64_t>(std::llround(point.x / options.grid)), static_cast<std::int64_t>(std::llround(point.y / options.grid)));
        }
        if (contour.size() >= fewest) contours.push_back(std::move(contour));
    }
    clip::ClipperOffset offsetter(options.miter_limit, options.tolerance / options.grid);
    offsetter.AddPaths(contours, join_of(options.join), end_of(options.ends));
    clip::Paths64 moved;
    offsetter.Execute(distance / options.grid, moved);

    PathData out;
    for (const clip::Path64& contour : moved) {
        for (std::size_t at = 0; at < contour.size(); ++at) {
            out.verbs.push_back(at == 0 ? PathVerb::move : PathVerb::line);
            out.points.push_back({static_cast<float>(static_cast<double>(contour[at].x) * options.grid), static_cast<float>(static_cast<double>(contour[at].y) * options.grid)});
        }
        if (!contour.empty()) out.verbs.push_back(PathVerb::close);
    }
    return out;
}

}  // namespace mlibs::geom
