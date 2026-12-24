// Shapes cut for a view (`mrender.mesh:shapes`): a thousand seen from about as far share a mesh or a few; what does not
// change is not made again and stays in its place, so a device loads nothing for it; a mesh nothing is drawn by is let go
// of; what is drawn is a function of the view and not of the way to it.
import std;
import mrender.mesh;
import mrender.scene;
import mlibs.geom;
import mlibs.math;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace mesh = mrender::mesh;
namespace scene = mrender::scene;
namespace geom = mlibs::geom;
namespace math = mlibs::math;

namespace {

scene::View looking(math::Vec3 eye, math::Vec3 at) { return {.view = math::look_at(eye, at, {0, 1, 0}), .projection = math::perspective_reversed(0.87f, 1.6f, 1e-3f * math::length(eye - at))}; }

struct World {
    scene::Scene                scene;
    std::vector<mesh::Standing> standing;
    void put(geom::Form form, math::Vec3d at, double size = 1) {
        const scene::Id id = standing.size() + 1;
        const auto shape = geom::shape_of(form);
        expect(scene.add({.id = id, .bounds = shape->bounds()}).has_value());
        standing.push_back({.id = id, .shape = shape, .at = at, .size = {size, size, size}});
    }
};
std::size_t kept(const mesh::Shapes& shapes) {
    return static_cast<std::size_t>(std::ranges::count_if(shapes.places(), [](const auto& one) { return one != nullptr; }));
}

}  // namespace

static UTest cases{"mrender.mesh shapes", [] {

    "a thousand balls: a few meshes for them all, and none made or moved while the view rests"_test = [] {
        World world;
        for (int index = 0; index < 1000; ++index) world.put(geom::Form::sphere, {static_cast<double>(index % 40) * 2 - 39, 0, static_cast<double>(index / 40) * -2.0});
        const scene::View view = looking({0, 12, 30}, {0, 0, -20});
        mesh::Shapes shapes;
        shapes.cut(world.standing, world.scene, view, 800);
        std::println("    {} meshes for 1000 balls", kept(shapes));
        expect(le(kept(shapes), std::size_t{5}));
        const std::vector before(shapes.places().begin(), shapes.places().end());
        const std::uint64_t changed = world.scene.changed();
        shapes.cut(world.standing, world.scene, view, 800);
        expect(std::ranges::equal(before, shapes.places())) << "the same meshes in the same places";
        expect(eq(world.scene.changed(), changed)) << "nothing is as it was not, so nothing is listed as changed";
        // What did change is listed: one that moved, and it alone.
        world.standing[3].at.y += 0.25;
        shapes.cut(world.standing, world.scene, view, 800);
        expect(eq(world.scene.changed(), changed + 1));
    };

    "one looked at closely gets its own mesh, the others' stay where they were; looked away from, it is let go of"_test = [] {
        World world;
        world.put(geom::Form::sphere, {0, 0, 0});
        for (int index = 0; index < 5; ++index) world.put(geom::Form::box, {static_cast<double>(index) * 3 - 6, 0, -40});
        mesh::Shapes shapes;
        shapes.cut(world.standing, world.scene, looking({0, 0, 6}, {0, 0, 0}), 800);
        const auto box = shapes.places()[world.scene.find(2)->mesh];
        const std::uint32_t place = world.scene.find(2)->mesh;
        shapes.cut(world.standing, world.scene, looking({0, 0, 0.501f}, {0, 0, 0.5f}), 800);
        const std::size_t near = shapes.places()[world.scene.find(1)->mesh]->mesh.mesh.triangles();
        expect(world.scene.find(2)->mesh == place && shapes.places()[place] == box) << "the boxes' mesh is where it was";
        expect(near < 100'000u) << near;
        shapes.cut(world.standing, world.scene, looking({0, 0, 300}, {0, 0, 0}), 800);
        expect(eq(kept(shapes), std::size_t{2}));
        // Reached another way, the same is drawn.
        mesh::Shapes straight;
        scene::Scene again = world.scene;
        straight.cut(world.standing, again, looking({0, 0, 300}, {0, 0, 0}), 800);
        for (const scene::Id id : {1, 2, 6}) {
            const auto& one = shapes.places()[world.scene.find(id)->mesh]->mesh.mesh;
            const auto& other = straight.places()[again.find(id)->mesh]->mesh.mesh;
            expect(one.positions == other.positions && one.indices == other.indices && world.scene.find(id)->world.values == again.find(id)->world.values) << id;
        }
    };

    "a zoom onto a ball, frame by frame: at most a hundred thousand triangles, and most frames make none"_test = [] {
        World world;
        world.put(geom::Form::sphere, {0, 0, 0});
        const math::Vec3 under = math::normalized(math::Vec3{0.31f, 0.52f, 0.8f});
        mesh::Shapes shapes;
        const geom::Drawn* before = nullptr;
        std::size_t frames = 0, cuts = 0, most = 0;
        std::vector<double> took;
        for (float clear = 8; clear > 1e-4f; clear *= 0.97f, ++frames) {
            const scene::View view = {.view = math::look_at(under * (0.5f + clear), under * 0.5f, {0, 1, 0}), .projection = math::perspective_reversed(0.87f, 1.6f, clear * 1e-6f)};
            const auto began = std::chrono::steady_clock::now();
            shapes.cut(world.standing, world.scene, view, 1080);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
            const geom::Drawn* now = shapes.places()[world.scene.find(1)->mesh].get();
            if (now != before) ++cuts, took.push_back(ms);
            before = now, most = std::max(most, now->mesh.mesh.triangles());
        }
        std::ranges::sort(took);
        std::println("    {} frames, {} of them cut the ball again: {:.2f} ms at the median, {:.2f} at most; at most {} triangles", frames, cuts, took[took.size() / 2], took.back(), most);
        expect(lt(most, std::size_t{100'000}));
        expect(lt(cuts * 3, frames)) << cuts;
    };

    "the part a ray meets, and none where it meets nothing or the shape is hidden"_test = [] {
        World world;
        world.put(geom::Form::cylinder, {0, 0, 0}, 2);
        mesh::Shapes shapes;
        const scene::View view = looking({0, 3, 6}, {0, 0, 0});
        shapes.cut(world.standing, world.scene, view, 800);
        const auto name = [&](geom::Ray ray) -> std::string {
            const auto part = shapes.part(world.scene, 1, ray);
            return part ? world.standing[0].shape->part_name(*part) : "nothing";
        };
        expect(eq(name({{0, 5, 0}, {0, -1, 0}}), std::string("top")) && eq(name({{0, 0, 5}, {0, 0, -1}}), std::string("side")) && eq(name({{3, 0, 5}, {0, 0, -1}}), std::string("nothing")));
        auto hidden = *world.scene.find(1);
        hidden.hidden = true;
        expect(world.scene.set(hidden).has_value());
        shapes.cut(world.standing, world.scene, view, 800);
        expect(!shapes.part(world.scene, 1, {{0, 5, 0}, {0, -1, 0}}) && shapes.meshes().empty());
    };
}};
