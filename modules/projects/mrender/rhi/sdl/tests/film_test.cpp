// The film's contract (mrender.film.cts) on SDL_GPU, on whatever device this machine has (lavapipe in Linux CI): the same
// instants exposed and developed as by the CPU reference (mrender.film). With OMUI_REQUIRE_GPU=1 (CI) a missing device
// fails; otherwise it is said and the case passes vacuously.
import std;
import mlibs.geom;
import mlibs.math;
import mlibs.rhi;
import mlibs.cts;
import mlibs.trace;
import mrender.film;
import mrender.rhi.sdl;
import mrender.film.cts;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;

namespace {

namespace film = mrender::film;
namespace mesh = mrender::mesh;
namespace scene = mrender::scene;
namespace particle = mrender::particle;
namespace math = mlibs::math;
namespace geom = mlibs::geom;

// Pipelines made on the device (a span each) while `work` runs.
std::size_t pipelines_made(const std::function<void()>& work) {
    mlibs::trace::start();
    work();
    const mlibs::trace::Trace trace = mlibs::trace::stop();
    std::size_t made = 0;
    for (const mlibs::trace::Stat& one : trace.summary())
        if (one.name == "device.pipeline") made = one.count;
    return made;
}

// A shot of its own making — a floor under a ball, lit, its shadows and reflections by rays, a spark, a line over all —
// drawn on a film of its own on `device`.
mrender::raster::Surface shot(mlibs::rhi::Device& device) {
    constexpr int width = 96, height = 64;
    const std::vector<geom::ClusteredMesh> made{*geom::clustered(geom::sheet(20, 20, 1, 1)), *geom::clustered(geom::sphere(0.5f, 16, 8))};
    const std::array<const geom::ClusteredMesh*, 2> meshes{&made[0], &made[1]};
    const std::vector<mesh::Material> materials{{.base = {0.7f, 0.7f, 0.7f}, .roughness = 0.2f}, {.base = {0.8f, 0.2f, 0.1f}}};
    scene::Scene world;
    (void)world.add({.id = 1, .mesh = 0, .material = 0, .bounds = geom::bounds(made[0].mesh)});
    (void)world.add({.id = 2, .mesh = 1, .material = 1, .world = math::translation({0, 1, 0}), .bounds = geom::bounds(made[1].mesh)});
    (void)world.add(scene::Light{.id = 1, .colour = {1, 1, 1}, .intensity = 1, .toward = {0, -1, 0}});
    const scene::View view{.view = math::look_at({0, 2, 6}, {0, 0.5f, 0}, {0, 1, 0}), .projection = math::perspective(0.8f, static_cast<float>(width) / height, 0.1f, 100.0f)};
    const std::array<particle::Particle, 1> spark{particle::Particle{.at = {1, 1, 1}, .size = 0.2f, .colour = {4, 4, 4, 1}}};
    const std::array<particle::Batch, 1> sparks{{{.particles = spark, .soft = 0}}};
    mrender::DisplayList line;
    line.fill_rect({10, 50, 70, 2}, mrender::Color{1, 0.6f, 0.3f, 1});
    const std::array<film::Plane, 1> planes{{{.list = &line}}};
    auto drawn = film::Film::on(device);
    expect(fatal(drawn.has_value())) << (drawn ? "" : drawn.error());
    mrender::raster::Surface picture;
    expect(drawn->begin(width, height).has_value());
    const auto exposed = drawn->expose({.options = {.shadows = true, .reflection_rays = 1}, .world = {.scene = &world, .view = view, .meshes = meshes, .materials = materials}, .points = sparks, .planes = planes});
    expect(exposed.has_value()) << (exposed ? "" : exposed.error());
    expect(drawn->develop({.bloom = {.radius = 4, .strength = 0.5f}}).has_value());
    expect(drawn->copy(picture).has_value());
    return picture;
}

}  // namespace

UTest cases{"film.sdl", [] {
    "the film's suite passes on this device, every case"_test = [] {
        mrender::rhi::sdl::Options options;
        options.formats = mrender::film::cts::shader_formats();
        options = environment_options(std::move(options));  // OMUI_VULKAN_LIBRARY, OMUI_GPU_VIDEO_DRIVER
        auto device = mrender::rhi::sdl::create(options);
        if (!device) {
            if (mrender::rhi::sdl::device_required()) expect(false) << std::format("OMUI_REQUIRE_GPU=1 and no device: {}", device.error().message);
            else std::println("no GPU device here ({}); set OMUI_REQUIRE_GPU=1 to make that a failure", device.error().message);
            return;
        }
        expect(eq(mrender::film::cts::cases().size(), std::size_t{12}));
        mrender::film::cts::declare(**device, {.subject = (*device)->caps().device});
    };
    "a second shot of the same shaders and state makes no pipeline on the device, the first one gone: the same picture"_test = [] {
        mrender::rhi::sdl::Options options;
        options.formats = mrender::film::Film::shader_formats();
        options = environment_options(std::move(options));
        auto device = mrender::rhi::sdl::create(options);
        if (!device) {
            if (mrender::rhi::sdl::device_required()) expect(false) << std::format("OMUI_REQUIRE_GPU=1 and no device: {}", device.error().message);
            else std::println("no GPU device here ({}); set OMUI_REQUIRE_GPU=1 to make that a failure", device.error().message);
            return;
        }
        mrender::raster::Surface first, second, third;
        const std::size_t before = (*device)->live();
        const std::size_t cold = pipelines_made([&] { first = shot(**device); });
        expect(eq((*device)->live(), before)) << "the film let go of all it made";
        const std::size_t again = pipelines_made([&] { second = shot(**device); });
        // Two films side by side make none either.
        const std::size_t beside = pipelines_made([&] {
            auto one = film::Film::on(**device);
            expect(one.has_value());
            third = shot(**device);
        });
        std::println("pipelines made: {} for the first shot, {} for the second, {} beside a film held", cold, again, beside);
        expect(cold > 10u) << cold;
        expect(eq(again, std::size_t{0}));
        expect(eq(beside, std::size_t{0}));
        expect(second.hash() == first.hash() && third.hash() == first.hash());
        expect(eq((*device)->live(), before));
    };
}};
