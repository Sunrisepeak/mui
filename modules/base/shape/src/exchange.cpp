// mlibs.shape:exchange — STL, SVG and DXF.
module mlibs.shape;

import std;
import mlibs.geom;
import mlibs.math;
import mlibs.message;

namespace mlibs::shape {

namespace {

namespace geom = mlibs::geom;
namespace det = mlibs::math::det;

void put(std::vector<std::byte>& out, std::uint32_t value, int bytes) {
    for (int at = 0; at < bytes; ++at) out.push_back(static_cast<std::byte>((value >> (8 * at)) & 0xff));
}
void put(std::vector<std::byte>& out, float value) { put(out, std::bit_cast<std::uint32_t>(value), 4); }

// What a drawing's extent is: the ends of its edges, the far points of its arcs, the controls of its curves.
std::pair<Vec2d, Vec2d> extent_of(const geom::Region& region) {
    Vec2d low{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()}, high{-low.x, -low.y};
    const auto grow = [&](Vec2d at) { low = {std::min(low.x, at.x), std::min(low.y, at.y)}, high = {std::max(high.x, at.x), std::max(high.y, at.y)}; };
    for (const geom::Contour& contour : region.contours) {
        Vec2d from = contour.from;
        for (const geom::Edge& edge : contour.edges) {
            grow(from), grow(edge.to);
            if (edge.kind == geom::Edge::Kind::arc) {
                const double dx = from.x - edge.first.x, dy = from.y - edge.first.y, radius = std::sqrt(dx * dx + dy * dy);
                for (const Vec2d way : {Vec2d{1, 0}, Vec2d{0, 1}, Vec2d{-1, 0}, Vec2d{0, -1}}) {
                    const Vec2d far = edge.first + way * radius;
                    if (geom::distance_between(from, edge, far, {.kind = geom::Edge::Kind::line, .to = far}).length <= 1e-9 * radius) grow(far);
                }
            } else if (edge.kind != geom::Edge::Kind::line) {
                grow(edge.first);
                if (edge.kind == geom::Edge::Kind::cubic) grow(edge.second);
            }
            from = edge.to;
        }
    }
    if (region.contours.empty()) return {};
    return {low, high};
}

// A DXF layer's name: a part's, without the characters a name of one may not have.
std::string layer_of(std::string_view part) {
    std::string out(part);
    for (char& each : out)
        if (static_cast<unsigned char>(each) < 0x20 || std::string_view{"<>/\\\":;?*|=,`"}.contains(each)) each = '_';
    return out;
}

}  // namespace

std::expected<std::vector<std::byte>, std::string> stl(const Evaluated& part, double within) {
    if (!(within > 0) || !std::isfinite(within)) return std::unexpected(mlibs::message::format("a tolerance of {}: above 0", within));
    if (!(part.thickness > 0)) return std::unexpected(std::string("a flat part has no solid: give it a thickness, or write its outline with svg or dxf"));
    const geom::ClusteredMesh made = geom::mesh_of(part.region, part.thickness, within);
    const auto& mesh = made.mesh;
    if (mesh.indices.empty()) return std::unexpected(std::string("nothing to write: the part is empty"));
    std::vector<std::byte> out;
    out.reserve(84 + 50 * mesh.triangles());
    constexpr std::string_view header = "mlibs.shape binary STL, millimetres";
    for (std::size_t at = 0; at < 80; ++at) out.push_back(static_cast<std::byte>(at < header.size() ? header[at] : ' '));
    put(out, static_cast<std::uint32_t>(mesh.triangles()), 4);
    for (std::size_t first = 0; first < mesh.indices.size(); first += 3) {
        const mlibs::math::Vec3 first_corner = mesh.positions[mesh.indices[first]], second_corner = mesh.positions[mesh.indices[first + 1]], third_corner = mesh.positions[mesh.indices[first + 2]];
        const mlibs::math::Vec3 normal = mlibs::math::normalized(mlibs::math::cross(second_corner - first_corner, third_corner - first_corner));
        for (const mlibs::math::Vec3& each : {normal, first_corner, second_corner, third_corner}) put(out, each.x), put(out, each.y), put(out, each.z);
        put(out, 0, 2);
    }
    return out;
}

std::string svg(const geom::Region& region) {
    const auto [low, high] = extent_of(region);
    const double wide = high.x - low.x, tall = high.y - low.y;
    return std::format(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"{}mm\" height=\"{}mm\" viewBox=\"{} {} {} {}\">\n"
        "<path transform=\"scale(1 -1)\" d=\"{}\" fill=\"none\" stroke=\"black\" stroke-width=\"0.1\"/>\n"
        "</svg>\n",
        wide, tall, low.x, -high.y, wide, tall, geom::text_of(region));
}

std::string dxf(const geom::Region& region, double within) {
    std::string out = "0\nSECTION\n2\nENTITIES\n";
    const auto pair = [&](int code, const auto& value) { out += std::format("{}\n{}\n", code, value); };
    const auto entity = [&](std::string_view kind, std::string_view layer) { pair(0, kind), pair(8, layer); };
    const auto point = [&](int code, Vec2d at) { pair(code, at.x), pair(code + 10, at.y), pair(code + 20, 0); };
    // A DXF angle: degrees, counter-clockwise from +x, 0 to 360.
    const auto degrees = [](Vec2d from, Vec2d to) {
        const double angle = det::atan2(to.y - from.y, to.x - from.x) * 180 / det::pi;
        return angle < 0 ? angle + 360 : angle;
    };
    for (const geom::Contour& contour : region.contours) {
        Vec2d from = contour.from;
        for (const geom::Edge& edge : contour.edges) {
            const std::string layer = layer_of(region.parts[edge.part]);
            if (edge.kind == geom::Edge::Kind::line) {
                entity("LINE", layer), point(10, from), point(11, edge.to);
            } else if (edge.kind == geom::Edge::Kind::arc) {
                const double dx = from.x - edge.first.x, dy = from.y - edge.first.y, radius = std::sqrt(dx * dx + dy * dy);
                if (edge.to == from) {
                    entity("CIRCLE", layer), point(10, edge.first), pair(40, radius);
                } else {  // (a DXF arc goes counter-clockwise from its start to its end)
                    const double begin = degrees(edge.first, from), end = degrees(edge.first, edge.to);
                    entity("ARC", layer), point(10, edge.first), pair(40, radius), pair(50, edge.clockwise ? end : begin), pair(51, edge.clockwise ? begin : end);
                }
            } else {
                // Chords no further than `within`: by the curve's second differences (Wang's bound).
                const Vec2d first = from - edge.first * 2 + (edge.kind == geom::Edge::Kind::cubic ? edge.second : edge.to);
                double most = std::sqrt(first.x * first.x + first.y * first.y) * 2;
                if (edge.kind == geom::Edge::Kind::cubic) {
                    const Vec2d second = edge.first - edge.second * 2 + edge.to;
                    most = 6 * std::max(most / 2, std::sqrt(second.x * second.x + second.y * second.y));
                }
                const int pieces = std::clamp(static_cast<int>(std::ceil(std::sqrt(most / (8 * std::max(within, 1e-9))))), 1, 4096);
                entity("LWPOLYLINE", layer), pair(100, "AcDbEntity"), pair(100, "AcDbPolyline"), pair(90, pieces + 1), pair(70, 0);
                for (int piece = 0; piece <= pieces; ++piece) {
                    const Vec2d at = geom::point_at(from, edge, static_cast<double>(piece) / pieces);
                    pair(10, at.x), pair(20, at.y);
                }
            }
            from = edge.to;
        }
    }
    out += "0\nENDSEC\n0\nEOF\n";
    return out;
}

}  // namespace mlibs::shape
