// A warm frame of particles allocates nothing: what `draw` works in is kept by who draws (`particle::Room`). Every
// allocation is counted by replacing `operator new`.
import std;
import mrender.particle;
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

namespace particle = mrender::particle;
namespace mesh = mrender::mesh;
namespace scene = mrender::scene;
namespace math = mlibs::math;

}  // namespace

static UTest cases{"mrender.particle warm frame", [] {
    "particles that go, drawn again with what the frame before worked in, allocate nothing and are the same picture"_test = [] {
        constexpr int width = 200, height = 120;
        std::vector<particle::Particle> first(20000), middle(20000), last(20000);
        for (std::uint32_t index = 0; index < 20000; ++index) {
            const float along = static_cast<float>(index % 200) * 0.02f - 2, down = static_cast<float>(index / 200) * 0.02f - 1;
            middle[index] = {.at = {along, down, -3 - 0.001f * static_cast<float>(index % 7)}, .size = 0.05f, .colour = {0.4f, 0.3f, 0.2f, 0.5f}, .id = index};
            first[index] = middle[index], last[index] = middle[index];
            first[index].at.x -= 0.1f, last[index].at.x += 0.1f;
        }
        const std::array<particle::Batch, 2> batches{{{.particles = middle, .first = first, .last = last, .blend = particle::Blend::add, .id = 1},
                                                      {.particles = std::span(middle).first(500), .blend = particle::Blend::over, .id = 2}}};
        const scene::View view{.view = math::look_at({0, 0, 0}, {0, 0, -1}, {0, 1, 0}), .projection = math::perspective(1.0f, static_cast<float>(width) / height, 0.1f, 100.0f)};
        const particle::Moment moment{.at = 0.6f, .before = 0.4f};
        mesh::Targets frame;
        frame.resize(width, height);
        std::ranges::fill(frame.depth, 1.0f);
        particle::Room room;
        const auto drawn = [&] {
            std::ranges::fill(frame.light, math::Vec3{0, 0, 0});
            return particle::draw(batches, view, frame, moment, room);
        };
        drawn(), drawn();
        const std::uint64_t before = allocations.load();
        particle::Drawn kept;
        for (int again = 0; again < 4; ++again) kept = drawn();
        const std::uint64_t took = allocations.load() - before;
        expect(eq(took, std::uint64_t{0}));
        // As it is without what was kept.
        const std::vector<math::Vec3> with = frame.light;
        std::ranges::fill(frame.light, math::Vec3{0, 0, 0});
        const particle::Drawn fresh = particle::draw(batches, view, frame, moment);
        expect(with == frame.light && kept.pixels == fresh.pixels && kept.outside == fresh.outside && kept.pixels > 0u);
    };
}};
