// What a frame of a morphed mesh costs on this machine's device, the two ways it is moved: by the CPU, split into
// its morph, the corners built from it (`mrender.mesh.gpu`'s `bend`), their upload, and the frame's draw; and by the
// device itself (`pose`), split into what is recorded and the frame it runs in. Khronos' MorphStressTest and a sheet
// of 100,000 vertices with 8 targets, every weight changing every frame, five runs of each. Measured on a GPU
// only (a software rasteriser's times are not performance), and meant for a release build:
//
//     mlibs-devtools gpu --real -- mcpp test --profile release -p mrender.rhi.sdl morph_cost_test
//
// The parts are mtest's metrics of each run (`morph.<mesh>.<way>.run<n>.<part>`, with `.p99`). Nothing is bounded
// here: the case fails where a frame cannot be drawn, not where it is slow. What else the machine does while it
// runs is in its numbers: state how busy it was with them.
import std;
import mlibs.rhi;
import mlibs.math;
import mlibs.geom;
import mrender.rhi.sdl;
import mrender.mesh.gpu;
import mrender.asset;
import mlibs.testing;
import mcpplibs.mtest;
import mcpplibs.mtest.bench;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;

namespace {
namespace asset = mrender::asset;
namespace mesh = mrender::mesh;
namespace scene = mrender::scene;
namespace geom = mlibs::geom;
namespace math = mlibs::math;
namespace rhi = mlibs::rhi;

constexpr std::uint32_t width = 1920, height = 1080;

// What is morphed each frame: the meshes as a device loads them, which of them move, and from what.
struct Morphed {
    std::vector<geom::ClusteredMesh> meshes;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> moving;  // the mesh drawn, the mesh with the targets
    scene::Scene world;
    scene::View view;
    std::vector<mesh::Material> materials;
    std::vector<mesh::Texture> textures;
};

Morphed stress() {
    const std::filesystem::path file = std::filesystem::path(std::source_location::current().file_name()).parent_path() / "../../../asset/tests/data/MorphStressTest.glb";
    auto model = asset::gltf_file(file);
    Morphed out;
    if (!model) {
        expect(false) << model.error();
        return out;
    }
    expect(asset::place(*model, out.world).has_value());
    for (const asset::Morphing& morphing : model->morphed) out.moving.emplace_back(model->instances[morphing.instance].mesh, morphing.rest);
    const geom::Box3 box = model->bounds();
    out.view = asset::view_of({.theta = 0.4f, .phi = 1.0f, .radius = 1.2f * math::length(box.high - box.low), .target = (box.low + box.high) * 0.5f}, box, 16.0f / 9.0f);
    out.meshes = std::move(model->meshes), out.materials = std::move(model->materials), out.textures = std::move(model->textures);
    return out;
}

// A sheet of 400 × 250 = 100,000 vertices with 8 targets, each a wave across it with the normals it turns.
Morphed sheet() {
    constexpr std::uint32_t across = 399, along = 249, targets = 8;
    geom::Mesh flat = geom::sheet(8, 5, across, along);
    for (std::uint32_t target = 0; target < targets; ++target) {
        geom::MorphTarget wave;
        const float often = 1.0f + static_cast<float>(target) * 0.5f;
        for (const math::Vec3& at : flat.positions) {
            const float angle = at.x * often + at.z * 0.7f * often;
            wave.positions.push_back({0, 0.08f * std::sin(angle), 0});
            wave.normals.push_back({-0.08f * often * std::cos(angle), 0, -0.056f * often * std::cos(angle)});
        }
        flat.targets.push_back(std::move(wave));
    }
    Morphed out;
    auto rest = geom::clustered(std::move(flat));
    if (!rest) {
        expect(false) << rest.error();
        return out;
    }
    geom::ClusteredMesh drawn = *rest;
    drawn.mesh.targets.clear();
    out.meshes = {std::move(drawn), std::move(*rest)};
    out.moving = {{0, 1}};
    out.materials = {{{0.6f, 0.62f, 0.65f}, {}, 0.45f, 0}};
    expect(out.world.add({.id = 1, .mesh = 0, .material = 0, .bounds = {{-4, -1, -2.5f}, {4, 1, 2.5f}}}).has_value());
    out.view = {.view = math::look_at({0, 4.5f, 6}, {0, 0, 0}, {0, 1, 0}), .projection = math::perspective(0.8f, 16.0f / 9.0f, 0.5f, 100.0f)};
    return out;
}

// `posed`: the device moves what it loaded with its targets; else the CPU does, and each frame is given whole.
void measure(rhi::Device& device, std::string_view name, Morphed& what, bool posed) {
    if (what.moving.empty()) return;
    auto pass = mesh::gpu::Pass::make(device);
    std::vector<const geom::ClusteredMesh*> meshes;
    for (const geom::ClusteredMesh& one : what.meshes) meshes.push_back(&one);
    if (posed)
        for (const auto& [drawn, rest] : what.moving) meshes[drawn] = &what.meshes[rest];
    const std::string_view way = posed ? "device" : "cpu";
    std::vector<const mesh::Texture*> textures;
    for (const mesh::Texture& one : what.textures) textures.push_back(&one);
    if (!expect(pass.has_value() && pass->load(meshes).has_value() && pass->load_textures(textures).has_value())) return;
    const auto colour = device.create(rhi::TextureDesc{rhi::Format::rgba8_unorm, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "morph.colour"});
    const auto depth = device.create(rhi::TextureDesc{rhi::Format::d32_float, width, height, rhi::TextureUsage::depth_target, "morph.depth"});
    if (!expect(colour.has_value() && depth.has_value())) return;
    scene::Extracted seen;
    scene::extract(what.world, what.view, seen);
    std::size_t vertices = 0, corners = 0;
    for (const auto& [drawn, rest] : what.moving) vertices += what.meshes[rest].mesh.positions.size(), corners += what.meshes[rest].mesh.indices.size();
    std::println("{}, moved by the {}: {} vertices, {} indices, {} targets, {} × {}", name, way, vertices, corners, what.meshes[what.moving.front().second].mesh.targets.size(), width, height);
    std::vector<math::Vec3> room;
    std::vector<float> weights(what.meshes[what.moving.front().second].mesh.targets.size());
    std::size_t frame = 0;
    // The frame's two lists, kept and recorded again as a program keeps its own: what they copy lands in memory
    // already there.
    rhi::CommandList moved, list;
    for (int run = 1; run <= 5; ++run) {
        bench::laps laps{std::format("morph.{}.{}.run{}", name, way, run), {.least = 120, .most = 120, .warmup = 3}};
        bool drawn_all = true;
        while (laps.next()) {
            ++frame;
            for (std::size_t target = 0; target < weights.size(); ++target) weights[target] = 0.5f + 0.5f * std::sin(static_cast<float>(frame) * 0.1f + static_cast<float>(target));
            moved.clear(), list.clear();
            if (posed) {
                const auto timed = laps.time("record");
                for (const auto& [drawn, rest] : what.moving) drawn_all = pass->pose(list, drawn, weights).has_value() && drawn_all;
            } else {
                {
                    const auto timed = laps.time("morph");
                    for (const auto& [drawn, rest] : what.moving) mesh::morph(what.meshes[rest], weights, what.meshes[drawn], room);
                }
                {
                    const auto timed = laps.time("corners");
                    for (const auto& [drawn, rest] : what.moving) drawn_all = pass->bend(moved, drawn, what.meshes[drawn]).has_value() && drawn_all;
                }
                const auto timed = laps.time("upload");
                const auto submitted = device.submit(moved);
                drawn_all = submitted.has_value() && device.wait(*submitted).has_value() && drawn_all;
            }
            {
                const auto timed = laps.time("draw");
                pass->record(list, what.world, seen, what.view, what.materials, *colour, *depth, width, height, {.shadows = false});
                const auto submitted = device.submit(list);
                drawn_all = submitted.has_value() && device.wait(*submitted).has_value() && drawn_all;
            }
        }
        expect(drawn_all) << name << ": every frame drawn";
        expect(eq(pass->last().missing, 0u) && pass->last().draws > 0);
        const auto result = laps.result();
        std::print("{} ({}) run {}: a frame p50 {:.3f} ms, p99 {:.3f} ms;", name, way, run, result.p50 * 1e3, result.p99 * 1e3);
        for (const auto& part : result.parts) std::print(" {} {:.3f}", part.name, part.p50 * 1e3);
        std::println("");
    }
    static_cast<void>(device.wait_idle());
    device.destroy(*colour), device.destroy(*depth);
}
}  // namespace

