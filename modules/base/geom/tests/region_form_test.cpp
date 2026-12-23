// A region with a thickness as a shape (`shape_of`, `mesh_of`): closed, within a tenth of a pixel of the plate at every
// distance from ten thousand of its sizes to a ten-millionth from its surface and never more than a hundred thousand
// triangles; a wall kilometres long drawn to a sixty-fourth of a pixel where a tenth of a millimetre of it fills the view;
// each triangle's part named by its edge; flat at no thickness and seen from both sides; the same mesh for the same view.
import std;
import mlibs.geom;
import mlibs.math;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace geom = mlibs::geom;
namespace math = mlibs::math;
using geom::Combine, geom::Edge, geom::Region, math::Vec2d, math::Vec3d;

namespace {

double dot(Vec3d one, Vec3d other) { return one.x * other.x + one.y * other.y + one.z * other.z; }
double length(Vec3d vector) { return std::sqrt(dot(vector, vector)); }
Vec3d normalized(Vec3d vector) { return vector * (1 / length(vector)); }
Vec3d cross(Vec3d one, Vec3d other) { return {one.y * other.z - one.z * other.y, one.z * other.x - one.x * other.z, one.x * other.y - one.y * other.x}; }

// An eye looking at a place, 1200 × 800 pixels, 50 degrees high: what it asks of a shape.
struct Looking {
    static constexpr double width = 1200, height = 800;
    Vec3d eye, forward, right, up;
    double focal = height / 2 / std::tan(25 * std::numbers::pi / 180);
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
// Where a renderer has a corner of it, the world given from `from`: by one matrix of floats, as every corner of a picture
// is placed.
Vec3d corner(const geom::Drawn& drawn, std::uint32_t index, Vec3d from = {}) {
    const math::Mat4 placed = math::translation(math::narrowed(drawn.middle - from)) * math::scaling({1, 1, 1});
    return math::widened(math::point(placed, drawn.mesh.mesh.positions[index])) + from;
}
// Each directed edge of a closed surface is met once the other way.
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

// A plate with a rounded end, two holes, a slot and a notch: every kind of edge a drawing has.
Region bracket() {
    Region out = geom::rectangle({0, 0}, {60, 40});
    const auto with = [&](const Region& other, Combine how) { out = *geom::combine(out, other, how); };
    with(geom::disc({60, 20}, 20, "end"), Combine::unite);
    with(geom::disc({15, 12}, 5, "hole-1"), Combine::subtract);
    with(geom::disc({15, 28}, 5, "hole-2"), Combine::subtract);
    with(geom::rectangle({35, 16}, {55, 24}), Combine::subtract);
    with(geom::disc({0, 20}, 6, "notch"), Combine::subtract);
    return out;
}

// How far a place is from the surface of the region `thickness` thick.
double off_plate(const Region& region, double thickness, Vec3d at) {
    const Vec2d flat{at.x, at.y};
    double wall = std::numeric_limits<double>::infinity();
    for (const geom::Contour& contour : region.contours) {
        Vec2d from = contour.from;
        for (const Edge& edge : contour.edges) {
            const Edge dot{.kind = Edge::Kind::line, .to = flat};
            wall = std::min(wall, geom::distance_between(from, edge, flat, dot).length);
            from = edge.to;
        }
    }
    const double above = at.z < 0 ? -at.z : at.z > thickness ? at.z - thickness : 0;
    const bool within = geom::holds(region, flat);
    double out = std::hypot(wall, above);                                                        // the walls
    for (const double level : {0.0, thickness}) out = std::min(out, within ? std::abs(at.z - level) : std::hypot(wall, at.z - level));  // the faces
    return out;
}

}  // namespace

static UTest cases{"mlibs.geom region shape", [] {

    "small in the picture: closed, its volume within what a tenth of a pixel takes, one mesh for all alike"_test = [] {
        const Region plate = bracket();
        const auto shape = geom::shape_of(plate, 6);
        for (const double away : {200.0, 4000.0, 1e6}) {
            const auto one = shape->drawn_for({.eye = {30, 20, away}, .pixels = 800}, nullptr);
            expect(closed(one->mesh)) << away;
            expect(shape->drawn_for({.eye = {30, 20, away}, .pixels = 800}, one) == one) << "asked again, the same";
            expect(shape->drawn_for({.eye = {30, 20, away}, .pixels = 800}, nullptr) == one) << "one for all seen from as far";
            // (A closed mesh's volume is the same wherever it is given from.) A tenth of a pixel over some 400 of wall 6 high.
            const double volume = geom::volume(one->mesh.mesh), whole = geom::area(plate) * 6, lacks = 400 * 6 * 0.1 * away / 800;
            expect(std::abs(volume - whole) <= lacks + 1e-4 * whole) << volume << " of " << whole;
        }
        expect(shape->bounds().high.z == 6 && shape->bounds().high.x == 80);
    };

    "within a tenth of a pixel of the plate at every distance, closed, and never many triangles"_test = [] {
        const Region plate = bracket();
        const auto shape = geom::shape_of(plate, 6);
        std::size_t most = 0;
        double worst = 0;
        // Places on it: a hole's rim, the rounded end, a flat of a face, a corner, a wall of the slot.
        const std::array<std::pair<Vec3d, Vec3d>, 5> spots{{{{20, 12, 6}, normalized({0.3, 0.2, 1})}, {{80, 20, 3}, normalized({1, 0.1, 0.4})}, {{47, 8, 6}, normalized({0.1, -0.4, 1})},
                                                            {{0, 0, 0}, normalized({-0.5, -0.6, -0.6})}, {{45, 16, 3}, normalized({0.2, 0.8, 0.9})}}};
        for (const auto& [spot, outward] : spots) {
            for (double height = 1e6; height > 0.9e-7 * 80; height /= 7.3) {
                const Vec3d aside = normalized(cross(outward, {0, 1, 0.01}));
                for (const double slant : {0.0, 1.1}) {
                    const Looking view(spot + outward * height + aside * (height * slant), spot);
                    const geom::Asked asked = view.asked(height * 1e-3);
                    const auto drawn = shape->drawn_for(asked, nullptr);
                    const auto& mesh = drawn->mesh.mesh;
                    most = std::max(most, mesh.triangles());
                    expect(closed(drawn->mesh)) << height << " " << slant;
                    const auto within = [&](Vec3d at) { return std::ranges::all_of(asked.bounds, [&](const geom::Bounding& side) { return dot(side.inward, at) + side.offset >= 0; }); };
                    for (std::size_t first = 0; first < mesh.indices.size(); first += 3) {
                        const Vec3d a = corner(*drawn, mesh.indices[first], spot), b = corner(*drawn, mesh.indices[first + 1], spot), c = corner(*drawn, mesh.indices[first + 2], spot);
                        const Vec3d normal = cross(b - a, c - a);
                        for (const Vec3d at : {a, (a + b + c) * (1.0 / 3), (a + b) * 0.5, (b + c) * 0.5, (c + a) * 0.5})
                            // (What faces away is hidden by what faces the eye.)
                            if (dot(normal, view.eye - at) > 0 && within(at)) worst = std::max(worst, off_plate(plate, 6, at) * view.focal / std::max(length(at - view.eye), asked.nearest));
                    }
                }
            }
        }
        std::println("    at most {} triangles, at most {:.3f} of a pixel from the plate", most, worst);
        expect(lt(worst, 0.1)) << worst;
        expect(lt(most, std::size_t{100'000})) << most;
    };

    "a wall ten kilometres long, a tenth of a millimetre of it in view: drawn within a sixty-fourth of a pixel"_test = [] {
        const Region wall = geom::rectangle({0, 0}, {1e4, 3});
        const auto shape = geom::shape_of(wall, 0.2);
        for (const Vec3d looked_at : {Vec3d{1e4, 3, 0.2}, Vec3d{1234.5678, 3, 0.2}, Vec3d{1234.5678, 0, 0.1}}) {
            const Looking view(looked_at + Vec3d{4e-5, looked_at.y > 0 ? 5e-5 : -5e-5, 1.2e-4}, looked_at);
            const auto drawn = shape->drawn_for(view.asked(1e-7), nullptr);
            const auto& mesh = drawn->mesh.mesh;
            expect(closed(drawn->mesh) && mesh.triangles() < 100'000u) << mesh.triangles();
            double worst = 0;
            const auto within = [&](Vec3d at) { return std::ranges::all_of(view.asked(1e-7).bounds, [&](const geom::Bounding& side) { return dot(side.inward, at) + side.offset >= -1e-9; }); };
            for (std::size_t first = 0; first < mesh.indices.size(); first += 3)
                for (std::size_t side = 0; side < 3; ++side) {
                    const Vec3d from = corner(*drawn, mesh.indices[first + side], looked_at), along = corner(*drawn, mesh.indices[first + (side + 1) % 3], looked_at) - from;
                    const Vec3d at = from + along * std::clamp(dot(view.eye - from, along) / std::max(dot(along, along), 1e-300), 0.0, 1.0);
                    if (!within(at)) continue;
                    const double off = std::min({std::abs(at.x), std::abs(at.x - 1e4), std::abs(at.y), std::abs(at.y - 3), std::abs(at.z), std::abs(at.z - 0.2)});
                    worst = std::max(worst, off * view.focal / std::max(length(at - view.eye), 1e-7));
                }
            std::println("    {} triangles, {:.5f} of a pixel off at most", mesh.triangles(), worst);
            expect(lt(worst, 1.0 / 64)) << worst;
        }
    };

    "a triangle is of a part with a name, the wall's its edge's; the faces are top and bottom"_test = [] {
        const Region plate = bracket();
        const auto shape = geom::shape_of(plate, 6);
        std::set<std::string> names;
        for (const double away : {900.0, 90.0}) {
            const auto drawn = shape->drawn_for({.eye = {30, 20, away}, .pixels = 800}, nullptr);
            const auto& mesh = drawn->mesh.mesh;
            for (std::uint32_t triangle = 0; triangle < mesh.triangles(); ++triangle) {
                const std::string name = shape->part_name(geom::part_of(drawn->mesh, triangle));
                names.insert(name);
                const Vec3d a = corner(*drawn, mesh.indices[triangle * 3]), b = corner(*drawn, mesh.indices[triangle * 3 + 1]), c = corner(*drawn, mesh.indices[triangle * 3 + 2]);
                const Vec3d faces = normalized(cross(b - a, c - a)), middle = (a + b + c) * (1.0 / 3);
                if (name == "top") expect(faces.z > 0.99 && std::abs(middle.z - 6) < 1e-4);
                else if (name == "bottom") expect(faces.z < -0.99 && std::abs(middle.z) < 1e-4);
                else {
                    // The wall of that edge: the place is on an edge of that name.
                    double near = std::numeric_limits<double>::infinity();
                    for (const geom::Contour& contour : plate.contours) {
                        Vec2d from = contour.from;
                        for (const Edge& edge : contour.edges) {
                            if (plate.parts[edge.part] == name) near = std::min(near, geom::distance_between(from, edge, {middle.x, middle.y}, {.kind = Edge::Kind::line, .to = {middle.x, middle.y}}).length);
                            from = edge.to;
                        }
                    }
                    expect(std::abs(faces.z) < 0.01 && near < 0.5) << name << " " << near;
                }
            }
        }
        std::set<std::string> wanted{plate.parts.begin(), plate.parts.end()};
        wanted.insert("top"), wanted.insert("bottom");
        expect(names == wanted) << names.size() << " of " << wanted.size();
    };

    "at no thickness it is flat, its two sides one over the other; a tangent hole and a hole in a hole are closed too"_test = [] {
        const auto flat = geom::shape_of(bracket(), 0)->drawn_for({.eye = {30, 20, 300}, .pixels = 800}, nullptr);
        expect(closed(flat->mesh) && flat->mesh.mesh.triangles() > 10);
        for (std::size_t at = 0; at < flat->mesh.mesh.positions.size(); ++at) expect(flat->middle.z + flat->mesh.mesh.positions[at].z == 0);
        // Drawn by hand: a hole that touches the outline from within, one that touches it from a corner, an island in a hole.
        Region drawn = geom::rectangle({0, 0}, {40, 30});
        const auto add = [&](const Region& other) {
            for (geom::Contour contour : other.contours) {
                for (Edge& edge : contour.edges) edge.part += static_cast<std::uint32_t>(drawn.parts.size());
                drawn.contours.push_back(contour);
            }
            drawn.parts.insert(drawn.parts.end(), other.parts.begin(), other.parts.end());
        };
        add(geom::disc({20, 25}, 5, "touching"));
        add(geom::disc({10, 10}, 8, "ring"));
        add(geom::disc({10, 10}, 3, "island"));
        const auto shape = geom::shape_of(drawn, 2);
        for (const double away : {2000.0, 100.0, 1.0, 1e-4}) {
            const Looking view({20, 30, 2 + away}, {20, 30, 2});
            const auto mesh = shape->drawn_for(view.asked(away * 1e-3), nullptr);
            expect(closed(mesh->mesh) && mesh->mesh.mesh.triangles() > 0) << away << " " << mesh->mesh.mesh.triangles();
        }
        // A region `check` refuses has no shape to show.
        Region broken = drawn;
        broken.parts[0].clear();
        expect(geom::shape_of(broken, 2)->drawn_for({.eye = {0, 0, 100}}, nullptr)->mesh.mesh.triangles() == 0u);
    };

    "how long a mesh for a view takes to make: the plate seen from near and far"_test = [] {
        const Region plate = bracket();
        std::vector<double> took;
        std::uint64_t state = 11;
        const auto share = [&] { return math::unit53(math::mix64(++state)); };
        std::size_t most = 0;
        for (int view = 0; view < 400; ++view) {
            const auto shape = geom::shape_of(plate, 6);
            const double height = std::pow(10.0, -4 + 7 * share());
            const Vec3d spot{80 * share(), 40 * share(), 6};
            const Looking looking(spot + normalized({share() - 0.5, share() - 0.5, 0.2 + share()}) * height, spot);
            const geom::Asked asked = looking.asked(height * 1e-3);
            const auto begun = std::chrono::steady_clock::now();
            const auto drawn = shape->drawn_for(asked, nullptr);
            took.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count());
            most = std::max(most, drawn->mesh.mesh.triangles());
        }
        std::ranges::sort(took);
        std::println("    400 views: {:.3f} ms at the median, {:.3f} ms at the 99th in a hundred, {:.3f} ms at most; at most {} triangles", took[200], took[396], took.back(), most);
        // The bar is a release build's (§15.8); what is not optimised is held to ten times it, so that a slip is still seen.
        expect(lt(took[396], 20.0)) << took[396];
    };

    // A side's normals and uv are the outline's where each of its corners is, whichever way the outline was drawn: under
    // a light from one side the light along a dome only rises, never going back at the next facet (which shows as bands).
    "the light along a curved side turns as the side does, drawn either way; its uv runs on and its tangent with it"_test = [] {
        const Edge::Kind cubic = Edge::Kind::cubic, quadratic = Edge::Kind::quadratic, straight = Edge::Kind::line;
        const std::array domes{
            Region{.contours = {{{0, 0}, {{.kind = cubic, .to = {1, 0}, .first = {0, 1}, .second = {1, 1}}, {.kind = straight, .to = {0, 0}}}}}, .parts = {"edge"}},
            Region{.contours = {{{0, 0}, {{.kind = straight, .to = {1, 0}}, {.kind = cubic, .to = {0, 0}, .first = {1, 1}, .second = {0, 1}}}}}, .parts = {"edge"}},
            Region{.contours = {{{0, 0}, {{.kind = quadratic, .to = {1, 0}, .first = {0.5, 1}}, {.kind = straight, .to = {0, 0}}}}}, .parts = {"edge"}},
            Region{.contours = {{{0, 0}, {{.kind = straight, .to = {1, 0}}, {.kind = quadratic, .to = {0, 0}, .first = {0.5, 1}}}}}, .parts = {"edge"}}};
        for (std::size_t which = 0; which < domes.size(); ++which) {
            const geom::ClusteredMesh made = geom::mesh_of(domes[which], 0.2, 2e-3);
            const auto& mesh = made.mesh;
            std::vector<std::pair<double, double>> lit;  // across the dome, and how much of a light from +x it has there
            std::map<std::pair<float, float>, float> runs;  // where a corner of the dome is, and how far along the edge it says
            std::size_t torn = 0;
            for (std::size_t first = 0; first < mesh.indices.size(); first += 3) {
                const auto a = mesh.indices[first], b = mesh.indices[first + 1], c = mesh.indices[first + 2];
                if (mesh.normals[a].z != 0 || mesh.normals[a].y == -1) continue;  // a face, or the straight side below
                for (const auto corner : {a, b, c}) {
                    const auto known = runs.try_emplace({mesh.positions[corner].x, mesh.positions[corner].y}, mesh.uvs[corner].x).first;
                    torn += std::abs(known->second - mesh.uvs[corner].x) > 1e-6f;
                }
                for (int one = 0; one <= 8; ++one)
                    for (int two = 0; one + two <= 8; ++two) {
                        const float u = one / 8.0f, v = two / 8.0f, w = 1 - u - v;
                        lit.emplace_back(mesh.positions[a].x * w + mesh.positions[b].x * u + mesh.positions[c].x * v,
                                         math::normalized(mesh.normals[a] * w + mesh.normals[b] * u + mesh.normals[c] * v).x);
                    }
            }
            expect(lit.size() > 45 * 8) << which << ": " << lit.size() / 45 << " triangles";
            expect(torn == 0u) << which << ": " << torn << " corners where the way along the edge jumps from one facet to the next";
            if (lit.empty()) continue;
            std::ranges::sort(lit);
            double back = 0;
            for (std::size_t at = 1; at < lit.size(); ++at) back = std::max(back, lit[at - 1].second - lit[at].second);
            expect(back < 1e-3) << which << ": the light goes back by " << back;
            expect(lit.front().second < -0.8 && lit.back().second > 0.8) << which << ": " << lit.front().second << " to " << lit.back().second;
        }
        // The tangent of every corner of a side is the way its uv runs across it, and its bitangent up.
        for (const Region& region : {bracket(), domes[0], domes[1]}) {
            const geom::ClusteredMesh made = geom::mesh_of(region, 0.2, 2e-3);
            const auto& mesh = made.mesh;
            std::size_t wrong = 0;
            for (std::size_t first = 0; first < mesh.indices.size(); first += 3) {
                const auto a = mesh.indices[first], b = mesh.indices[first + 1], c = mesh.indices[first + 2];
                if (mesh.normals[a].z != 0) continue;
                const math::Vec3 one = mesh.positions[b] - mesh.positions[a], two = mesh.positions[c] - mesh.positions[a];
                const math::Vec2 across{mesh.uvs[b].x - mesh.uvs[a].x, mesh.uvs[b].y - mesh.uvs[a].y}, along{mesh.uvs[c].x - mesh.uvs[a].x, mesh.uvs[c].y - mesh.uvs[a].y};
                const float area = across.x * along.y - along.x * across.y;
                if (area == 0) continue;
                const math::Vec3 rising = (one * along.y - two * across.y) * (1 / area);
                for (const auto corner : {a, b, c}) {
                    const math::Vec3 tangent{mesh.tangents[corner].x, mesh.tangents[corner].y, mesh.tangents[corner].z};
                    const math::Vec3 normal = mesh.normals[corner];
                    const float up = (normal.x * tangent.y - normal.y * tangent.x) * mesh.tangents[corner].w;
                    wrong += !(math::dot(rising, tangent) > 0 && up > 0);
                }
            }
            expect(wrong == 0u) << wrong << " corners";
        }
    };

    "to a length, for a file: closed, within it of the shape"_test = [] {
        const Region plate = bracket();
        for (const double within : {1.0, 0.01, 1e-4}) {
            const geom::ClusteredMesh mesh = geom::mesh_of(plate, 6, within);
            expect(closed(mesh));
            double worst = 0;
            for (std::size_t first = 0; first < mesh.mesh.indices.size(); first += 3) {
                const auto at = [&](std::size_t which) { return math::widened(mesh.mesh.positions[mesh.mesh.indices[first + which]]); };
                for (const Vec3d place : {at(0), (at(0) + at(1) + at(2)) * (1.0 / 3), (at(0) + at(1)) * 0.5, (at(1) + at(2)) * 0.5, (at(2) + at(0)) * 0.5}) worst = std::max(worst, off_plate(plate, 6, place));
            }
            expect(worst <= within + 1e-5) << worst << " for " << within;
            expect(std::abs(geom::volume(mesh.mesh) - geom::area(plate) * 6) <= 6 * 400 * within + 1e-2) << geom::volume(mesh.mesh);
        }
    };
}};
