// A warm frame of mrender.mesh allocates nothing: shapes cut again for a view they were cut for, and a picture developed
// again with a bloom and a grain. Every allocation is counted by replacing `operator new`.
import std;
import mrender.mesh;
import mrender.scene;
import mlibs.geom;
import mlibs.math;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;

namespace {
std::atomic<std::uint64_t> allocations{0};
}
void* operator new(std::size_t size) {
    allocations.fetch_add(1, std::memory_order_relaxed);
    if (void* memory = std::malloc(size ? size : 1)) return memory;
    std::terminate();
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete(void* memory, std::size_t) noexcept { std::free(memory); }
void operator delete[](void* memory) noexcept { std::free(memory); }
void operator delete[](void* memory, std::size_t) noexcept { std::free(memory); }

namespace {

namespace mesh = mrender::mesh;
namespace scene = mrender::scene;
namespace geom = mlibs::geom;
namespace math = mlibs::math;

}  // namespace

static UTest cases{"mrender.mesh warm frame", [] {
    "shapes near and far cut again for the view they were cut for allocate nothing"_test = [] {
        scene::Scene world;
        std::vector<mesh::Standing> standing;
        const auto put = [&](geom::Form form, math::Vec3d at, double size = 1) {
            const scene::Id id = standing.size() + 1;
            const auto shape = geom::shape_of(form);
            expect(world.add({.id = id, .bounds = shape->bounds()}).has_value());
            standing.push_back({.id = id, .shape = shape, .at = at, .size = {size, size, size}});
        };
        // Near: each is cut for where the eye is. Far: many of one kind are cut alike.
        put(geom::Form::sphere, {0, 0, 0}), put(geom::Form::box, {1.5, 0, 0}), put(geom::Form::cylinder, {-1.5, 0, 0}), put(geom::Form::sheet, {0, -0.5, 0}, 4);
        for (int index = 0; index < 40; ++index) put(geom::Form::sphere, {static_cast<double>(index % 8) * 3 - 12, 0, -60.0 - 3 * static_cast<double>(index / 8)});
        const scene::View view{.view = math::look_at({0.2f, 0.3f, 1.2f}, {0, 0, 0}, {0, 1, 0}), .projection = math::perspective_reversed(0.87f, 1.6f, 1e-3f)};
        mesh::Shapes shapes;
        shapes.cut(standing, world, view, 1080);
        world.settle();
        shapes.cut(standing, world, view, 1080);
        const std::uint64_t before = allocations.load();
        for (int frame = 0; frame < 4; ++frame) {
            world.settle();
            shapes.cut(standing, world, view, 1080);
        }
        const std::uint64_t took = allocations.load() - before;
        expect(eq(took, std::uint64_t{0}));
    };

    "a picture developed again with a bloom, a grade and a grain allocates nothing"_test = [] {
        constexpr int width = 96, height = 64;
        std::vector<math::Vec3> light(static_cast<std::size_t>(width * height), math::Vec3{0.2f, 0.2f, 0.2f});
        light[width * 32 + 48] = {8, 6, 4};
        const mesh::Develop how{.bloom = {.radius = 4, .strength = 0.5f}, .vignette = 0.3f, .grade = {.contrast = 1.1f}, .grain = 0.1f, .frame = 3, .tone = {.neutral = true}};
        mesh::Glow glow;
        std::vector<std::uint8_t> colour;
        glow.show(light, width, height, how, colour);
        glow.show(light, width, height, how, colour);
        const std::uint64_t before = allocations.load();
        for (int frame = 0; frame < 4; ++frame) glow.show(light, width, height, how, colour);
        const std::uint64_t took = allocations.load() - before;
        expect(eq(took, std::uint64_t{0}));
    };
}};
