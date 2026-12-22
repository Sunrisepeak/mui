// A region turned about the y axis (`turned`, `capsule`, `cone`): closed, facing out, its volume the closed form's; within a
// tenth of a pixel of the surface at every distance from ten thousand of its sizes to a ten-millionth of one, never more
// than a hundred thousand triangles; its walls named by their edges; the same mesh for the same view.
import std;
import mlibs.geom;
import mlibs.hash;
import mlibs.math;
import mlibs.stats;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace geom = mlibs::geom;
namespace math = mlibs::math;
using geom::Edge, geom::Region, math::Vec2d, math::Vec3d;

namespace {

constexpr double pi = std::numbers::pi;
double dot(Vec3d one, Vec3d other) { return one.x * other.x + one.y * other.y + one.z * other.z; }
double length(Vec3d vector) { return std::sqrt(dot(vector, vector)); }
Vec3d normalized(Vec3d vector) { return vector * (1 / length(vector)); }
Vec3d cross(Vec3d one, Vec3d other) { return {one.y * other.z - one.z * other.y, one.z * other.x - one.x * other.z, one.x * other.y - one.y * other.x}; }

struct Looking {
    static constexpr double width = 1200, height = 800;
    Vec3d eye, forward, right, up;
    double focal = height / 2 / std::tan(25 * pi / 180);
    Looking(Vec3d from, Vec3d at) : eye(from), forward(normalized(at - from)), right(normalized(cross(forward, std::abs(forward.y) < 0.99 ? Vec3d{0, 1, 0} : Vec3d{1, 0, 0}))), up(cross(right, forward)) {}
    [[nodiscard]] Vec3d ray(double x, double y) const { return normalized(forward * focal + right * (x - width / 2) + up * (height / 2 - y)); }
    [[nodiscard]] geom::Asked asked(double nearest) const {
        geom::Asked out{.eye = eye, .pixels = focal, .nearest = nearest};
        const auto side = [&](Vec3d one, Vec3d other) {
            Vec3d inward = normalized(cross(one, other));
            if (dot(inward, forward) < 0) inward = inward * -1;
            out.bounds.push_back({inward, -dot(inward, eye)});
        };
        const Vec3d a = ray(0, 0), b = ray(width, 0), c = ray(width, height), d = ray(0, height);
        side(b, a), side(c, b), side(d, c), side(a, d);
        out.bounds.push_back({forward, -dot(forward, eye) - nearest});
        return out;
    }
};
Vec3d corner(const geom::Drawn& drawn, std::uint32_t index, Vec3d from = {}) {
    const math::Mat4 placed = math::translation(math::narrowed(drawn.middle - from)) * math::scaling({1, 1, 1});
    return math::widened(math::point(placed, drawn.mesh.mesh.positions[index])) + from;
}
bool closed(const geom::ClusteredMesh& made) {
    const auto& mesh = made.mesh;
    std::vector<std::uint32_t> order(mesh.positions.size()), number(mesh.positions.size());
    std::ranges::iota(order, 0u);
    const auto place = [&](std::uint32_t index) { const math::Vec3 at = mesh.positions[index]; return std::tuple(at.x, at.y, at.z); };
    std::ranges::sort(order, {}, place);
    for (std::size_t at = 1; at < order.size(); ++at) number[order[at]] = number[order[at - 1]] + (place(order[at]) != place(order[at - 1]));
    std::vector<std::uint64_t> one_way, other_way;
    for (std::size_t first = 0; first < mesh.indices.size(); first += 3)
        for (std::size_t side = 0; side < 3; ++side) {
            const std::uint64_t from = number[mesh.indices[first + side]], to = number[mesh.indices[first + (side + 1) % 3]];
            one_way.push_back(from << 32 | to), other_way.push_back(to << 32 | from);
        }
    std::ranges::sort(one_way), std::ranges::sort(other_way);
    return one_way == other_way;
}

// How far a place is from a capsule of `radius` about the stretch of the axis from −half to half.
double off_capsule(Vec3d at, double radius, double half) {
    const double along = std::clamp(at.y, -half, half);
    return std::abs(length(at - Vec3d{0, along, 0}) - radius);
}

// What must be true of a shape's mesh: it checks; a normal has length 1 and a tangent lies across it; a triangle's front
// is where its corners' normals point.
bool sound(const geom::Mesh& mesh) {
    if (!geom::check(mesh)) return false;
    for (std::size_t index = 0; index < mesh.positions.size(); ++index) {
        const math::Vec3 normal = mesh.normals[index], tangent = mesh.tangents[index].xyz();
        if (std::abs(math::length(normal) - 1) > 1e-4f || std::abs(math::length(tangent) - 1) > 1e-4f || std::abs(math::dot(normal, tangent)) > 1e-4f) return false;
    }
    for (std::size_t first = 0; first < mesh.indices.size(); first += 3) {
        const auto at = [&](std::size_t corner) { return mesh.positions[mesh.indices[first + corner]]; };
        const math::Vec3 face = math::cross(at(1) - at(0), at(2) - at(0));
        for (std::size_t corner = 0; corner < 3; ++corner)
            if (math::dot(face, mesh.normals[mesh.indices[first + corner]]) <= 0) return false;
    }
    return true;
}
std::uint64_t bits(const geom::Drawn& drawn) {
    mlibs::hash::Fnv1a hash;
    const geom::Mesh& mesh = drawn.mesh.mesh;
    for (const math::Vec3 value : mesh.positions) hash.f32(value.x).f32(value.y).f32(value.z);
    for (const math::Vec3 value : mesh.normals) hash.f32(value.x).f32(value.y).f32(value.z);
    for (const std::uint32_t index : mesh.indices) hash.le(index, 4);
    for (const double value : {drawn.middle.x, drawn.middle.y, drawn.middle.z}) hash.f32(static_cast<float>(value));
    return hash.value();
}

}  // namespace

