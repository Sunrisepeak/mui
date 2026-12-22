// A part written and read back (`:exchange`): binary STL closed and of the part's volume within the tolerance; SVG whose
// path data is the outline; DXF whose LINE, ARC, CIRCLE and LWPOLYLINE entities go round the same area. The readers here
// read what these writers write, and no more.
import std;
import mlibs.shape;
import mlibs.math;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace shape = mlibs::shape;
namespace geom = mlibs::geom;
namespace math = mlibs::math;
using math::Vec2d;

namespace {

constexpr double pi = std::numbers::pi;

// A bracket: a plate with a rounded end, two holes, a slot and a curved edge.
shape::Evaluated bracket() {
    geom::Region curved{{{{0, 40}, {{.kind = geom::Edge::Kind::quadratic, .to = {60, 40}, .first = {30, 56}}, {.kind = geom::Edge::Kind::line, .to = {0, 40}, .part = 1}}}}, {"wave", "seam"}};
    shape::Steps steps{.steps = {{geom::rectangle({0, 0}, {60, 40})},
                                 {geom::disc({60, 20}, 20, "end"), geom::Combine::unite},
                                 {curved, geom::Combine::unite},
                                 {geom::disc({15, 12}, 5, "hole-1"), geom::Combine::subtract},
                                 {geom::disc({15, 28}, 5, "hole-2"), geom::Combine::subtract},
                                 {geom::rectangle({35, 16}, {55, 24}), geom::Combine::subtract}},
                       .thickness = 6};
    return *shape::evaluate(steps);
}

struct Stl {
    std::vector<std::array<std::array<float, 3>, 4>> triangles;  // normal, three corners
};
std::optional<Stl> read_stl(std::span<const std::byte> bytes) {
    const auto word = [&](std::size_t at) {
        std::uint32_t out = 0;
        for (int each = 0; each < 4; ++each) out |= std::to_integer<std::uint32_t>(bytes[at + static_cast<std::size_t>(each)]) << (8 * each);
        return out;
    };
    if (bytes.size() < 84) return std::nullopt;
    const std::size_t count = word(80);
    if (bytes.size() != 84 + 50 * count) return std::nullopt;
    Stl out;
    for (std::size_t triangle = 0; triangle < count; ++triangle) {
        std::array<std::array<float, 3>, 4> one{};
        for (std::size_t vector = 0; vector < 4; ++vector)
            for (std::size_t axis = 0; axis < 3; ++axis) one[vector][axis] = std::bit_cast<float>(word(84 + 50 * triangle + 12 * vector + 4 * axis));
        out.triangles.push_back(one);
    }
    return out;
}

// Edges with no order, walked into contours by their ends.
geom::Region chained(std::vector<std::pair<Vec2d, geom::Edge>> edges) {
    geom::Region out{{}, {"edge"}};
    std::vector<bool> used(edges.size(), false);
    const auto near = [](Vec2d one, Vec2d other) { return std::hypot(one.x - other.x, one.y - other.y) < 1e-6; };
    for (std::size_t start = 0; start < edges.size(); ++start) {
        if (used[start]) continue;
        used[start] = true;
        geom::Contour contour{edges[start].first, {edges[start].second}};
        while (!near(contour.edges.back().to, contour.from)) {
            const Vec2d end = contour.edges.back().to;
            bool found = false;
            for (std::size_t at = 0; at < edges.size() && !found; ++at) {
                if (used[at]) continue;
                const auto& [from, edge] = edges[at];
                if (near(from, end)) {
                    geom::Edge next = edge;
                    contour.edges.push_back(next), used[at] = found = true;
                } else if (near(edge.to, end)) {
                    geom::Edge back = geom::piece_of(from, edge, 1, 0);
                    back.to = from;
                    contour.edges.push_back(back), used[at] = found = true;
                }
            }
            if (!found) return {};
        }
        contour.edges.back().to = contour.from;
        out.contours.push_back(std::move(contour));
    }
    return out;
}
std::optional<geom::Region> read_dxf(std::string_view text, std::set<std::string>& layers, std::map<std::string, int>& kinds) {
    std::vector<std::pair<int, std::string>> pairs;
    int code = 0;
    bool value = false;  // whether this line is the value of the code before
    for (const auto line : std::views::split(text, '\n')) {
        const std::string_view found(line.begin(), line.end());
        if (found.empty() && !value) continue;
        if (!value) std::from_chars(found.data(), found.data() + found.size(), code);
        else pairs.emplace_back(code, std::string(found));
        value = !value;
    }
    std::vector<std::pair<Vec2d, geom::Edge>> edges;
    const auto number = [](const std::string& text) { return std::stod(text); };
    std::size_t at = 0;
    while (at < pairs.size()) {
        if (pairs[at].first != 0) {
            ++at;
            continue;
        }
        const std::string kind = pairs[at].second;
        std::map<int, double> values;
        std::vector<Vec2d> vertices;
        std::string layer;
        for (++at; at < pairs.size() && pairs[at].first != 0; ++at) {
            const auto& [code, value] = pairs[at];
            if (code == 8) layer = value;
            else if (code == 100 || code == 2) continue;
            else if (kind == "LWPOLYLINE" && code == 10) vertices.push_back({number(value), 0});
            else if (kind == "LWPOLYLINE" && code == 20) vertices.back().y = number(value);
            else values[code] = number(value);
        }
        if (kind != "SECTION" && kind != "ENDSEC" && kind != "EOF") layers.insert(layer), ++kinds[kind];
        const Vec2d first{values[10], values[20]};
        if (kind == "LINE") {
            edges.push_back({first, {.kind = geom::Edge::Kind::line, .to = {values[11], values[21]}}});
        } else if (kind == "CIRCLE") {
            const Vec2d from{first.x + values[40], first.y};
            edges.push_back({from, {.kind = geom::Edge::Kind::arc, .to = from, .first = first}});
        } else if (kind == "ARC") {
            const auto on = [&](double degrees) { return Vec2d{first.x + values[40] * std::cos(degrees * pi / 180), first.y + values[40] * std::sin(degrees * pi / 180)}; };
            edges.push_back({on(values[50]), {.kind = geom::Edge::Kind::arc, .to = on(values[51]), .first = first}});
        } else if (kind == "LWPOLYLINE") {
            for (std::size_t vertex = 0; vertex + 1 < vertices.size(); ++vertex) edges.push_back({vertices[vertex], {.kind = geom::Edge::Kind::line, .to = vertices[vertex + 1]}});
        }
    }
    return chained(std::move(edges));
}

}  // namespace

