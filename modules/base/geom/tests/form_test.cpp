// Shapes and the meshes a view needs of them (`:form`). A form's mesh is within a tenth of a pixel of it at every distance
// from ten thousand of its sizes to a ten-millionth of one from its surface, is never more than some hundred thousand
// triangles, is closed and faces out, and is a function of the view alone; a wall kilometres long is drawn to a small part
// of a pixel where a tenth of a millimetre of it fills the view; each triangle is of a part with a name; and a shape someone
// else keeps answers the same questions.
import std;
import mlibs.geom;
import mlibs.math;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace geom = mlibs::geom;
namespace math = mlibs::math;
using geom::Form, math::Vec3d;

namespace {

double length(Vec3d vector) { return std::sqrt(dot(vector, vector)); }
Vec3d normalized(Vec3d vector) { return vector * (1 / length(vector)); }

// An eye looking at a place, 1200 × 800 pixels, 50 degrees high: what it asks of a shape.
struct Looking {
    static constexpr double width = 1200, height = 800;
    Vec3d eye, forward, right, up;
    double focal = height / 2 / std::tan(25 * std::numbers::pi / 180);
    Looking(Vec3d from, Vec3d at) : eye(from), forward(normalized(at - from)), right(normalized(cross(forward, std::abs(forward.y) < 0.99 ? Vec3d{0, 1, 0} : Vec3d{1, 0, 0}))), up(cross(right, forward)) {}
    [[nodiscard]] Vec3d ray(double x, double y) const { return normalized(forward * focal + right * (x - width / 2) + up * (height / 2 - y)); }
    [[nodiscard]] geom::Asked asked(double nearest, Vec3d size = {1, 1, 1}) const {
        geom::Asked out{.size = size, .eye = eye, .pixels = focal, .nearest = nearest};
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
// Where a renderer has a corner of it, a shape `size` large about the origin, the world given from `from`: by one matrix of
// floats, as every corner of a picture is placed.
Vec3d corner(const geom::Drawn& drawn, std::uint32_t index, Vec3d size = {1, 1, 1}, Vec3d from = {}) {
    const Vec3d middle{drawn.middle.x * size.x, drawn.middle.y * size.y, drawn.middle.z * size.z};
    const math::Mat4 placed = math::translation(math::narrowed(middle - from)) * math::scaling(math::narrowed(size));
    return math::widened(math::point(placed, drawn.mesh.mesh.positions[index])) + from;
}

// Each directed edge of a closed surface is met once the other way.
bool closed(const geom::ClusteredMesh& made) {
    const auto& mesh = made.mesh;
    // Corners that are one place are one number: in the order of their places.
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

}  // namespace

static UTest cases{"mlibs.geom form", [] {

    "a form that is small in the picture: closed, facing out, near its volume; one mesh for all that are cut alike"_test = [] {
        for (const Form form : {Form::box, Form::sphere, Form::cylinder})
            for (const double away : {6.0, 40.0, 4000.0}) {
                const auto shape = geom::shape_of(form);
                const auto one = shape->drawn_for({.eye = {0, 0, away}, .pixels = 800}, nullptr);
                const auto other = shape->drawn_for({.size = {1, 0.7, 1}, .turn = math::Quat::about({0.6f, 0.8f, 0}, 0.7f), .eye = {away, 0, 0}, .pixels = 800}, nullptr);
                expect(closed(one->mesh)) << static_cast<int>(form) << " at " << away;
                expect(one == other) << "one mesh for the two of them";
                // No more than a tenth of a pixel inside it all over: that much of its surface's worth is all it may lack.
                const double volume = geom::volume(one->mesh.mesh), whole = form == Form::box ? 1 : form == Form::sphere ? std::numbers::pi / 6 : std::numbers::pi / 4;
                const double bent = form == Form::box ? 0 : std::numbers::pi, lacks = bent * 0.1 * away / 800;
                expect(volume <= whole * 1.00001 && volume > whole * 0.99999 - lacks) << volume << " of " << whole << ", may lack " << lacks;
            }
        const auto sheet = geom::shape_of(Form::sheet)->drawn_for({.eye = {0, 3, 0}, .pixels = 800}, nullptr);
        expect(eq(sheet->mesh.mesh.triangles(), std::size_t{2}) && sheet->mesh.mesh.normals.front().y == 1);
    };

    "within a tenth of a pixel of the ball at every distance, closed, and never many triangles"_test = [] {
        const auto ball = geom::shape_of(Form::sphere);
        std::size_t most = 0;
        double worst = 0;
        for (double height = 1e4; height > 0.9e-7; height /= 3.7) {
            // Over a place on it: straight down, a little from the side, and over its edge toward the horizon.
            const Vec3d under = normalized(Vec3d{0.31, 0.52, 0.8}), aside = normalized(cross(under, {0, 1, 0}));
            for (const double slant : {0.0, 0.9, 6.0}) {
                const Vec3d looked_at = under * 0.5;
                const Looking view(looked_at + under * height + aside * (height * slant), looked_at);
                const geom::Asked asked = view.asked(height * 1e-3);
                const auto drawn = ball->drawn_for(asked, nullptr);
                const auto& mesh = drawn->mesh.mesh;
                most = std::max(most, mesh.triangles());
                expect(ball->drawn_for(asked, drawn) == drawn) << "asked again, the same";
                expect(closed(drawn->mesh)) << height << " " << slant;
                // What the view has of it: within its sides, and not behind the ball's own horizon (a flat piece there is
                // inside the ball, so nothing of it stands out past the horizon either).
                const auto within = [&](Vec3d at) { return dot(at, view.eye) >= 0.25 && std::ranges::all_of(asked.bounds, [&](const geom::Bounding& side) { return dot(side.inward, at) + side.offset >= 0; }); };
                for (std::size_t first = 0; first < mesh.indices.size(); first += 3) {
                    const Vec3d a = corner(*drawn, mesh.indices[first], {1, 1, 1}, looked_at), b = corner(*drawn, mesh.indices[first + 1], {1, 1, 1}, looked_at), c = corner(*drawn, mesh.indices[first + 2], {1, 1, 1}, looked_at);
                    for (const Vec3d at : {a, (a + b + c) * (1.0 / 3), (a + b) * 0.5, (b + c) * 0.5, (c + a) * 0.5})
                        if (within(at)) worst = std::max(worst, std::abs(length(at) - 0.5) * view.focal / length(at - view.eye));
                }
            }
        }
        std::println("    at most {} triangles, at most {:.3f} of a pixel from the ball", most, worst);
        expect(lt(worst, 0.1)) << worst;
        expect(lt(most, std::size_t{200'000})) << most;
    };

    "a picture lies on a ball the same whichever way it is cut: each corner's place in it by its latitude and longitude about y"_test = [] {
        const auto ball = geom::shape_of(Form::sphere);
        // Looked at along each axis and between them: the poles of its cuts on x, y and z.
        std::set<int> poles;
        for (const Vec3d eye : {Vec3d{0.1, 0.8, 0.9}, Vec3d{0.9, 0.1, 0.8}, Vec3d{0.9, 0.8, 0.1}, Vec3d{0, 0, 0.8}, Vec3d{0, -0.9, 0}}) {
            const geom::Asked asked{.eye = eye, .pixels = 900, .nearest = 1e-6};
            poles.insert(geom::cuts_for(Form::sphere, asked).poles);
            const auto drawn = ball->drawn_for(asked, nullptr);
            const auto& mesh = drawn->mesh.mesh;
            double worst = 0;
            for (std::size_t index = 0; index < mesh.positions.size(); ++index) {
                const Vec3d at = corner(*drawn, static_cast<std::uint32_t>(index)) * 2;
                const double off = std::hypot(at.x, at.z), down = std::atan2(off, at.y) / std::numbers::pi;
                worst = std::max(worst, std::abs(mesh.uvs[index].y - down));
                if (off < 1e-6) continue;  // at a pole every longitude is there
                double round = std::atan2(-at.z, at.x) / (2 * std::numbers::pi);
                round -= std::floor(round);
                const double apart = std::abs(mesh.uvs[index].x - round);
                worst = std::max(worst, std::min(apart, 1 - apart) * off);
            }
            expect(worst < 1e-6) << worst;
            // And no triangle goes from one edge of the picture to the other.
            for (std::size_t first = 0; first < mesh.indices.size(); first += 3) {
                const float one = mesh.uvs[mesh.indices[first]].x, two = mesh.uvs[mesh.indices[first + 1]].x, three = mesh.uvs[mesh.indices[first + 2]].x;
                expect(std::max({one, two, three}) - std::min({one, two, three}) <= 0.51f);
            }
        }
        expect(eq(poles.size(), std::size_t{3}));
    };

    "a wall ten kilometres long, a tenth of a millimetre of it in view: every place of it the view has is drawn within a sixty-fourth of a pixel"_test = [] {
        const Vec3d size{1e4, 3, 0.2};
        // At a corner of it, and part of the way along its upper edge, whose ends are kilometres off.
        for (const Vec3d looked_at : {Vec3d{5e3, 1.5, 0.1}, Vec3d{1234.5678, 1.5, 0.1}}) {
            const Looking view(looked_at + Vec3d{4e-5, 5e-5, 1.2e-4}, looked_at);
            const auto drawn = geom::shape_of(Form::box)->drawn_for(view.asked(1e-7, size), nullptr);
            const auto& mesh = drawn->mesh.mesh;
            expect(closed(drawn->mesh) && mesh.triangles() < 100'000u) << mesh.triangles();
            // Along each side of a triangle, where it comes nearest the eye: how far the floats there are from the wall.
            double worst = 0;
            for (std::size_t first = 0; first < mesh.indices.size(); first += 3)
                for (std::size_t side = 0; side < 3; ++side) {
                    const Vec3d from = corner(*drawn, mesh.indices[first + side], size, looked_at), along = corner(*drawn, mesh.indices[first + (side + 1) % 3], size, looked_at) - from;
                    const Vec3d at = from + along * std::clamp(dot(view.eye - from, along) / std::max(dot(along, along), 1e-300), 0.0, 1.0);
                    const double off = std::min({std::abs(std::abs(at.x) - 5e3), std::abs(std::abs(at.y) - 1.5), std::abs(std::abs(at.z) - 0.1)});
                    worst = std::max(worst, off * view.focal / std::max(length(at - view.eye), 1e-7));
                }
            std::println("    {} triangles, {:.5f} of a pixel off at most", mesh.triangles(), worst);
            expect(lt(worst, 1.0 / 64)) << worst;
        }
    };

    "a zoom changes the mesh now and then, four times to a doubling of its cuts, and it is closed at each"_test = [] {
        const auto post = geom::shape_of(Form::cylinder);
        std::size_t changes = 0, looks = 0;
        std::shared_ptr<const geom::Drawn> before;
        for (double away = 40; away > 2; away *= 0.99, ++looks) {
            const auto drawn = post->drawn_for({.size = {1, 2, 1}, .eye = {0, 1, away}, .pixels = 800}, before);
            changes += looks > 0 && drawn != before;
            before = drawn;
            expect(closed(drawn->mesh)) << away;
        }
        expect(looks > 250u && changes * 10 < looks) << changes << " of " << looks;
    };

    "a part of a shape has a number and a name, the same however the shape is cut"_test = [] {
        const auto post = geom::shape_of(Form::cylinder);
        std::set<std::string> names;
        for (const double away : {900.0, 1.2}) {
            const auto drawn = post->drawn_for({.eye = {0, 0.4, away}, .pixels = 800}, nullptr);
            const auto& mesh = drawn->mesh.mesh;
            for (std::uint32_t triangle = 0; triangle < mesh.triangles(); ++triangle) {
                const math::Vec3 one = mesh.positions[mesh.indices[triangle * 3]], two = mesh.positions[mesh.indices[triangle * 3 + 1]], three = mesh.positions[mesh.indices[triangle * 3 + 2]];
                const math::Vec3 faces = math::normalized(math::cross(two - one, three - one));
                const std::string name = post->part_name(geom::part_of(drawn->mesh, triangle));
                names.insert(name);
                expect(name == (faces.y > 0.99f ? "top" : faces.y < -0.99f ? "bottom" : "side"));
            }
        }
        expect(eq(names.size(), std::size_t{3}));
    };

    "the rim of some triangles: a face's four sides, the six a box is seen by from a corner, a post's two circles"_test = [] {
        const auto along = [](const geom::Drawn& drawn, const std::vector<std::uint32_t>& rim) {
            double sum = 0;
            for (std::size_t at = 0; at < rim.size(); ++at) sum += length(corner(drawn, rim[(at + 1) % rim.size()]) - corner(drawn, rim[at]));
            return sum;
        };
        for (const double away : {50.0, 1.5}) {  // cut nowhere, and cut closely about a corner
            const Vec3d eye{away, away * 0.9, away * 0.8};
            const auto box = geom::shape_of(Form::box)->drawn_for({.eye = eye, .pixels = 900, .nearest = 1e-6}, nullptr);
            const auto& mesh = box->mesh.mesh;
            const auto places = geom::places_of(mesh);
            std::vector<std::uint8_t> top(mesh.triangles()), facing(mesh.triangles());
            for (std::uint32_t triangle = 0; triangle < mesh.triangles(); ++triangle) {
                const std::uint32_t part = geom::part_of(box->mesh, triangle);
                top[triangle] = part == 2, facing[triangle] = part == 0 || part == 2 || part == 4;  // right, top, front
            }
            const auto one = geom::rims_of(mesh, places, top), seen = geom::rims_of(mesh, places, facing);
            expect(fatal(one.size() == 1 && seen.size() == 1)) << one.size() << " " << seen.size();
            expect(std::abs(along(*box, one[0]) - 4) < 1e-5 && std::abs(along(*box, seen[0]) - 6) < 1e-5) << along(*box, seen[0]);
            const auto post = geom::shape_of(Form::cylinder)->drawn_for({.eye = eye, .pixels = 900, .nearest = 1e-6}, nullptr);
            std::vector<std::uint8_t> side(post->mesh.mesh.triangles());
            for (std::uint32_t triangle = 0; triangle < side.size(); ++triangle) side[triangle] = geom::part_of(post->mesh, triangle) == 0;
            const auto circles = geom::rims_of(post->mesh.mesh, geom::places_of(post->mesh.mesh), side);
            expect(eq(circles.size(), std::size_t{2}));
            for (const auto& circle : circles) expect(std::abs(along(*post, circle) - std::numbers::pi) < 0.02);
        }
    };

    "a shape someone else keeps is asked the same: a saddle, cut as its keeper knows how; and a mesh is one, the same for every view"_test = [] {
        // y = x² − z² over a square: its keeper cuts it by its own bend.
        struct Saddle final : geom::Shape {
            geom::Box3 bounds() const override { return {{-1, -1, -1}, {1, 1, 1}}; }
            std::shared_ptr<const geom::Drawn> drawn_for(const geom::Asked& asked, std::shared_ptr<const geom::Drawn> before) const override {
                const double near = std::max(length(asked.eye) - 1.8, asked.nearest), step = std::sqrt(4 * asked.apart * near / (asked.pixels * 2));
                const auto across = static_cast<std::uint32_t>(std::clamp(std::exp2(std::ceil(std::log2(2 / step))), 2.0, 512.0));
                if (before && before->mesh.mesh.triangles() == across * across * 4) return before;
                auto out = std::make_shared<geom::Drawn>();
                out->mesh = *geom::clustered(geom::surface([](float x, float z) { return x * x - z * z; }, {-1, 1}, {-1, 1}, across, across));
                out->bounds = bounds();
                return out;
            }
            std::string part_name(std::uint32_t) const override { return "saddle"; }
        };
        const std::shared_ptr<const geom::Shape> saddle = std::make_shared<Saddle>();
        const auto far = saddle->drawn_for({.eye = {0, 0, 200}, .pixels = 800}, nullptr), near = saddle->drawn_for({.eye = {0, 0, 4}, .pixels = 800}, far);
        expect(near->mesh.mesh.triangles() > far->mesh.mesh.triangles() * 4 && saddle->drawn_for({.eye = {0, 0, 4}, .pixels = 800}, near) == near);
        const auto fixed = geom::shape_of(*geom::clustered(geom::box({1, 1, 1})));
        expect(fixed->drawn_for({.eye = {0, 0, 4}}, nullptr) == fixed->drawn_for({.eye = {0, 0, 4000}}, nullptr) && fixed->bounds().high.x == 1);
    };

    "a form of no extent along an axis, seen with the eye in its plane or off it, is cut at places that are numbers"_test = [] {
        for (const geom::Form form : {geom::Form::box, geom::Form::sphere, geom::Form::cylinder, geom::Form::sheet})
            for (const geom::Vec3d size : {geom::Vec3d{1, 0, 1}, geom::Vec3d{0, 1, 1}, geom::Vec3d{1, 1, 0}})
                for (const geom::Vec3d eye : {geom::Vec3d{0, 0, 0.8}, geom::Vec3d{0.7, 0, 0}, geom::Vec3d{0, 0.6, 0.3}}) {
                    const geom::Cuts cuts = geom::cuts_for(form, {.size = size, .eye = eye, .pixels = 2000});
                    bool numbers = std::isfinite(cuts.middle.x) && std::isfinite(cuts.middle.y) && std::isfinite(cuts.middle.z);
                    for (const std::vector<double>& one : cuts.at)
                        for (const double at : one) numbers = numbers && std::isfinite(at);
                    expect(numbers) << static_cast<int>(form) << size.x << size.y << size.z << eye.x << eye.y << eye.z;
                }
    };
}};
