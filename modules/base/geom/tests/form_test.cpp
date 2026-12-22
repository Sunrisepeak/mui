// Forms kept as what they are (`:form`, D-415): the mesh a view of one needs is within a tenth of a pixel of the form at
// every distance from ten thousand of its sizes to a ten-millionth of one from its surface, holds all of it that the view
// has, is never more than some tens of thousands of triangles, is closed and faces out, and is a function of the view alone.
import std;
import mlibs.geom;
import mlibs.math;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace geom = mlibs::geom;
namespace math = mlibs::math;
using geom::Form, math::Vec3d;

namespace {

double dot(Vec3d one, Vec3d other) { return one.x * other.x + one.y * other.y + one.z * other.z; }
double length(Vec3d vector) { return std::sqrt(dot(vector, vector)); }
Vec3d normalized(Vec3d vector) { return vector * (1 / length(vector)); }
Vec3d cross(Vec3d one, Vec3d other) { return {one.y * other.z - one.z * other.y, one.z * other.x - one.x * other.z, one.x * other.y - one.y * other.x}; }

// An eye looking at a place, 1200 × 800 pixels, 50 degrees high: what it asks, and the ray of a pixel.
struct Looking {
    static constexpr double width = 1200, height = 800;
    Vec3d eye, forward, right, up;
    double focal = height / 2 / std::tan(25 * std::numbers::pi / 180);
    Looking(Vec3d from, Vec3d at) : eye(from), forward(normalized(at - from)), right(normalized(cross(forward, std::abs(forward.y) < 0.99 ? Vec3d{0, 1, 0} : Vec3d{1, 0, 0}))), up(cross(right, forward)) {}
    [[nodiscard]] Vec3d ray(double x, double y) const { return normalized(forward * focal + right * (x - width / 2) + up * (height / 2 - y)); }
    [[nodiscard]] geom::Asked asked(double nearest) const {
        geom::Asked out{.eye = eye, .pixels = focal, .bounds = {}, .nearest = nearest};
        const auto side = [&](Vec3d one, Vec3d other) {
            const Vec3d inward = normalized(cross(one, other));
            out.bounds.push_back({inward, -dot(inward, eye)});
        };
        const Vec3d a = ray(0, 0), b = ray(width, 0), c = ray(width, height), d = ray(0, height);
        side(b, a), side(c, b), side(d, c), side(a, d);
        for (geom::Bounding& one : out.bounds)
            if (dot(one.inward, forward) < 0) one.inward = one.inward * -1, one.offset = -one.offset;
        out.bounds.push_back({forward, -dot(forward, eye) - nearest});
        return out;
    }
};
Vec3d corner(const geom::ClusteredMesh& mesh, const geom::Patches& patches, std::uint32_t index) { return math::widened(mesh.mesh.positions[index]) + patches.middle; }

// Each directed edge of a closed surface is met once the other way.
bool closed(const geom::ClusteredMesh& made) {
    std::map<std::array<float, 3>, int> numbers;
    std::map<std::pair<int, int>, int> edges;
    const auto number = [&](std::uint32_t index) {
        const math::Vec3 at = made.mesh.positions[index];
        return numbers.try_emplace({at.x + 0.0f, at.y + 0.0f, at.z + 0.0f}, static_cast<int>(numbers.size())).first->second;
    };
    for (std::size_t first = 0; first < made.mesh.indices.size(); first += 3)
        for (std::size_t side = 0; side < 3; ++side) {
            const int from = number(made.mesh.indices[first + side]), to = number(made.mesh.indices[first + (side + 1) % 3]);
            ++edges[{from, to}], --edges[{to, from}];
        }
    return std::ranges::all_of(edges, [](const auto& one) { return one.second == 0; });
}

}  // namespace

