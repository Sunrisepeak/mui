// mstudio.vector: the subject `vector` — path data in, path data out, over mlibs.geom (see vector.cppm).
module mstudio.vector;

import std;
import openas;
import mlibs.geom;
import mlibs.geom.outline;
import mlibs.math;
import nlohmann.json;

namespace mstudio::vector {

namespace {

namespace geom = mlibs::geom;
using Json = nlohmann::json;
using meng::agent::Answer;
using meng::agent::Request;

void wrong(Answer& answer, std::string_view text) { answer.fail(openas::error_code::invalid_argument, text); }

// The request's path data, read; a problem says where the text stops being path data.
std::expected<geom::PathData, std::string> path_of(const Request& request, std::string_view name = "d") {
    const auto text = request[name].text();
    if (!text) return std::unexpected(std::format("`{}` is SVG path data: a text such as \"M0 0 L10 0 Z\"", name));
    auto parsed = geom::parse_path_data(*text);
    if (!parsed) return std::unexpected(std::format("`{}` stops being path data at character {}: {}", name, parsed.error().offset, parsed.error().message));
    return std::move(*parsed);
}
std::optional<geom::Point> point_of(const Request& request, std::string_view name) {
    const auto items = request[name].items();
    if (items.size() != 2 || !items[0].number() || !items[1].number()) return std::nullopt;
    const double x = *items[0].number(), y = *items[1].number();
    if (!std::isfinite(x) || !std::isfinite(y)) return std::nullopt;
    return geom::Point{static_cast<float>(x), static_cast<float>(y)};
}
std::optional<std::size_t> index_of(const Request& request, std::string_view name) {
    const auto value = request[name].integer();
    if (!value || *value < 0) return std::nullopt;
    return static_cast<std::size_t>(*value);
}

Json pair(geom::Point point) { return Json::array({point.x, point.y}); }

// The answer: the new path data, its anchors' count.
void answered(Answer& answer, const std::expected<geom::PathData, std::string>& made) {
    if (!made) return wrong(answer, made.error());
    answer.data(Json{{"d", geom::format_path_data(made->view())}, {"anchors", geom::anchors(made->view()).size()}, {"segments", geom::segments(made->view())}}.dump());
    answer.result();
}

void anchors(Answer& answer, const geom::PathData& path) {
    Json out = Json::array();
    for (const geom::Anchor& anchor : geom::anchors(path.view())) {
        Json one{{"at", pair(anchor.at)}, {"contour", anchor.contour}};
        if (anchor.in) one["in"] = pair(*anchor.in);
        if (anchor.out) one["out"] = pair(*anchor.out);
        const auto kind = anchor.kind();
        one["kind"] = kind == geom::AnchorKind::symmetric ? "symmetric" : kind == geom::AnchorKind::smooth ? "smooth" : "corner";
        out.push_back(std::move(one));
    }
    answer.data(Json{{"anchors", std::move(out)}, {"segments", geom::segments(path.view())}}.dump());
    answer.result();
}

void shape(Answer& answer, const Request& request) {
    const std::string kind = request["shape"].text().value_or("");
    if (kind != "rectangle" && kind != "ellipse" && kind != "polygon" && kind != "star")
        return wrong(answer, std::format("`{}` is no shape: rectangle, ellipse, polygon or star", kind));
    const auto at = point_of(request, "at");
    if (!at) return wrong(answer, "`at` is [x, y]: a rectangle's top left, the others' centre");
    const auto turn = static_cast<float>(request["turn"].number().value_or(0));
    if (kind == "rectangle" || kind == "ellipse") {
        const auto size = point_of(request, "size");
        if (!size || !(size->x > 0) || !(size->y > 0)) return wrong(answer, std::format("a{} has its `size`, [x, y] each more than 0", kind == "rectangle" ? " rectangle" : "n ellipse (its radii)"));
        if (kind == "ellipse") return answered(answer, geom::ellipse_path(*at, *size));
        const auto radius = request["radius"].number().value_or(0);
        if (!std::isfinite(radius) || radius < 0) return wrong(answer, "a rectangle's corner `radius` is 0 or more");
        return answered(answer, geom::rectangle_path({at->x, at->y, size->x, size->y}, static_cast<float>(radius)));
    }
    const auto radius = request["radius"].number();
    if (!radius) return wrong(answer, std::format("a {} has its `radius`", kind));
    if (kind == "polygon") {
        const auto sides = request["sides"].integer();
        if (!sides) return wrong(answer, "a polygon has its `sides`, 3 … 1024");
        return answered(answer, geom::polygon_path(*at, static_cast<float>(*radius), static_cast<int>(std::clamp<std::int64_t>(*sides, -1, 100000)), turn));
    }
    if (kind == "star") {
        const auto points = request["points"].integer();
        if (!points) return wrong(answer, "a star has its `points`, 2 … 512");
        const double inner = request["inner"].number().value_or(*radius / 2);
        return answered(answer, geom::star_path(*at, static_cast<float>(*radius), static_cast<float>(inner), static_cast<int>(std::clamp<std::int64_t>(*points, -1, 100000)), turn));
    }
    wrong(answer, std::format("`{}` is no shape: rectangle, ellipse, polygon or star", kind));
}

void pen(Answer& answer, const Request& request) {
    std::vector<geom::PenPoint> points;
    const auto given = request["points"];
    if (!given.is_array()) return wrong(answer, "`points` is a list: [{ at: [x, y], out?: [x, y] }, …]");
    for (const auto& item : given.items()) {
        const auto at = item["at"].items(), out = item["out"].items();
        const auto read = [](const auto& parts) -> std::optional<geom::Point> {
            if (parts.size() != 2 || !parts[0].number() || !parts[1].number() || !std::isfinite(*parts[0].number()) || !std::isfinite(*parts[1].number())) return std::nullopt;
            return geom::Point{static_cast<float>(*parts[0].number()), static_cast<float>(*parts[1].number())};
        };
        const auto place = read(at);
        if (!place) return wrong(answer, "each point has its `at`, [x, y]");
        points.push_back({.at = *place, .out = item["out"] ? read(out) : std::nullopt});
        if (item["out"] && !points.back().out) return wrong(answer, "a point's `out` is [x, y]");
    }
    answered(answer, geom::pen(points, request["closed"].boolean().value_or(false)));
}

std::optional<geom::Combine2D> combine_of(std::string_view how) {
    if (how == "unite") return geom::Combine2D::unite;
    if (how == "subtract") return geom::Combine2D::subtract;
    if (how == "intersect") return geom::Combine2D::intersect;
    if (how == "exclude") return geom::Combine2D::exclude;
    return std::nullopt;
}

}  // namespace

void Paths::operate(std::string_view operation, const Request& request, Answer& answer) {
    if (operation == "vector.shape") return shape(answer, request);
    if (operation == "vector.pen") return pen(answer, request);
    auto path = path_of(request);
    if (!path) return wrong(answer, path.error());
    if (operation == "vector.anchors") return anchors(answer, *path);
    const auto anchor = index_of(request, "anchor");
    if (operation == "vector.move" || operation == "vector.handle" || operation == "vector.remove" || operation == "vector.kind")
        if (!anchor) return wrong(answer, "`anchor` is its number, 0 or more (vector.anchors)");
    if (operation == "vector.move") {
        const auto to = point_of(request, "to");
        if (!to) return wrong(answer, "`to` is [x, y]");
        return answered(answer, geom::move_anchor(path->view(), *anchor, *to));
    }
    if (operation == "vector.handle") {
        const auto to = point_of(request, "to");
        const std::string side = request["side"].text().value_or(""), mirror = request["mirror"].text().value_or("none");
        if (!to) return wrong(answer, "`to` is [x, y]");
        if (side != "in" && side != "out") return wrong(answer, "`side` is in or out");
        if (mirror != "none" && mirror != "angle" && mirror != "angle_and_length") return wrong(answer, "`mirror` is none, angle or angle_and_length");
        return answered(answer, geom::move_handle(path->view(), *anchor, side == "in" ? geom::Side::in : geom::Side::out, *to,
                                                  mirror == "angle" ? geom::Mirror::angle : mirror == "angle_and_length" ? geom::Mirror::angle_and_length : geom::Mirror::none));
    }
    if (operation == "vector.insert") {
        const auto segment = index_of(request, "segment");
        const auto t = request["t"].number();
        if (!segment || !t) return wrong(answer, "`vector.insert` takes the `segment`'s number and `t`, between 0 and 1");
        return answered(answer, geom::insert_anchor(path->view(), *segment, *t));
    }
    if (operation == "vector.remove") return answered(answer, geom::remove_anchor(path->view(), *anchor));
    if (operation == "vector.kind") {
        const std::string kind = request["kind"].text().value_or("");
        if (kind != "corner" && kind != "smooth" && kind != "symmetric") return wrong(answer, "`kind` is corner, smooth or symmetric");
        return answered(answer, geom::set_anchor_kind(path->view(), *anchor, kind == "corner" ? geom::AnchorKind::corner : kind == "smooth" ? geom::AnchorKind::smooth : geom::AnchorKind::symmetric));
    }
    if (operation == "vector.transform") {
        const auto by = request["by"] ? point_of(request, "by") : std::optional<geom::Point>(geom::Point{});
        const auto about = request["about"] ? point_of(request, "about") : std::optional<geom::Point>(geom::Point{});
        std::optional<geom::Point> scale = geom::Point{1, 1};
        if (const auto uniform = request["scale"].number()) scale = geom::Point{static_cast<float>(*uniform), static_cast<float>(*uniform)};
        else if (request["scale"]) scale = point_of(request, "scale");
        const double turn = request["turn"].number().value_or(0);
        if (!by || !about || !scale || !std::isfinite(turn)) return wrong(answer, "`by`, `about` and `scale` are [x, y] (`scale` may be one number), `turn` degrees");
        const double radians = turn * 3.14159265358979323846 / 180.0, cosine = mlibs::math::det::cos(radians), sine = mlibs::math::det::sin(radians);
        geom::PathData moved = std::move(*path);
        for (geom::Point& point : moved.points) {
            const double x = (static_cast<double>(point.x) - about->x) * scale->x, y = (static_cast<double>(point.y) - about->y) * scale->y;
            point = {static_cast<float>(x * cosine - y * sine + about->x + by->x), static_cast<float>(x * sine + y * cosine + about->y + by->y)};
        }
        return answered(answer, std::move(moved));
    }
    if (operation == "vector.combine") {
        auto other = path_of(request, "with");
        if (!other) return wrong(answer, other.error());
        const auto how = combine_of(request["how"].text().value_or(""));
        if (!how) return wrong(answer, "`how` is unite, subtract, intersect or exclude");
        const std::string rule = request["rule"].text().value_or("nonzero");
        if (rule != "nonzero" && rule != "even_odd") return wrong(answer, "`rule` is nonzero or even_odd");
        auto made = geom::combine_curves(path->view(), other->view(), *how, rule == "even_odd" ? geom::FillRule::even_odd : geom::FillRule::nonzero);
        if (!made) return wrong(answer, made.error());
        return answered(answer, geom::top_left_starts(made->path.view()));
    }
    if (operation == "vector.offset") {
        const auto distance = request["distance"].number();
        if (!distance || !std::isfinite(*distance)) return wrong(answer, "`distance` is a number: units outward, below 0 inward");
        geom::OffsetOptions options;
        const std::string join = request["join"].text().value_or("miter"), ends = request["ends"].text().value_or("closed");
        constexpr std::array joins{std::pair{"miter", geom::Join::miter}, std::pair{"round", geom::Join::round}, std::pair{"bevel", geom::Join::bevel}, std::pair{"square", geom::Join::square}};
        constexpr std::array end_kinds{std::pair{"closed", geom::Ends::closed}, std::pair{"joined", geom::Ends::joined}, std::pair{"butt", geom::Ends::butt},
                                       std::pair{"square", geom::Ends::square}, std::pair{"round", geom::Ends::round}};
        const auto found_join = std::ranges::find_if(joins, [&](const auto& one) { return join == one.first; });
        const auto found_ends = std::ranges::find_if(end_kinds, [&](const auto& one) { return ends == one.first; });
        if (found_join == joins.end()) return wrong(answer, "`join` is miter, round, bevel or square");
        if (found_ends == end_kinds.end()) return wrong(answer, "`ends` is closed, joined, butt, square or round");
        options.join = found_join->second;
        options.ends = found_ends->second;
        auto made = geom::offset(path->view(), *distance, options);
        if (!made) return wrong(answer, made.error());
        return answered(answer, geom::top_left_starts(made->path.view()));
    }
    answer.fail(openas::error_code::not_found, std::format("`{}` is not one of the vector operations", operation));
}

}  // namespace mstudio::vector