static UTest cases{"mlibs.geom region turned", [] {

    "a capsule and a cone: closed, facing out, their volumes the closed forms', their faces named"_test = [] {
        const auto capsule = geom::capsule(0.5, 1);
        const auto drawn = capsule->drawn_for({.eye = {0, 0, 40}, .pixels = 800}, nullptr);
        expect(closed(drawn->mesh)) << "closed";
        const double whole = pi * 0.25 * 2 + 4.0 / 3 * pi * 0.125;
        const double volume = geom::volume(drawn->mesh.mesh);
        expect(volume > 0 && std::abs(volume - whole) <= 0.02 * whole) << volume << " of " << whole;
        std::set<std::string> names;
        for (std::uint32_t triangle = 0; triangle < drawn->mesh.mesh.triangles(); ++triangle) names.insert(capsule->part_name(geom::part_of(drawn->mesh, triangle)));
        expect(names == std::set<std::string>{"lower-cap", "side", "upper-cap"}) << names.size();
        expect(capsule->bounds().high.y == 1.5f && capsule->bounds().high.x == 0.5f);
        const auto cone = geom::cone(1, 2)->drawn_for({.eye = {0, 0, 4000}, .pixels = 800}, nullptr);
        expect(closed(cone->mesh));
        expect(std::abs(geom::volume(cone->mesh.mesh) - 2 * pi / 3) <= 0.05 * 2 * pi / 3) << geom::volume(cone->mesh.mesh);
        // No half height: a ball; a region across the axis: nothing.
        expect(closed(geom::capsule(1, 0)->drawn_for({.eye = {0, 0, 3}, .pixels = 800}, nullptr)->mesh));
        expect(geom::turned(geom::rectangle({-1, 0}, {1, 1}))->drawn_for({.eye = {0, 0, 9}}, nullptr)->mesh.mesh.triangles() == 0u);
    };

    "within a tenth of a pixel of the capsule at every distance, closed, never many triangles"_test = [] {
        const auto capsule = geom::capsule(0.5, 1);
        std::size_t most = 0;
        double worst = 0;
        std::vector<double> spent;
        const std::array<std::pair<Vec3d, Vec3d>, 4> spots{{{{0.5, 0.2, 0}, normalized({1, 0.1, 0.2})}, {{0, 1.5, 0}, normalized({0.1, 1, 0.1})}, {{0.3, -1.4, 0}, normalized({0.6, -0.8, 0.1})},
                                                            {{0, 0.2, 0.5}, normalized({0.2, 0.1, 1})}}};
        for (auto [spot, outward] : spots) {
            // (The spot put on the capsule.)
            const double along = std::clamp(spot.y, -1.0, 1.0);
            spot = Vec3d{0, along, 0} + normalized(spot - Vec3d{0, along, 0}) * 0.5;
            for (double height = 3e4; height > 0.9e-7 * 3; height /= 6.1) {
                const Vec3d aside = normalized(cross(outward, {0.01, 1, 0}));
                for (const double slant : {0.0, 1.2}) {
                    const Looking view(spot + outward * height + aside * (height * slant), spot);
                    const geom::Asked asked = view.asked(height * 1e-3);
                    const auto begun = std::chrono::steady_clock::now();
                    const auto drawn = capsule->drawn_for(asked, nullptr);
                    spent.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count());
                    const auto& mesh = drawn->mesh.mesh;
                    most = std::max(most, mesh.triangles());
                    expect(closed(drawn->mesh)) << height << " " << slant;
                    const auto within = [&](Vec3d at) { return std::ranges::all_of(asked.bounds, [&](const geom::Bounding& side) { return dot(side.inward, at) + side.offset >= 0; }); };
                    for (std::size_t first = 0; first < mesh.indices.size(); first += 3) {
                        const Vec3d a = corner(*drawn, mesh.indices[first], spot), b = corner(*drawn, mesh.indices[first + 1], spot), c = corner(*drawn, mesh.indices[first + 2], spot);
                        const Vec3d normal = cross(b - a, c - a);
                        for (const Vec3d at : {a, (a + b + c) * (1.0 / 3), (a + b) * 0.5, (b + c) * 0.5, (c + a) * 0.5})
                            if (dot(normal, view.eye - at) > 0 && within(at)) worst = std::max(worst, off_capsule(at, 0.5, 1) * view.focal / std::max(length(at - view.eye), asked.nearest));
                    }
                }
            }
        }
        std::ranges::sort(spent);
        namespace stats = mlibs::stats;
        std::println("    at most {} triangles, at most {:.3f} of a pixel from the capsule; a view {:.3f} ms at the median, {:.3f} at the 99th in a hundred, {:.3f} at most", most, worst,
                     stats::quantile(spent, 0.5), stats::quantile(spent, 0.99), spent.back());
        expect(lt(worst, 0.1)) << worst;
        expect(lt(most, std::size_t{100'000})) << most;
    };

    "a vase turned from a path: its faces from its edges, the same mesh asked again"_test = [] {
        const Region vase = geom::region_of("M0 0 L1 0 C1.6 0.8 0.4 1.4 0.8 2 L0 2 Z", std::vector<std::string>{"foot", "belly", "rim", "axis"}).value();
        const auto shape = geom::turned(vase);
        const geom::Asked asked{.eye = {3, 2, 3}, .pixels = 900};
        const auto drawn = shape->drawn_for(asked, nullptr);
        expect(closed(drawn->mesh) && shape->drawn_for(asked, drawn) == drawn);
        std::set<std::string> names;
        for (std::uint32_t triangle = 0; triangle < drawn->mesh.mesh.triangles(); ++triangle) names.insert(shape->part_name(geom::part_of(drawn->mesh, triangle)));
        expect(names == std::set<std::string>{"foot", "belly", "rim"}) << "what lies on the axis sweeps nothing";
    };
    "a can and a ball turned, and a plate pushed through: sound, their volumes the closed forms', the same bits everywhere"_test = [] {
        const geom::Asked asked{.eye = {3, 2, 4}, .pixels = 800};
        const auto can = geom::turned(geom::rectangle({0, -1}, {1, 1}))->drawn_for(asked, nullptr);
        expect(sound(can->mesh.mesh) && closed(can->mesh));
        expect(std::abs(geom::volume(can->mesh.mesh) - 2 * pi) <= 0.02 * 2 * pi) << geom::volume(can->mesh.mesh);
        const auto ball = geom::capsule(1, 0)->drawn_for(asked, nullptr);
        expect(sound(ball->mesh.mesh) && closed(ball->mesh));
        float least = 1;
        for (std::size_t index = 0; index < ball->mesh.mesh.positions.size(); ++index)
            least = std::min(least, math::dot(ball->mesh.mesh.normals[index], math::normalized(math::narrowed(corner(*ball, static_cast<std::uint32_t>(index))))));
        expect(least > 0.999f) << "its normals are its places': " << least;
        const std::array<Vec2d, 6> ell{{{0, 0}, {2, 0}, {2, 1}, {1, 1}, {1, 3}, {0, 3}}};
        geom::Contour outline{ell[0], {}};
        for (std::size_t each = 1; each <= ell.size(); ++each) outline.edges.push_back({.kind = Edge::Kind::line, .to = ell[each % ell.size()]});
        const auto pushed = geom::shape_of(Region{{outline}, {"side"}}, 0.5)->drawn_for(asked, nullptr);
        expect(sound(pushed->mesh.mesh) && closed(pushed->mesh));
        expect(std::abs(geom::volume(pushed->mesh.mesh) - 2) < 1e-5) << geom::volume(pushed->mesh.mesh);
        std::println("    made by code {:016x} {:016x} {:016x}", bits(*can), bits(*ball), bits(*pushed));
    };
}};