static UTest cases{"mlibs.geom form", [] {

    "a form that is small in the picture is whole: closed, facing out, its corners on it"_test = [] {
        for (const Form form : {Form::box, Form::sphere, Form::cylinder})
            for (const double away : {3.0, 40.0, 4000.0})
                for (const Vec3d size : {Vec3d{1, 1, 1}, Vec3d{2, 0.5, 1}, Vec3d{-1, 1, 1}}) {
                    const geom::Formed formed{form, size, math::Quat::about({0.6f, 0.8f, 0}, 0.7f)};
                    const auto patches = geom::patches_for(formed, {.eye = {0, 0, away}, .pixels = 800});
                    const auto mesh = geom::mesh_of(formed, patches);
                    expect(patches.whole && closed(mesh)) << static_cast<int>(form) << " at " << away;
                    const double volume = geom::volume(mesh.mesh), whole = std::abs(size.x * size.y * size.z) * (form == Form::box ? 1 : form == Form::sphere ? std::numbers::pi / 6 : std::numbers::pi / 4);
                    expect(volume > 0 && volume <= whole * 1.00001 && volume > whole * (away > 100 ? 0.93 : 0.99)) << volume << " of " << whole;
                }
        const auto sheet = geom::mesh_of({Form::sheet}, geom::patches_for({Form::sheet}, {.eye = {0, 3, 0}, .pixels = 800}));
        expect(eq(sheet.mesh.triangles(), std::size_t{2}) && sheet.mesh.normals.front().y == 1);
    };

    "within a tenth of a pixel of the ball at every distance, all that the view has of it, and never many triangles"_test = [] {
        const geom::Formed ball{Form::sphere, {1, 1, 1}, {}};
        std::size_t most = 0;
        double worst = 0;
        for (double height = 1e4; height > 0.9e-7; height /= 3.7) {
            // Over a place on it, looking at it a little from the side, and at its edge where it is near.
            const Vec3d under = normalized(Vec3d{0.31, 0.52, 0.8});
            const Vec3d aside = normalized(cross(under, {0, 1, 0}));
            for (const double slant : {0.0, 0.9}) {
                const Vec3d eye = under * (0.5 + height) + aside * (height * slant);
                const Looking view(eye, under * 0.5);
                const auto patches = geom::patches_for(ball, view.asked(height * 1e-3));
                const auto mesh = geom::mesh_of(ball, patches);
                most = std::max(most, mesh.mesh.triangles());
                expect(eq(patches, geom::patches_for(ball, view.asked(height * 1e-3)))) << "the view alone says it";
                // Every triangle: its corners on the ball, its middle and its edges' within a tenth of a pixel.
                for (std::size_t first = 0; first < mesh.mesh.indices.size(); first += 3) {
                    const Vec3d a = corner(mesh, patches, mesh.mesh.indices[first]), b = corner(mesh, patches, mesh.mesh.indices[first + 1]), c = corner(mesh, patches, mesh.mesh.indices[first + 2]);
                    for (const Vec3d at : {(a + b + c) * (1.0 / 3), (a + b) * 0.5, (b + c) * 0.5, (c + a) * 0.5}) worst = std::max(worst, std::abs(length(at) - 0.5) * view.focal / std::max(length(at - eye), height * 1e-3));
                }
                // Every place of the ball a pixel's ray meets first is on a patch.
                std::size_t met = 0, missed = 0;
                for (int row = 0; row <= 20; ++row)
                    for (int column = 0; column <= 30; ++column) {
                        const Vec3d along = view.ray(column * 40.0, row * 40.0);
                        const double middle = dot(eye, along), inside = middle * middle - (length(eye) - 0.5) * (length(eye) + 0.5);
                        if (inside <= 0 || middle >= 0) continue;
                        const Vec3d at = eye + along * (-middle - std::sqrt(inside));
                        ++met;
                        double u = std::atan2(-at.z, at.x) / (2 * std::numbers::pi);
                        const double v = std::acos(std::clamp(at.y * 2, -1.0, 1.0)) / std::numbers::pi;
                        const geom::Patch& part = patches.seen.front();
                        while (u < part.u_from) u += 1;
                        missed += patches.seen.empty() || u > part.u_to || v < part.v_from || v > part.v_to;
                    }
                expect(met > 0 && missed == 0) << missed << " of " << met << " at " << height;
            }
        }
        std::println("    at most {} triangles, at most {:.3f} of a pixel from the ball", most, worst);
        expect(lt(worst, 0.1)) << worst;
        expect(lt(most, std::size_t{200'000})) << most;
    };

    "a wall ten kilometres long, a tenth of a millimetre of it in view: its corners near the eye, to a hundred-thousandth of that"_test = [] {
        const geom::Formed wall{Form::box, {1e4, 3, 0.2}, {}};
        const Vec3d corner_at{5e3, 1.5, 0.1};
        const Looking view(corner_at + Vec3d{4e-5, 5e-5, 1.2e-4}, corner_at);
        const auto patches = geom::patches_for(wall, view.asked(1e-7));
        const auto mesh = geom::mesh_of(wall, patches);
        expect(!patches.whole && patches.seen.size() >= 2u);
        double farthest = 0, off = 1;
        for (const math::Vec3& at : mesh.mesh.positions) {
            const Vec3d place = math::widened(at) + patches.middle;
            farthest = std::max(farthest, length(place - corner_at));
            off = std::min(off, length(place - corner_at));
        }
        expect(lt(farthest, 0.02)) << farthest;
        expect(lt(off, 1e-9)) << "the wall's own corner is a corner: " << off;
    };

    "a zoom changes the patches at halvings alone, and faces that meet share their corners"_test = [] {
        const geom::Formed post{Form::cylinder, {1, 2, 1}, {}};
        std::size_t changes = 0, looks = 0;
        geom::Patches before;
        for (double away = 40; away > 2; away *= 0.99, ++looks) {
            const auto patches = geom::patches_for(post, {.eye = {0, 1, away}, .pixels = 800});
            changes += looks > 0 && !(patches == before);
            before = patches;
            expect(closed(geom::mesh_of(post, patches))) << away;
        }
        expect(looks > 250u && changes <= 4u) << changes << " of " << looks;
    };
}};