static UTest cases{"mlibs.shape exchange", [] {

    "STL: closed, facing out, the part's volume within the tolerance's reach"_test = [] {
        const shape::Evaluated part = bracket();
        for (const double within : {0.5, 0.01}) {
            const auto bytes = shape::stl(part, within);
            expect(bytes.has_value()) << (bytes ? "" : bytes.error());
            if (!bytes) return;
            const auto read = read_stl(*bytes);
            expect(read.has_value() && !read->triangles.empty());
            if (!read) return;
            std::map<std::array<float, 6>, int> sides;
            double volume = 0;
            for (const auto& triangle : read->triangles) {
                for (std::size_t side = 0; side < 3; ++side) {
                    const auto &from = triangle[1 + side], &to = triangle[1 + (side + 1) % 3];
                    ++sides[{from[0], from[1], from[2], to[0], to[1], to[2]}];
                }
                const std::array<float, 3> &a = triangle[1], &b = triangle[2], &c = triangle[3];
                volume += (static_cast<double>(a[0]) * (static_cast<double>(b[1]) * c[2] - static_cast<double>(b[2]) * c[1]) - static_cast<double>(a[1]) * (static_cast<double>(b[0]) * c[2] - static_cast<double>(b[2]) * c[0]) +
                           static_cast<double>(a[2]) * (static_cast<double>(b[0]) * c[1] - static_cast<double>(b[1]) * c[0])) / 6;
            }
            std::size_t open = 0;
            for (const auto& [side, count] : sides) {
                const auto back = sides.find({side[3], side[4], side[5], side[0], side[1], side[2]});
                open += back == sides.end() || back->second != count;
            }
            expect(eq(open, std::size_t{0}));
            // The walls are some 300 long and 6 high.
            expect(std::abs(volume - shape::volume(part)) <= 300 * 6 * within + 1e-2) << volume << " of " << shape::volume(part);
        }
        shape::Evaluated flat = part;
        flat.thickness = 0;
        expect(!shape::stl(flat, 0.1) && shape::stl(flat, 0.1).error().contains("give it a thickness"));
        expect(!shape::stl(part, 0) && !shape::stl(part, -1));
    };

    "SVG: the outline's own path data, +Y up, sized in millimetres"_test = [] {
        const shape::Evaluated part = bracket();
        const std::string svg = shape::svg(part.region);
        const std::size_t begin = svg.find(" d=\"") + 4, end = svg.find('"', begin);
        const auto read = geom::region_of(std::string_view(svg).substr(begin, end - begin));
        expect(read.has_value()) << (read ? "" : read.error());
        if (read) expect(std::abs(geom::area(*read) - shape::area(part)) <= 1e-9 * shape::area(part)) << geom::area(*read) << " " << shape::area(part);
        expect(svg.contains("width=\"80mm\"") && svg.contains("transform=\"scale(1 -1)\"")) << svg.substr(0, 300);
        // The box it is seen in: the plate from 0 to 80 across and down to the curve's height.
        expect(svg.contains("viewBox=\"0 -56 80 56\"")) << svg.substr(0, 300);
    };

    "DXF: lines, arcs, circles and polylines round the same area, on layers named by part"_test = [] {
        const shape::Evaluated part = bracket();
        const std::string dxf = shape::dxf(part.region, 1e-4);
        std::set<std::string> layers;
        std::map<std::string, int> kinds;
        const auto read = read_dxf(dxf, layers, kinds);
        expect(read.has_value() && !read->contours.empty());
        if (!read) return;
        expect(eq(kinds["CIRCLE"], 2) && kinds["LINE"] > 4 && kinds["ARC"] >= 1 && kinds["LWPOLYLINE"] >= 1) << kinds["LINE"] << " " << kinds["ARC"];
        expect(layers == std::set<std::string>{part.region.parts.begin(), part.region.parts.end()});
        // Chords 10⁻⁴ off a curve some 60 long.
        expect(std::abs(geom::area(*read) - shape::area(part)) <= 60 * 1e-4 + 1e-6) << geom::area(*read) << " " << shape::area(part);
        expect(dxf.ends_with("0\nENDSEC\n0\nEOF\n"));
    };
}};