UTest cases{"mesh.gpu.morph.cost", [] {
    "a frame of a morphed mesh: morph, corners, upload and draw, timed on a GPU"_test = [] {
        mrender::rhi::sdl::Options options;
        options.formats = mesh::gpu::Pass::shader_formats();
        options = environment_options(std::move(options));
        auto device = mrender::rhi::sdl::create(options);
        if (!device) {
            if (mrender::rhi::sdl::device_required()) expect(false) << std::format("OMUI_REQUIRE_GPU=1 and no device: {}", device.error().message);
            else std::println("no GPU device here ({}); set OMUI_REQUIRE_GPU=1 to make that a failure", device.error().message);
            return;
        }
        if ((*device)->caps().software) {
            std::println("{} rasterises in software: its times are not performance, nothing is measured", (*device)->caps().device);
            return;
        }
        std::println("on {}", (*device)->caps().device);
        Morphed one = stress();
        const scene::Light sun{.id = 1, .kind = scene::LightKind::sun, .intensity = 1.2f, .toward = {-0.4f, -1, -0.5f}};
        expect(one.world.add(sun).has_value());
        for (const bool posed : {false, true}) measure(**device, "MorphStressTest", one, posed);
        Morphed other = sheet();
        expect(other.world.add(sun).has_value());
        for (const bool posed : {false, true}) measure(**device, "sheet-100k-8", other, posed);
    };
}};
