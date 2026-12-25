module mrender.mesh.gpu.cts;

import std;
import mlibs.rhi;
import mlibs.cts;
import mlibs.math;
import mlibs.geom;
import mlibs.image;
import mrender.mesh.gpu;
import mrender.asset;
import mlibs.image.ktx2;
import mrender.graph;

namespace mrender::mesh::gpu::cts {

namespace mesh = mrender::mesh;
namespace scene = mrender::scene;
namespace math = mlibs::math;
namespace geom = mlibs::geom;
namespace rhi = mlibs::rhi;

namespace {

// The case that is running, and where its pictures are kept.
thread_local mlibs::cts::Check*            current = nullptr;
// KTX-Software's test picture r8g8b8a8_srgb_mip_blze.ktx2 (tests/resources/ktx2; Apache-2.0, The Khronos Group):
// in the program itself, so that the case runs where there are no files to read (a page).
constexpr std::uint8_t mip_file[] = {
#embed "../tests/data/r8g8b8a8_srgb_mip_blze.ktx2"
};
// Khronos' morph samples (glTF-Sample-Assets), as mrender.asset's tests keep them: in the program for the same
// reason.
constexpr std::uint8_t morph_cube_file[] = {
#embed "../../../../asset/tests/data/AnimatedMorphCube.glb"
};
constexpr std::uint8_t morph_primitives_file[] = {
#embed "../../../../asset/tests/data/MorphPrimitivesTest.glb"
};
constexpr std::uint8_t morph_stress_file[] = {
#embed "../../../../asset/tests/data/MorphStressTest.glb"
};
thread_local const std::filesystem::path* scratch = nullptr;
// How finely the device keeps a corner (rhi::Caps::subpixel_bits): the reference rasterizes as it does (red 107).
thread_local std::uint32_t device_subpixel_bits = 8;
mesh::Options as_device(mesh::Options options) {
    options.subpixel_bits = device_subpixel_bits;
    return options;
}

// `expect(found) << "why"`: a check of the running case's, said as it is made (mlibs.cts's Said).
mlibs::cts::Said expect(bool held, std::source_location at = std::source_location::current()) {
    return {current, held, at};
}
template <class One, class Other>
bool eq(const One& one, const Other& other) { return one == other; }
template <class One, class Other>
bool lt(const One& one, const Other& other) { return one < other; }
template <class One, class Other>
bool gt(const One& one, const Other& other) { return one > other; }
template <class One, class Other>
bool ge(const One& one, const Other& other) { return one >= other; }

constexpr std::uint32_t width = 480, height = 270;

// A yard: a floor, a red box turned a little, a blue ball, a yellow post, a lamp that glows; a sun, the lamp's
// light, and a spot from above.
struct Yard {
    std::vector<geom::ClusteredMesh> made;
    std::vector<const geom::ClusteredMesh*> meshes;
    std::vector<mesh::Material> materials{{{0.8f, 0.2f, 0.15f}, {}}, {{0.5f, 0.5f, 0.5f}, {}}, {{0.15f, 0.4f, 0.8f}, {}}, {{0.9f, 0.75f, 0.2f}, {}}, {{0.1f, 0.1f, 0.1f}, {0.9f, 0.5f, 0.1f}}};
    scene::Scene world;
    std::vector<geom::Bvh> grown;
    std::vector<const geom::Bvh*> trees;
    // `sun_only`: no lamp and no spot — the light whose shadows the device has.
    explicit Yard(bool sun_only = false, bool polished = false) {
        if (polished) materials[2] = {{0.15f, 0.4f, 0.8f}, {}, 0.25f, 0}, materials[3] = {{1.0f, 0.77f, 0.34f}, {}, 0.3f, 1};
        made.push_back(*geom::clustered(geom::box({1, 1, 1})));
        made.push_back(*geom::clustered(geom::sheet(200, 200, 4, 4)));
        made.push_back(*geom::clustered(geom::sphere(1, 32, 64), 32));
        made.push_back(*geom::clustered(geom::cylinder(0.7f, 2, 48), 32));
        for (const geom::ClusteredMesh& one : made) meshes.push_back(&one), grown.push_back(geom::bvh_of(one.mesh));
        for (const geom::Bvh& tree : grown) trees.push_back(&tree);
        const auto put = [&](scene::Id id, std::uint32_t which, std::uint32_t material, const math::Mat4& where) {
            if (!(expect(world.add({.id = id, .mesh = which, .material = material, .world = where, .bounds = geom::bounds(made[which].mesh)}).has_value()))) return;
        };
        put(1, 1, 1, math::translation({0, -1, 0}));
        put(10, 0, 0, math::Transform{{-2.2f, 0, 0}, math::Quat::about({0, 1, 0}, 0.6f), {1, 1, 1}}.matrix());
        put(11, 2, 2, math::translation({0.4f, 0, 0.8f}));
        put(12, 3, 3, math::translation({2.6f, 0, -0.5f}));
        // The lamp's globe: the light is inside it, so it is not in its own light's way.
        expect(world.add({.id = 13, .mesh = 2, .material = 4, .world = math::Transform{{1.2f, 1.6f, -1.5f}, {}, {0.25f, 0.25f, 0.25f}}.matrix(), .bounds = geom::bounds(made[2].mesh), .casts = false}).has_value());
        expect(world.add(scene::Light{.id = 1, .kind = scene::LightKind::sun, .colour = {1, 0.96f, 0.9f}, .intensity = 0.9f, .toward = {-0.4f, -1, -0.5f}}).has_value());
        if (sun_only) return;
        expect(world.add(scene::Light{.id = 2, .kind = scene::LightKind::point, .colour = {1, 0.6f, 0.2f}, .intensity = 2.5f, .at = {1.2f, 1.6f, -1.5f}, .range = 6}).has_value());
        expect(world.add(scene::Light{.id = 3, .kind = scene::LightKind::spot, .colour = {0.4f, 0.7f, 1}, .intensity = 3, .at = {-2.2f, 4, 1}, .toward = {0, -1, -0.2f}, .range = 9, .cone = 0.5f}).has_value());
    }
    // The harbour of mrender.mesh's own test: a wet quay at night, containers, bollards, three lamps on posts and a
    // spot, a faint moon.
    struct AtNight {};
    explicit Yard(AtNight) {
        materials = {{{0.8f, 0.2f, 0.15f}, {}}, {{0.5f, 0.5f, 0.5f}, {}}, {{0.15f, 0.4f, 0.8f}, {}}, {{0.15f, 0.4f, 0.8f}, {}, 0.25f, 0}, {{0.05f, 0.055f, 0.065f}, {}, 0.28f, 0},
                     {{0.1f, 0.1f, 0.1f}, {9.0f, 5.0f, 1.6f}}, {{0.1f, 0.1f, 0.1f}, {3.0f, 5.0f, 8.0f}}, {{0.25f, 0.25f, 0.27f}, {}, 0.45f, 1}};
        made.push_back(*geom::clustered(geom::box({1, 1, 1})));
        made.push_back(*geom::clustered(geom::sheet(200, 200, 4, 4)));
        made.push_back(*geom::clustered(geom::sphere(1, 32, 64), 32));
        made.push_back(*geom::clustered(geom::cylinder(0.7f, 2, 48), 32));
        for (const geom::ClusteredMesh& one : made) meshes.push_back(&one), grown.push_back(geom::bvh_of(one.mesh));
        for (const geom::Bvh& tree : grown) trees.push_back(&tree);
        const auto put = [&](scene::Id id, std::uint32_t which, std::uint32_t material, const math::Mat4& where, bool casts = true) {
            if (!(expect(world.add({.id = id, .mesh = which, .material = material, .world = where, .bounds = geom::bounds(made[which].mesh), .casts = casts}).has_value()))) return;
        };
        const auto scaled = [](math::Vec3 at, math::Vec3 size, float turned = 0) { return math::Transform{at, math::Quat::about({0, 1, 0}, turned), size}.matrix(); };
        put(1, 1, 4, math::translation({0, -1, 0}));
        put(10, 0, 0, scaled({-3.6f, -0.2f, -2.2f}, {1.7f, 0.8f, 0.8f}, 0.25f));
        put(11, 0, 2, scaled({-3.4f, 1.4f, -2.3f}, {1.7f, 0.8f, 0.8f}, 0.1f));
        put(12, 0, 1, scaled({4.2f, -0.2f, -4.0f}, {1.7f, 0.8f, 0.8f}, -0.5f));
        put(13, 2, 3, scaled({1.0f, -0.55f, 1.6f}, {0.45f, 0.45f, 0.45f}));
        std::uint32_t next = 20, light = 1;
        for (const float x : {-4.5f, -1.5f, 1.5f, 4.5f}) put(next++, 3, 7, scaled({x, -0.72f, 3.2f}, {0.32f, 0.28f, 0.32f}));
        struct Lamp {
            math::Vec3 foot;
            bool warm;
        };
        for (const Lamp lamp : {Lamp{{-1.4f, -1, -0.8f}, true}, Lamp{{2.4f, -1, 0.6f}, false}, Lamp{{0.6f, -1, -6.5f}, true}}) {
            const math::Vec3 top = lamp.foot + math::Vec3{0, 4.15f, 0};
            put(next++, 3, 7, scaled(lamp.foot + math::Vec3{0, 2, 0}, {0.1f, 2, 0.1f}));
            put(next++, 2, lamp.warm ? 5 : 6, scaled(top, {0.2f, 0.2f, 0.2f}), false);
            expect(world.add(scene::Light{.id = light++, .kind = scene::LightKind::point, .colour = lamp.warm ? math::Vec3{1, 0.62f, 0.25f} : math::Vec3{0.55f, 0.75f, 1}, .intensity = 3.2f, .at = top, .range = 10}).has_value());
        }
        expect(world.add(scene::Light{.id = light++, .kind = scene::LightKind::spot, .colour = {1, 0.97f, 0.9f}, .intensity = 5, .at = {5.5f, 6, -1}, .toward = math::normalized(math::Vec3{-0.45f, -1, -0.15f}), .range = 14, .cone = 0.3f}).has_value());
        expect(world.add(scene::Light{.id = light++, .kind = scene::LightKind::sun, .colour = {0.6f, 0.7f, 1}, .intensity = 0.05f, .toward = {0.3f, -1, 0.4f}}).has_value());
        eye = {-0.6f, 2.3f, 10.5f}, target = {0.2f, 0.2f, 0};
    }
    math::Vec3 eye{0.5f, 2.2f, 7.5f}, target{0.2f, 0, 0};
    float       size = 1;  // how many times as large as it is made (`enlarge`)
    [[nodiscard]] scene::View view() const { return {.view = math::look_at(eye, target, {0, 1, 0}), .projection = math::perspective(1.0f, 16.0f / 9.0f, 0.5f * size, 100.0f * size)}; }
    // Every thing where it is, and the eye, `times` as far from the middle of the world and as large.
    void enlarge(float times) {
        size = times, eye = eye * times, target = target * times;
        const std::vector<scene::Instance> stood(world.instances().begin(), world.instances().end());
        for (const scene::Instance& one : stood) expect(world.move(one.id, math::scaling({times, times, times}) * one.world).has_value());
    }
};

// A small ball with two targets: the first draws it up tall, the second swells its upper half toward +x; each
// moves the normals as it turns the surface.
geom::ClusteredMesh morphable_ball() {
    constexpr float radius = 0.6f, stretch = 0.6f, swell = 0.9f;
    geom::Mesh ball = geom::sphere(radius, 24, 48);
    geom::MorphTarget tall, swollen;
    for (std::size_t corner = 0; corner < ball.positions.size(); ++corner) {
        const math::Vec3 at = ball.positions[corner], normal = ball.normals[corner];
        const float upper = std::max(normal.y, 0.0f);
        tall.positions.push_back({0, at.y * stretch, 0});
        tall.normals.push_back({0, normal.y * (1 / (1 + stretch) - 1), 0});
        swollen.positions.push_back({swell * upper * upper, 0, 0});
        swollen.normals.push_back({0, -2 * swell * upper / radius * normal.x, 0});
    }
    ball.targets = {std::move(tall), std::move(swollen)};
    return *geom::clustered(std::move(ball), 32);
}

// How far the device's picture is from the reference's, over the pixels something was drawn at.
struct Apart {
    std::size_t compared = 0, off = 0;  // pixels; of them, a channel further than `near` apart
    double      mean = 0;               // of the channels' differences
    int         worst = 0;
};
Apart apart(const mesh::Targets& reference, std::span<const std::byte> device, bool drawn_only, int near) {
    Apart all;
    double sum = 0;
    for (std::size_t pixel = 0; pixel < reference.ids.size(); ++pixel) {
        if (drawn_only && reference.ids[pixel].draw == mesh::none) continue;
        ++all.compared;
        int most = 0;
        for (std::size_t channel = 0; channel < 3; ++channel) {
            const int difference = std::abs(static_cast<int>(reference.colour[pixel * 4 + channel]) - std::to_integer<int>(device[pixel * 4 + channel]));
            most = std::max(most, difference), sum += difference;
        }
        all.off += most > near, all.worst = std::max(all.worst, most);
    }
    all.mean = all.compared ? sum / (static_cast<double>(all.compared) * 3) : 0;
    return all;
}
// Two drawings by devices, every pixel.
Apart apart(std::span<const std::byte> first, std::span<const std::byte> second, int near) {
    Apart all;
    double sum = 0;
    const std::size_t count = std::min(first.size(), second.size()) / 4;
    for (std::size_t pixel = 0; pixel < count; ++pixel) {
        ++all.compared;
        int most = 0;
        for (std::size_t channel = 0; channel < 3; ++channel) {
            const int difference = std::abs(std::to_integer<int>(first[pixel * 4 + channel]) - std::to_integer<int>(second[pixel * 4 + channel]));
            most = std::max(most, difference), sum += difference;
        }
        all.off += most > near, all.worst = std::max(all.worst, most);
    }
    all.mean = all.compared ? sum / (static_cast<double>(all.compared) * 3) : 0;
    return all;
}
// What the reference says of a picture whose corners a device keeps to its own step (`subpixel_bits`): the least and the
// most of each pixel's channels in it and in the four with every corner a step aside. Which thing has a look at an
// outline, or where a box meets its floor, may turn on less than the step; what each thing is lit as does not.
struct Between {
    std::vector<std::byte> least, most;
};
void take_in(Between& all, std::span<const std::uint8_t> colour) {
    if (all.least.empty()) all.least.assign(colour.size(), std::byte{255}), all.most.assign(colour.size(), std::byte{0});
    for (std::size_t at = 0; at < colour.size(); ++at) all.least[at] = std::min(all.least[at], std::byte{colour[at]}), all.most[at] = std::max(all.most[at], std::byte{colour[at]});
}
// The pixels further than `near` levels outside it, the first `most` said a line each: what a run elsewhere leaves to work from.
std::size_t outside(const Between& all, std::span<const std::byte> device, int near, std::size_t most = 40) {
    std::size_t count = 0;
    for (std::size_t pixel = 0; pixel * 4 + 3 < device.size(); ++pixel) {
        int furthest = 0;
        const auto of = [&](std::span<const std::byte> from, std::size_t channel) { return std::to_integer<int>(from[pixel * 4 + channel]); };
        for (std::size_t channel = 0; channel < 3; ++channel) furthest = std::max({furthest, of(all.least, channel) - of(device, channel), of(device, channel) - of(all.most, channel)});
        if (furthest <= near) continue;
        if (count++ < most)
            std::println("    {} {}: {} {} {}, the reference {}-{} {}-{} {}-{}", pixel % width, pixel / width, of(device, 0), of(device, 1), of(device, 2), of(all.least, 0), of(all.most, 0), of(all.least, 1), of(all.most, 1),
                         of(all.least, 2), of(all.most, 2));
    }
    return count;
}
// Where the pixels further than `near` from the reference are, by the reference's own picture about each (its
// eight neighbours): beside another draw (or nothing), and at a step of its colour — an edge, of a thing or of a
// picture on it.
struct Where {
    std::size_t draws = 0, steps = 0;
};
Where where_apart(const mesh::Targets& reference, std::span<const std::byte> device, int near) {
    Where all;
    const auto at = [](std::uint32_t x, std::uint32_t y) { return static_cast<std::size_t>(y) * width + x; };
    for (std::uint32_t y = 0; y < height; ++y)
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::size_t pixel = at(x, y);
            bool apart = false, draw = false, step = false;
            for (std::size_t channel = 0; channel < 3; ++channel)
                apart |= std::abs(static_cast<int>(reference.colour[pixel * 4 + channel]) - std::to_integer<int>(device[pixel * 4 + channel])) > near;
            if (!apart) continue;
            for (std::uint32_t beside_y = y ? y - 1 : y; beside_y <= std::min(y + 1, height - 1); ++beside_y)
                for (std::uint32_t beside_x = x ? x - 1 : x; beside_x <= std::min(x + 1, width - 1); ++beside_x) {
                    const std::size_t beside = at(beside_x, beside_y);
                    draw |= reference.ids[beside].draw != reference.ids[pixel].draw;
                    for (std::size_t channel = 0; channel < 3; ++channel)
                        step |= std::abs(static_cast<int>(reference.colour[beside * 4 + channel]) - static_cast<int>(reference.colour[pixel * 4 + channel])) > 8;
                }
            all.draws += draw, all.steps += step;
        }
    return all;
}
// A picture kept where the runner said (nowhere: not kept), for a person to look at.
void keep(std::span<const std::byte> rgba, std::string_view name) {
    if (!scratch || scratch->empty()) return;
    std::error_code failed;
    std::filesystem::create_directories(*scratch, failed);
    const mlibs::image::View view{reinterpret_cast<const std::uint8_t*>(rgba.data()), static_cast<int>(width), static_cast<int>(height), static_cast<int>(width) * 4, mlibs::image::Alpha::straight};
    expect(mlibs::image::save_png(*scratch / std::format("{}.png", name), view).has_value());
}

struct Drawn {
    mesh::Targets            reference;
    std::vector<std::byte>   device;
    mesh::gpu::Stats         stats;
};
// The frame `list` begins, recorded by `pass` of the yard as `seen`, drawn into a target of the frame's size and
// read back.
std::optional<std::vector<std::byte>> finished(rhi::Device& device, mesh::gpu::Pass& pass, rhi::CommandList& list, const scene::Scene& world, const scene::Extracted& seen, const scene::View& view,
                                               std::span<const mesh::Material> materials, const mesh::Options& options) {
    const auto colour = device.create(rhi::TextureDesc{rhi::Format::rgba8_unorm, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mesh.colour"});
    const auto depth = device.create(rhi::TextureDesc{rhi::Format::d32_float, width, height, rhi::TextureUsage::depth_target, "mesh.depth"});
    if (!(expect(colour.has_value() && depth.has_value()) << (colour ? (depth ? "" : depth.error().message) : colour.error().message))) return std::nullopt;
    pass.record(list, world, seen, view, materials, *colour, *depth, width, height, options);
    const auto submitted = device.submit(list);
    if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return std::nullopt;
    expect(device.wait(*submitted).has_value());
    auto pixels = device.read(*colour, rhi::Region{0, 0, width, height});
    if (!(expect(pixels.has_value()) << (pixels ? "" : pixels.error().message))) return std::nullopt;
    static_cast<void>(device.wait_idle());
    device.destroy(*colour), device.destroy(*depth);
    return std::move(*pixels);
}
// `loaded`: what the device is given at first, where it is not the yard's meshes; `before`: recorded first on the
// frame's list.
std::optional<Drawn> both(rhi::Device& device, const Yard& yard, mesh::Options options, const mesh::Surroundings* about = nullptr, std::span<const geom::ClusteredMesh* const> loaded_first = {},
                          const std::function<void(rhi::CommandList&, mesh::gpu::Pass&)>& before = {}, std::span<const mesh::Texture* const> textures = {}) {
    Drawn out;
    scene::Extracted seen;
    scene::extract(yard.world, yard.view(), seen);
    options.shadows = false;
    out.reference.resize(static_cast<int>(width), static_cast<int>(height));
    mesh::Pass reference;
    reference.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, {}, textures}, out.reference, as_device(options));

    auto pass = mesh::gpu::Pass::make(device, false, false, options.samples);
    if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return std::nullopt;
    const auto loaded = pass->load(loaded_first.empty() ? std::span<const geom::ClusteredMesh* const>(yard.meshes) : loaded_first);
    if (!(expect(loaded.has_value()) << (loaded ? "" : loaded.error().message))) return std::nullopt;
    if (!textures.empty()) {
        const auto given = pass->load_textures(textures);
        if (!(expect(given.has_value()) << (given ? "" : given.error().message))) return std::nullopt;
    }
    if (about) {
        const auto wrapped = pass->load_surroundings(about);
        if (!(expect(wrapped.has_value()) << (wrapped ? "" : wrapped.error().message))) return std::nullopt;
    }
    rhi::CommandList list;
    if (before) before(list, *pass);
    auto pixels = finished(device, *pass, list, yard.world, seen, yard.view(), yard.materials, options);
    if (!pixels) return std::nullopt;
    out.stats = pass->last();
    out.device = std::move(*pixels);
    return out;
}

// The device's velocity (rgba16_float, `read`) against the reference's, over the pixels that moved half a pixel or
// more there.
struct Moved {
    std::size_t moved = 0, off = 0;  // pixels; of them, further than a quarter of a pixel from the reference
    double      mean = 0, longest = 0;  // of how far the device's is from the reference's; the reference's longest move
};
// A half float's value (no infinities or NaNs are written to the velocity).
float of_half(std::uint16_t half) {
    const std::uint32_t sign = (half & 0x8000u) << 16, exponent = (half >> 10) & 0x1fu, fraction = half & 0x3ffu;
    if (exponent == 0) return (sign ? -1.0f : 1.0f) * std::ldexp(static_cast<float>(fraction), -24);
    return std::bit_cast<float>(sign | ((exponent + 112) << 23) | (fraction << 13));
}
math::Vec2 moved_at(std::span<const std::byte> read, std::size_t pixel) {
    std::array<std::uint16_t, 2> halves{};
    std::memcpy(halves.data(), read.data() + pixel * 8, 4);
    return {of_half(halves[0]), of_half(halves[1])};
}
Moved moved_apart(const mesh::Targets& reference, std::span<const std::byte> read) {
    Moved all;
    double sum = 0;
    for (std::size_t pixel = 0; pixel < reference.velocity.size(); ++pixel) {
        const math::Vec2 truth = reference.velocity[pixel];
        if (math::length(math::Vec3{truth.x, truth.y, 0}) < 0.5f) continue;
        const math::Vec2 device = moved_at(read, pixel);
        const float apart_by = math::length(math::Vec3{device.x - truth.x, device.y - truth.y, 0});
        ++all.moved, sum += apart_by, all.off += apart_by > 0.25f;
        all.longest = std::max(all.longest, static_cast<double>(math::length(math::Vec3{truth.x, truth.y, 0})));
    }
    all.mean = all.moved ? sum / static_cast<double>(all.moved) : 0;
    return all;
}

// A picture of one colour, `bytes` as they are stored.
mesh::Texture plain_picture(std::array<std::uint8_t, 3> bytes, mesh::Coding coding) {
    std::vector<std::uint8_t> texels(16 * 4, 255);
    for (std::size_t texel = 0; texel < 16; ++texel)
        for (std::size_t channel = 0; channel < 3; ++channel) texels[texel * 4 + channel] = bytes[channel];
    return *mesh::Texture::made(texels, 4, 4, coding);
}

// What a case is given.
struct Rig {
    rhi::Device& device;
};
struct Listed {
    std::string               id;
    std::function<void(Rig&)> body;
    std::vector<std::string>  needs;  // of the device: `blocks` (it samples a kind of blocks)
};
using Cases = std::vector<Listed>;
void add(Cases& suite, std::string id, std::function<void(Rig&)> body, std::vector<std::string> needs = {}) { suite.push_back({std::move(id), std::move(body), std::move(needs)}); }

// How open the yard's places are (`mesh::gpu::Open`, rays as far as `reach`) against the reference's rays, a pixel's
// rays being its own on each side: blocks of 15 x 15 pixels, each block's mean green.
struct Opened {
    double darkened_reference = 0, darkened_device = 0, off_with = 0, off_without = 0, worst = 0;
    int    dark_blocks = 0, dark_both = 0;
};
std::optional<Opened> opened_against(Rig& rig, Yard& yard, std::span<const mesh::Texture* const> textures, float reach, std::string_view name) {
    rhi::Device* const device = &rig.device;
    expect(yard.world.remove_light(1).has_value());  // the sun: the light from everywhere alone is compared
    scene::Extracted seen;
    scene::extract(yard.world, yard.view(), seen);
    const mesh::Options plainly{.background = {0.5f, 0.6f, 0.7f}, .ambient = {0.5f, 0.6f, 0.7f}, .shadows = false};
    mesh::Options by_rays = plainly;
    by_rays.shadows = true, by_rays.occlusion_rays = 32, by_rays.occlusion_reach = reach;
    mesh::Targets plain, traced;
    plain.resize(static_cast<int>(width), static_cast<int>(height)), traced.resize(static_cast<int>(width), static_cast<int>(height));
    mesh::Pass on_cpu;
    on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, {}, textures}, plain, as_device(plainly));
    on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, yard.trees, textures}, traced, as_device(by_rays));
    expect(gt(on_cpu.last().occluded, std::uint64_t{10000}));

    auto pass = mesh::gpu::Pass::make(*device);
    auto open = mesh::gpu::Open::make(*device);
    if (!(expect(pass.has_value() && open.has_value()) << (pass ? (open ? "" : open.error().message) : pass.error().message))) return std::nullopt;
    if (!(expect(pass->load(yard.meshes).has_value()))) return std::nullopt;
    if (!textures.empty() && !(expect(pass->load_textures(textures).has_value()))) return std::nullopt;
    const auto target = [&](rhi::Format format, std::string_view label) {
        const auto made = device->create(rhi::TextureDesc{format, width, height, rhi::is_depth(format) ? rhi::TextureUsage::depth_target : rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, label});
        if (!(expect(made.has_value()) << (made ? "" : made.error().message))) return rhi::Texture{};
        return *made;
    };
    const rhi::Texture colour = target(rhi::Format::rgba8_unorm, "mesh.colour"), depth = target(rhi::Format::d32_float, "mesh.depth"), surface = target(rhi::Format::rgba16_float, "mesh.surface"),
                       opened = target(rhi::Format::r32_float, "mesh.open");
    const auto drawn = [&](bool with_open) {
        rhi::CommandList list;
        mesh::gpu::Shadows about{};
        if (with_open) {
            pass->record_surface(list, yard.world, seen, yard.view(), surface, depth, width, height, by_rays);
            open->record(list, yard.view(), surface, opened, width, height, by_rays);
            about.open = opened;
        }
        pass->record(list, yard.world, seen, yard.view(), yard.materials, colour, depth, width, height, plainly, &about);
        const auto submitted = device->submit(list);
        if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return std::vector<std::byte>{};
        expect(device->wait(*submitted).has_value());
        auto pixels = device->read(colour, rhi::Region{0, 0, width, height});
        if (!(expect(pixels.has_value()) << (pixels ? "" : pixels.error().message))) return std::vector<std::byte>{};
        return std::move(*pixels);
    };
    const std::vector<std::byte> without = drawn(false), with = drawn(true), again = drawn(true);
    keep(with, name);
    expect(with == again) << "the same picture each time";
    expect(lt(static_cast<double>(apart(plain, without, false, 6).off), 0.002 * static_cast<double>(plain.ids.size()))) << "with no picture of it every place is open: the pass as before";

    // A pixel's rays are its own on each side, so pixels are compared in blocks of 15 × 15: each block's mean
    // green, the reference's with rays against the device's, and against the device's with none.
    constexpr int block = 15;
    double off_with = 0, off_without = 0, darkened_reference = 0, darkened_device = 0, worst = 0;
    int blocks = 0, dark_blocks = 0, dark_both = 0;
    for (int top = 0; top + block <= static_cast<int>(height); top += block)
        for (int left = 0; left + block <= static_cast<int>(width); left += block) {
            double reference = 0, lit = 0, device_with = 0, device_without = 0;
            for (int y = top; y < top + block; ++y)
                for (int x = left; x < left + block; ++x) {
                    const std::size_t at = (static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x)) * 4 + 1;
                    reference += traced.colour[at], lit += plain.colour[at], device_with += std::to_integer<int>(with[at]), device_without += std::to_integer<int>(without[at]);
                }
            const double count = block * block;
            reference /= count, lit /= count, device_with /= count, device_without /= count;
            off_with += std::abs(device_with - reference), off_without += std::abs(device_without - reference), worst = std::max(worst, std::abs(device_with - reference));
            darkened_reference += lit - reference, darkened_device += device_without - device_with;
            const bool dark = lit - reference > 4, dark_on_device = device_without - device_with > 2;
            dark_blocks += dark, dark_both += dark && dark_on_device, ++blocks;
        }
    off_with /= blocks, off_without /= blocks, darkened_reference /= blocks, darkened_device /= blocks;
    std::println("{}, 32 rays to {}: the reference darkens a block by {:.2f} levels on the whole, the device by {:.2f}; a block is {:.2f} levels from the reference with it, {:.2f} without "
                 "(worst {:.1f}); of {} blocks the reference darkens by over 4 levels the device darkens {}",
                 name, reach, darkened_reference, darkened_device, off_with, off_without, worst, dark_blocks, dark_both);
    static_cast<void>(device->wait_idle());
    device->destroy(colour), device->destroy(depth), device->destroy(surface), device->destroy(opened);
    return Opened{darkened_reference, darkened_device, off_with, off_without, worst, dark_blocks, dark_both};
}

// The yard by rays: the reference's traced shadows and reflections, and the device's through the same trees
// (`Pass::cast`), with no maps.
std::optional<Drawn> traced_both(rhi::Device& device, const Yard& yard, const mesh::Options& options) {
    Drawn out;
    scene::Extracted seen;
    scene::extract(yard.world, yard.view(), seen);
    out.reference.resize(static_cast<int>(width), static_cast<int>(height));
    mesh::Pass reference;
    reference.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, yard.trees}, out.reference, as_device(options));
    auto pass = mesh::gpu::Pass::make(device, false, false, options.samples);
    if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return std::nullopt;
    const auto loaded = pass->load(yard.meshes);
    if (!(expect(loaded.has_value()) << (loaded ? "" : loaded.error().message))) return std::nullopt;
    for (std::uint32_t which = 0; which < yard.meshes.size(); ++which) {
        const auto cast = pass->cast(which, yard.grown[which], *yard.meshes[which]);
        if (!(expect(cast.has_value()) << (cast ? "" : cast.error().message))) return std::nullopt;
    }
    rhi::CommandList list;
    auto pixels = finished(device, *pass, list, yard.world, seen, yard.view(), yard.materials, options);
    if (!pixels) return std::nullopt;
    out.stats = pass->last();
    out.device = std::move(*pixels);
    return out;
}
// How far apart two pictures' light is where noise is compared: the means of blocks of 8 × 8, the furthest block and
// the blocks further than 2 levels.
struct Blocks8 {
    double      worst = 0;
    std::size_t off = 0, compared = 0;
    std::uint32_t left = 0, top = 0;  // where the worst is
};
Blocks8 blocks_apart(const mesh::Targets& reference, std::span<const std::byte> device) {
    Blocks8 all;
    for (std::uint32_t top = 0; top + 8 <= height; top += 8)
        for (std::uint32_t left = 0; left + 8 <= width; left += 8) {
            double one = 0, other = 0;
            for (std::uint32_t y = top; y < top + 8; ++y)
                for (std::uint32_t x = left; x < left + 8; ++x)
                    for (std::size_t channel = 0; channel < 3; ++channel) {
                        const std::size_t at = (static_cast<std::size_t>(y) * width + x) * 4 + channel;
                        one += reference.colour[at], other += std::to_integer<int>(device[at]);
                    }
            const double apart_by = std::abs(one - other) / 192;
            if (apart_by > all.worst) all.worst = apart_by, all.left = left, all.top = top;
            all.off += apart_by > 2, ++all.compared;
        }
    return all;
}

Cases suite_of() {
    Cases suite;
    // the yard on the device is the reference's yard: every draw drawn, and the picture within a few levels at all but the pixels of an edge
    add(suite, "mesh.yard", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        const Yard yard;
        const auto drawn = both(*device, yard, {});
        if (!drawn) return;
        keep(drawn->device, "yard");
        expect(eq(drawn->stats.draws, 5u) && eq(drawn->stats.missing, 0u) && eq(drawn->stats.lamps, 3u));
        const Apart all = apart(drawn->reference, drawn->device, false, 6);
        std::println("the yard, {} × {}, on {}: {} of {} pixels further than 6 levels from the reference ({:.2f}%), mean difference {:.3f} levels, worst {}", width, height,
                     device->caps().device, all.off, all.compared, 100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst);
        // Measured on lavapipe: 5 pixels, mean 0.008. The bound is a thousandth of the picture, and a tenth of a level.
        expect(lt(static_cast<double>(all.off), 0.001 * static_cast<double>(all.compared))) << "edges: a device samples a pixel at its middle by its own rule";
        expect(lt(all.mean, 0.1));
        // Clusters outside the view or wholly facing away are left out, as the reference leaves them out — and no
        // pixel changes: the same bytes as every cluster drawn.
        const auto whole = both(*device, yard, {.cull_clusters = false});
        if (!whole) return;
        std::size_t differing = 0;
        for (std::size_t at = 0; at < drawn->device.size() && at < whole->device.size(); ++at) differing += drawn->device[at] != whole->device[at];
        const auto& kept = drawn->stats;
        std::println("    clusters: {} looked at, {} outside the view, {} facing away; {} triangles in {} runs, where every cluster is {} triangles in {}; {} bytes differ", kept.clusters,
                     kept.clusters_outside, kept.clusters_away, kept.triangles, kept.runs, whole->stats.triangles, whole->stats.runs, differing);
        expect(eq(differing, std::size_t{0}) && eq(drawn->device.size(), whole->device.size()));
        expect(eq(kept.clusters, whole->stats.clusters) && eq(whole->stats.clusters_outside + whole->stats.clusters_away, 0u) && eq(whole->stats.runs, whole->stats.draws));
        expect(gt(kept.clusters_away, 0u) && lt(kept.triangles, whole->stats.triangles)) << "the far sides of the ball and the post face away (nothing of the yard is outside this view)";
    });

    // each pixel looked at in four places: the device's mean is the reference's, and what it changes are the edges
    add(suite, "mesh.looks", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        if (device->caps().max_samples < 4) {
            std::println("the device looks at a pixel once: nothing to compare");
            return;
        }
        const Yard yard;
        const auto once = both(*device, yard, {}), four = both(*device, yard, {.samples = 4});
        if (!once || !four) return;
        keep(four->device, "looks");
        const Apart all = apart(four->reference, four->device, false, 6);
        // Where the two pictures of the device differ, and where the one with four looks is between what is on either side.
        std::size_t changed = 0;
        for (std::size_t at = 0; at + 3 < four->device.size() && at + 3 < once->device.size(); at += 4) {
            int most = 0;
            for (std::size_t channel = 0; channel < 3; ++channel) most = std::max(most, std::abs(std::to_integer<int>(four->device[at + channel]) - std::to_integer<int>(once->device[at + channel])));
            changed += most > 6;
        }
        std::println("four looks a pixel, {} x {}: {} of {} pixels further than 6 levels from the reference ({:.2f}%), mean {:.3f}, worst {}; {} pixels other than with one look", width, height, all.off,
                     all.compared, 100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst, changed);
        expect(lt(static_cast<double>(all.off), 0.005 * static_cast<double>(all.compared)));
        expect(lt(all.mean, 0.1));
        expect(gt(changed, std::size_t{500}) && lt(static_cast<double>(changed), 0.2 * static_cast<double>(all.compared))) << "its edges, and little else";
    });

    // a mesh a skin bends, given to the device each frame: the post leaning, drawn as the reference draws the same bent post — and not the post at rest; bent further, its velocity the reference's
    add(suite, "mesh.bent", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        Yard yard;
        // The post (2 high about its middle): its lower half on the first joint, its upper turning to the second.
        geom::ClusteredMesh rest = yard.made[3];
        for (const math::Vec3& at : rest.mesh.positions) {
            const float upper = std::clamp(at.y + 0.5f, 0.0f, 1.0f);
            rest.mesh.joints.push_back({0, 1, 0, 0}), rest.mesh.weights.push_back({1 - upper, upper, 0, 0});
        }
        // The second joint turned about the post's middle, toward +x.
        const std::array<math::Mat4, 2> skin{math::Mat4{}, math::Transform{{0, 0, 0}, math::Quat::about({0, 0, 1}, -0.55f), {1, 1, 1}}.matrix()};
        std::vector<math::Vec3> room;
        mesh::bend(rest, skin, yard.made[3], room);
        std::vector<const geom::ClusteredMesh*> at_rest = yard.meshes;
        at_rest[3] = &rest;
        std::string refused;
        const auto drawn = both(*device, yard, {}, nullptr, at_rest, [&](rhi::CommandList& list, mesh::gpu::Pass& pass) {
            if (auto bent = pass.bend(list, 3, yard.made[3]); !bent) refused = bent.error().message;
        });
        if (!drawn) return;
        expect(refused.empty()) << refused;
        keep(drawn->device, "bent");
        const Apart all = apart(drawn->reference, drawn->device, false, 6);
        std::println("the yard with its post bent on the device, {} × {}: {} of {} pixels further than 6 levels from the reference ({:.2f}%), mean {:.3f}, worst {}", width, height, all.off,
                     all.compared, 100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst);
        expect(lt(static_cast<double>(all.off), 0.001 * static_cast<double>(all.compared)));
        expect(lt(all.mean, 0.1));
        // The device drew the bent post: its picture is not the post at rest.
        const Yard upright;
        const auto unbent = both(*device, upright, {});
        if (!unbent) return;
        std::size_t differing = 0;
        for (std::size_t at = 0; at + 3 < drawn->device.size() && at < unbent->device.size(); at += 4) differing += drawn->device[at] != unbent->device[at] || drawn->device[at + 1] != unbent->device[at + 1];
        std::println("    {} pixels differ from the post at rest", differing);
        expect(gt(differing, std::size_t{500}));
        // The velocity: bent further the next frame, each corner of the post moves from where it was bent before —
        // on the screen as the reference has it, though the post's own place did not change.
        {
            Yard moving(true);
            geom::ClusteredMesh first, second;
            const std::array<math::Mat4, 2> leaning{math::Mat4{}, math::Transform{{0, 0, 0}, math::Quat::about({0, 0, 1}, -0.3f), {1, 1, 1}}.matrix()};
            mesh::bend(rest, leaning, first, room), mesh::bend(rest, skin, second, room);
            auto on_device = mesh::gpu::Pass::make(*device, false, true);
            if (!expect(on_device.has_value() && on_device->load(at_rest).has_value())) return;
            const auto velocity = device->create(rhi::TextureDesc{rhi::Format::rgba16_float, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "velocity.bent"});
            const auto depth = device->create(rhi::TextureDesc{rhi::Format::d32_float, width, height, rhi::TextureUsage::depth_target, "velocity.bent.depth"});
            if (!expect(velocity.has_value() && depth.has_value())) return;
            mesh::Pass on_cpu;
            mesh::Targets reference;
            reference.resize(static_cast<int>(width), static_cast<int>(height));
            scene::Extracted seen;
            scene::extract(moving.world, moving.view(), seen);
            const mesh::Options options{.shadows = false};
            for (const geom::ClusteredMesh* now : {&first, &second}) {
                std::vector<const geom::ClusteredMesh*> drawn_meshes = moving.meshes, before(moving.meshes.size(), nullptr);
                drawn_meshes[3] = now;
                if (now == &second) before[3] = &first;
                on_cpu.draw(moving.world, seen, moving.view(), {.meshes = drawn_meshes, .materials = moving.materials, .before = before}, reference, as_device(options));
                rhi::CommandList list;
                expect(on_device->bend(list, 3, *now).has_value());
                on_device->record_velocity(list, moving.world, seen, moving.view(), *velocity, *depth, width, height, options);
                const auto submitted = device->submit(list);
                if (!expect(submitted.has_value() && device->wait(*submitted).has_value())) return;
            }
            const auto read = device->read(*velocity, rhi::Region{0, 0, width, height});
            if (!expect(read.has_value())) return;
            const Moved apart_moved = moved_apart(reference, *read);
            std::println("    bent further: {} pixels of the post moved (up to {:.1f} px) in the reference; the device's {:.4f} px from it on average, {} further than a quarter of a pixel", apart_moved.moved,
                         apart_moved.longest, apart_moved.mean, apart_moved.off);
            expect(gt(apart_moved.moved, std::size_t{300})) << "the joints' movement is the post's velocity";
            expect(lt(static_cast<double>(apart_moved.off), 0.01 * static_cast<double>(apart_moved.moved)) && lt(apart_moved.mean, 0.05));
            static_cast<void>(device->wait_idle());
            device->destroy(*velocity), device->destroy(*depth);
        }
        // A mesh of other triangles is refused, and a mesh not loaded.
        rhi::CommandList list;
        auto pass = mesh::gpu::Pass::make(*device);
        if (!expect(pass.has_value())) return;
        expect(pass->load(at_rest).has_value());
        // Moved, a pass keeps what was loaded (and the one moved from releases nothing); moved back, the same.
        mesh::gpu::Pass taken = std::move(*pass);
        expect(taken.bend(list, 3, yard.made[3]).has_value()) << "moved, it keeps its meshes";
        *pass = std::move(taken);
        expect(pass->bend(list, 3, yard.made[3]).has_value()) << "moved back";
        expect(!pass->bend(list, 3, yard.made[2]).has_value() && !pass->bend(list, 9, yard.made[3]).has_value());
        const auto submitted = device->submit(list);
        expect(submitted.has_value() && device->wait(*submitted).has_value());
    });

    // a mesh morphed by its targets, given to the device each frame: at no weight, at one target, at both, drawn as the reference draws the same morphed mesh; the weights changed from the frame before, its velocity the reference's
    add(suite, "mesh.morphed", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        Yard yard;
        const geom::ClusteredMesh rest = morphable_ball();
        yard.made[3] = rest;  // in the post's place
        scene::Instance ball = *yard.world.find(12);
        ball.bounds = {{-1.5f, -1, -1.5f}, {1.5f, 1, 1.5f}};  // whatever the weights
        expect(yard.world.set(ball).has_value());
        scene::Extracted seen;
        scene::extract(yard.world, yard.view(), seen);
        const mesh::Options options{.shadows = false};
        std::vector<math::Vec3> room;
        // One pass through every frame, as a program keeps it: the mesh as loaded, then morphed again and again.
        auto pass = mesh::gpu::Pass::make(*device);
        if (!expect(pass.has_value() && pass->load(yard.meshes).has_value())) return;
        std::vector<std::byte> at_rest;
        {
            rhi::CommandList list;
            auto loaded = finished(*device, *pass, list, yard.world, seen, yard.view(), yard.materials, options);
            if (!loaded) return;
            at_rest = std::move(*loaded);
        }
        constexpr std::array<std::array<float, 2>, 4> frames{{{0, 0}, {1, 0}, {0, 1}, {1, 1}}};
        for (const std::array<float, 2>& weights : frames) {
            mesh::morph(rest, weights, yard.made[3], room);
            mesh::Targets reference;
            reference.resize(static_cast<int>(width), static_cast<int>(height));
            mesh::Pass on_cpu;
            on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, {}}, reference, as_device(options));
            rhi::CommandList list;
            expect(pass->bend(list, 3, yard.made[3]).has_value());
            const auto drawn = finished(*device, *pass, list, yard.world, seen, yard.view(), yard.materials, options);
            if (!drawn) return;
            keep(*drawn, std::format("morphed-{}-{}", weights[0], weights[1]));
            const Apart all = apart(reference, *drawn, false, 6);
            // Clusters are refitted by the morph: what is left out of the morphed mesh changes no pixel.
            rhi::CommandList again;
            const auto whole = finished(*device, *pass, again, yard.world, seen, yard.view(), yard.materials, {.cull_clusters = false, .shadows = false});
            if (!whole) return;
            std::size_t culled_differs = 0, from_rest = 0;
            for (std::size_t at = 0; at < drawn->size() && at < whole->size(); ++at) culled_differs += (*drawn)[at] != (*whole)[at];
            for (std::size_t at = 0; at + 3 < drawn->size() && at + 3 < at_rest.size(); at += 4) from_rest += std::memcmp(drawn->data() + at, at_rest.data() + at, 4) != 0;
            std::println("the ball morphed by {} and {}, {} × {}: {} of {} pixels further than 6 levels from the reference ({:.2f}%), mean {:.3f}, worst {}; {} pixels differ from it at rest; {} bytes differ with no cluster left out",
                         weights[0], weights[1], width, height, all.off, all.compared, 100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst, from_rest, culled_differs);
            expect(lt(static_cast<double>(all.off), 0.001 * static_cast<double>(all.compared)));
            expect(lt(all.mean, 0.1));
            expect(eq(culled_differs, std::size_t{0}));
            if (weights[0] == 0 && weights[1] == 0) expect(eq(from_rest, std::size_t{0})) << "no weight: the mesh as loaded, bit for bit";
            else expect(gt(from_rest, std::size_t{500})) << "the device drew the morphed ball";
        }
        // The velocity: other weights the next frame, each corner from where it was; the same weights the frame
        // after, nothing moves.
        Yard moving(true);
        moving.made[3] = rest;
        expect(moving.world.set(ball).has_value());
        geom::ClusteredMesh first, second;
        mesh::morph(rest, std::array{0.2f, 0.3f}, first, room), mesh::morph(rest, std::array{0.7f, 0.9f}, second, room);
        auto on_device = mesh::gpu::Pass::make(*device, false, true);
        if (!expect(on_device.has_value() && on_device->load(moving.meshes).has_value())) return;
        const auto velocity = device->create(rhi::TextureDesc{rhi::Format::rgba16_float, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "velocity.morphed"});
        const auto depth = device->create(rhi::TextureDesc{rhi::Format::d32_float, width, height, rhi::TextureUsage::depth_target, "velocity.morphed.depth"});
        if (!expect(velocity.has_value() && depth.has_value())) return;
        scene::Extracted moved_seen;
        scene::extract(moving.world, moving.view(), moved_seen);
        const std::array<const geom::ClusteredMesh*, 3> sequence{&first, &second, &second};
        // The reference's velocity is from the frame it drew last: the same frames, in one pass of its own.
        mesh::Pass on_cpu;
        mesh::Targets reference;
        reference.resize(static_cast<int>(width), static_cast<int>(height));
        for (std::size_t frame = 0; frame < sequence.size(); ++frame) {
            std::vector<const geom::ClusteredMesh*> drawn_meshes = moving.meshes, before(moving.meshes.size(), nullptr);
            drawn_meshes[3] = sequence[frame];
            if (frame > 0) before[3] = sequence[frame - 1];
            on_cpu.draw(moving.world, moved_seen, moving.view(), {.meshes = drawn_meshes, .materials = moving.materials, .before = before}, reference, as_device(options));
            rhi::CommandList list;
            expect(on_device->bend(list, 3, *sequence[frame]).has_value());
            on_device->record_velocity(list, moving.world, moved_seen, moving.view(), *velocity, *depth, width, height, options);
            const auto submitted = device->submit(list);
            if (!expect(submitted.has_value() && device->wait(*submitted).has_value())) return;
            if (frame == 0) continue;
            const auto read = device->read(*velocity, rhi::Region{0, 0, width, height});
            if (!expect(read.has_value())) return;
            if (frame == 1) {
                const Moved apart_moved = moved_apart(reference, *read);
                std::println("    weights changed: {} pixels moved (up to {:.1f} px) in the reference; the device's {:.4f} px from it on average, {} further than a quarter of a pixel", apart_moved.moved,
                             apart_moved.longest, apart_moved.mean, apart_moved.off);
                expect(gt(apart_moved.moved, std::size_t{300})) << "the weights' change is the ball's velocity";
                expect(lt(static_cast<double>(apart_moved.off), 0.01 * static_cast<double>(apart_moved.moved)) && lt(apart_moved.mean, 0.05));
            } else {
                double furthest = 0;
                for (std::size_t pixel = 0; pixel < static_cast<std::size_t>(width) * height; ++pixel) {
                    const math::Vec2 moved = moved_at(*read, pixel);
                    furthest = std::max(furthest, static_cast<double>(math::length(math::Vec3{moved.x, moved.y, 0})));
                }
                std::println("    weights unchanged: the device's velocity at most {:.5f} px", furthest);
                expect(eq(furthest, 0.0)) << "nothing moved: exactly 0, though the mesh was given again";
            }
        }
        static_cast<void>(device->wait_idle());
        device->destroy(*velocity), device->destroy(*depth);
    });

    // a mesh moved by the device itself, only the weights and the joints' matrices given each frame: morphed, bent, and both, drawn as the reference draws what `morph` and `bend` make; no cluster that shows left out; its velocity the reference's, and none where the pose stays
    add(suite, "mesh.posed", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        // The ball's upper half carried by a second joint; the same without its targets; the same without its joints.
        geom::ClusteredMesh both_ways = morphable_ball();
        for (const math::Vec3& at : both_ways.mesh.positions) {
            const float upper = std::clamp(at.y / 0.6f + 0.5f, 0.0f, 1.0f);
            both_ways.mesh.joints.push_back({0, 1, 0, 0}), both_ways.mesh.weights.push_back({1 - upper, upper, 0, 0});
        }
        geom::ClusteredMesh bent_only = both_ways, morphed_only = both_ways;
        bent_only.mesh.targets.clear(), morphed_only.mesh.joints.clear(), morphed_only.mesh.weights.clear();
        const auto leaning = [](float angle, float size) {
            return std::array<math::Mat4, 2>{math::translation({0.1f, 0, 0}), math::Transform{{0, 0.15f, 0}, math::Quat::about({0, 0, 1}, angle), {size, size, size}}.matrix()};
        };
        struct Pose {
            std::array<float, 2>      weights;
            std::array<math::Mat4, 2> skin;
        };
        const std::array<Pose, 4> poses{Pose{{0, 0}, {}}, Pose{{1, 0}, leaning(-0.5f, 1)}, Pose{{0.4f, 1}, leaning(0.7f, 1.3f)}, Pose{{0, 0.6f}, leaning(0.2f, 0.7f)}};
        std::vector<math::Vec3> room;
        const mesh::Options options{.shadows = false};
        for (const auto& [name, rest] : {std::pair{"morphed", &morphed_only}, std::pair{"bent", &bent_only}, std::pair{"morphed and bent", &both_ways}}) {
            const auto made = [&](const Pose& pose) {
                geom::ClusteredMesh morphed, bent;
                mesh::morph(*rest, pose.weights, morphed, room);
                if (rest->mesh.joints.empty()) return morphed;
                mesh::bend(morphed, pose.skin, bent, room);
                return bent;
            };
            const auto skin_of = [&](const Pose& pose) { return rest->mesh.joints.empty() ? std::span<const math::Mat4>() : std::span<const math::Mat4>(pose.skin); };
            Yard yard;
            yard.made[3] = *rest;  // in the post's place
            scene::Instance ball = *yard.world.find(12);
            ball.bounds = {{-2, -2, -2}, {2, 2, 2}};  // whatever the pose
            expect(yard.world.set(ball).has_value());
            scene::Extracted seen;
            scene::extract(yard.world, yard.view(), seen);
            auto pass = mesh::gpu::Pass::make(*device);
            if (!expect(pass.has_value() && pass->load(yard.meshes).has_value())) return;
            std::vector<std::byte> at_rest;
            for (std::size_t frame = 0; frame < poses.size(); ++frame) {
                yard.made[3] = made(poses[frame]);
                mesh::Targets reference;
                reference.resize(static_cast<int>(width), static_cast<int>(height));
                mesh::Pass on_cpu;
                on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, {}}, reference, as_device(options));
                rhi::CommandList list;
                const auto posed = pass->pose(list, 3, poses[frame].weights, skin_of(poses[frame]));
                expect(posed.has_value()) << (posed ? "" : posed.error().message);
                const auto drawn = finished(*device, *pass, list, yard.world, seen, yard.view(), yard.materials, options);
                if (!drawn) return;
                keep(*drawn, std::format("posed-{}-{}", name, frame));
                const Apart all = apart(reference, *drawn, false, 6);
                rhi::CommandList again;
                const auto whole = finished(*device, *pass, again, yard.world, seen, yard.view(), yard.materials, {.cull_clusters = false, .shadows = false});
                if (!whole) return;
                if (frame == 0) at_rest = *drawn;
                std::size_t from_rest = 0;
                for (std::size_t at = 0; at + 3 < drawn->size() && at + 3 < at_rest.size(); at += 4) from_rest += std::memcmp(drawn->data() + at, at_rest.data() + at, 4) != 0;
                std::println("the ball {} on the device, pose {}: {} of {} pixels further than 6 levels from the reference, mean {:.3f}, worst {}; {} differ from it at rest", name, frame, all.off, all.compared,
                             all.mean, all.worst, from_rest);
                expect(lt(static_cast<double>(all.off), 0.001 * static_cast<double>(all.compared)) && lt(all.mean, 0.1));
                expect(*drawn == *whole) << "no cluster that shows is left out";
                if (frame > 0) expect(gt(from_rest, std::size_t{500})) << "the device drew it moved";
            }
            // The velocity between two poses, and the same pose again.
            Yard moving(true);
            moving.made[3] = *rest;
            expect(moving.world.set(ball).has_value());
            auto on_device = mesh::gpu::Pass::make(*device, false, true);
            if (!expect(on_device.has_value() && on_device->load(moving.meshes).has_value())) return;
            const auto velocity = device->create(rhi::TextureDesc{rhi::Format::rgba16_float, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "velocity.posed"});
            const auto depth = device->create(rhi::TextureDesc{rhi::Format::d32_float, width, height, rhi::TextureUsage::depth_target, "velocity.posed.depth"});
            if (!expect(velocity.has_value() && depth.has_value())) return;
            scene::Extracted moved_seen;
            scene::extract(moving.world, moving.view(), moved_seen);
            const Pose first{{0.2f, 0.3f}, leaning(0.1f, 1)}, second{{0.7f, 0.9f}, leaning(0.35f, 1.1f)};
            const geom::ClusteredMesh first_made = made(first), second_made = made(second);
            mesh::Pass on_cpu;
            mesh::Targets reference;
            reference.resize(static_cast<int>(width), static_cast<int>(height));
            for (std::size_t frame = 0; frame < 3; ++frame) {
                const geom::ClusteredMesh& now = frame == 0 ? first_made : second_made;
                std::vector<const geom::ClusteredMesh*> drawn_meshes = moving.meshes, before(moving.meshes.size(), nullptr);
                drawn_meshes[3] = &now;
                if (frame > 0) before[3] = frame == 1 ? &first_made : &second_made;
                on_cpu.draw(moving.world, moved_seen, moving.view(), {.meshes = drawn_meshes, .materials = moving.materials, .before = before}, reference, as_device(options));
                const Pose& pose = frame == 0 ? first : second;
                rhi::CommandList list;
                expect(on_device->pose(list, 3, pose.weights, skin_of(pose)).has_value());
                on_device->record_velocity(list, moving.world, moved_seen, moving.view(), *velocity, *depth, width, height, options);
                const auto submitted = device->submit(list);
                if (!expect(submitted.has_value() && device->wait(*submitted).has_value())) return;
                if (frame == 0) continue;
                const auto read = device->read(*velocity, rhi::Region{0, 0, width, height});
                if (!expect(read.has_value())) return;
                if (frame == 1) {
                    const Moved apart_moved = moved_apart(reference, *read);
                    std::println("    the pose changed: {} pixels moved (up to {:.1f} px) in the reference; the device's {:.4f} px from it on average, {} further than a quarter of a pixel", apart_moved.moved,
                                 apart_moved.longest, apart_moved.mean, apart_moved.off);
                    expect(gt(apart_moved.moved, std::size_t{300}));
                    expect(lt(static_cast<double>(apart_moved.off), 0.01 * static_cast<double>(apart_moved.moved)) && lt(apart_moved.mean, 0.05));
                } else {
                    double furthest = 0;
                    for (std::size_t pixel = 0; pixel < static_cast<std::size_t>(width) * height; ++pixel) {
                        const math::Vec2 moved = moved_at(*read, pixel);
                        furthest = std::max(furthest, static_cast<double>(math::length(math::Vec3{moved.x, moved.y, 0})));
                    }
                    expect(eq(furthest, 0.0)) << "the same pose again: nothing moves";
                }
            }
            static_cast<void>(device->wait_idle());
            device->destroy(*velocity), device->destroy(*depth);
        }
        // What nothing moves, and what is not loaded, is refused.
        Yard plain;
        auto pass = mesh::gpu::Pass::make(*device);
        if (!expect(pass.has_value() && pass->load(plain.meshes).has_value())) return;
        rhi::CommandList list;
        const auto still = pass->pose(list, 3, std::array{1.0f});
        expect(!still.has_value() && still.error().message.contains("no targets and no joints")) << (still ? "" : still.error().message);
        expect(!pass->pose(list, 99, {}).has_value());
    });

    // Khronos' morph samples on the device as the reference draws them: at the file's own weights, and at three moments of the weights' animation (the sample with none: at three weights of its one target), each frame morphed and given to one pass — as the file is, and with its pictures taken off (what morphing moves, apart from how a device reads a picture)
    add(suite, "mesh.morphed.samples", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        struct Sample {
            std::string_view name;
            std::span<const std::uint8_t> file;
            std::string_view animation;        // whose weights the three moments are taken from; none: `weights`
            std::array<float, 3> weights{};    // of the one target, where there is no animation
            float theta = 0, phi = 1.3f;       // where it is looked at from (asset::Orbit's)
        };
        for (const Sample& sample : {Sample{"AnimatedMorphCube", morph_cube_file, "Square", {}, 0.6f, 1.1f}, Sample{"MorphPrimitivesTest", morph_primitives_file, "", {0, 1, 0.25f}, 0.3f, 0.9f},
                                     Sample{"MorphStressTest", morph_stress_file, "TheWave", {}, 0.4f, 1.0f}}) {
            auto model = asset::gltf(sample.file);
            if (!(expect(model.has_value()) << (model ? "" : model.error()))) continue;
            if (!expect(!model->morphed.empty())) continue;
            scene::Scene world;
            expect(asset::place(*model, world).has_value());
            expect(world.add(scene::Light{.id = 1, .kind = scene::LightKind::sun, .colour = {1, 0.96f, 0.9f}, .intensity = 1.6f, .toward = {-0.4f, -0.8f, -0.55f}}).has_value());
            // Each frame's weights, a set for every morphed instance: the file's own first, then the three moments.
            std::array<std::vector<std::vector<float>>, 4> frames;
            for (const asset::Morphing& morphing : model->morphed) {
                const std::size_t targets = morphing.weights.size();
                frames[0].push_back(morphing.weights);
                const asset::Channel* channel = nullptr;
                for (const asset::Animation& animation : model->animations)
                    for (const asset::Channel& one : animation.channels)
                        if (animation.name == sample.animation && one.path == asset::Path::weights && one.node == model->placed[morphing.instance].node) channel = &one;
                if (!sample.animation.empty() &&
                    !(expect(channel && channel->interpolation == asset::Interpolation::linear && channel->values.size() == channel->times.size() * targets) << sample.name << ": the weights' animation"))
                    return;
                for (std::size_t moment = 0; moment < 3; ++moment) {
                    if (!channel) {
                        frames[moment + 1].push_back(std::vector<float>(targets, sample.weights[moment]));
                        continue;
                    }
                    // A key of the animation as the file has it, a quarter, half and three quarters of the way through.
                    const std::size_t key = channel->times.size() * (moment + 1) / 4;
                    frames[moment + 1].emplace_back(channel->values.begin() + static_cast<std::ptrdiff_t>(key * targets), channel->values.begin() + static_cast<std::ptrdiff_t>((key + 1) * targets));
                }
            }
            // Looked at so that every frame is whole: the box of what each instance reaches in any of them.
            std::vector<math::Vec3> room;
            geom::Box3 reached = model->bounds();
            for (const auto& frame : frames)
                for (std::size_t at = 0; at < model->morphed.size(); ++at) {
                    const asset::Morphing& morphing = model->morphed[at];
                    const scene::Instance& instance = model->instances[morphing.instance];
                    geom::ClusteredMesh morphed;
                    mesh::morph(model->meshes[morphing.rest], frame[at], morphed, room);
                    for (const math::Vec3& corner : morphed.mesh.positions) {
                        const math::Vec3 placed = math::point(instance.world, corner);
                        reached.low = {std::min(reached.low.x, placed.x), std::min(reached.low.y, placed.y), std::min(reached.low.z, placed.z)};
                        reached.high = {std::max(reached.high.x, placed.x), std::max(reached.high.y, placed.y), std::max(reached.high.z, placed.z)};
                    }
                }
            const math::Vec3 middle = (reached.low + reached.high) * 0.5f;
            const scene::View view = asset::view_of({.theta = sample.theta, .phi = sample.phi, .radius = 1.35f * math::length(reached.high - reached.low), .target = middle}, reached,
                                                    static_cast<float>(width) / static_cast<float>(height));
            std::vector<const geom::ClusteredMesh*> meshes;
            for (const geom::ClusteredMesh& one : model->meshes) meshes.push_back(&one);
            std::vector<const mesh::Texture*> textures;
            for (const mesh::Texture& one : model->textures) textures.push_back(&one);
            auto pass = mesh::gpu::Pass::make(*device);
            if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) continue;
            if (!expect(pass->load(meshes).has_value() && pass->load_textures(textures).has_value())) continue;
            const mesh::Options options{.shadows = false};
            std::vector<std::byte> first;
            for (std::size_t frame = 0; frame < frames.size(); ++frame) {
                rhi::CommandList list;
                // The first frame is the file as brought in; from the second on, morphed here and given again.
                if (frame > 0)
                    for (std::size_t at = 0; at < model->morphed.size(); ++at) {
                        const asset::Morphing& morphing = model->morphed[at];
                        const std::uint32_t which = model->instances[morphing.instance].mesh;
                        mesh::morph(model->meshes[morphing.rest], frames[frame][at], model->meshes[which], room);
                        expect(pass->bend(list, which, model->meshes[which]).has_value());
                    }
                scene::Extracted seen;
                scene::extract(world, view, seen);
                // Drawn by both with `materials` — the first drawing records what `list` holds besides — and counted
                // against a level: the frame, and the pixels of it something is drawn at.
                struct Held {
                    Apart whole, covered;
                    Where where;
                    std::vector<std::byte> made;
                };
                const auto held = [&](std::span<const mesh::Material> materials) -> std::optional<Held> {
                    mesh::Targets reference;
                    reference.resize(static_cast<int>(width), static_cast<int>(height));
                    mesh::Pass on_cpu;
                    on_cpu.draw(world, seen, view, {.meshes = meshes, .materials = materials, .textures = textures}, reference, as_device(options));
                    auto made = finished(*device, *pass, list, world, seen, view, materials, options);
                    list.clear();
                    if (!made) return std::nullopt;
                    return Held{apart(reference, *made, false, 1), apart(reference, *made, true, 1), where_apart(reference, *made, 1), std::move(*made)};
                };
                const auto drawn = held(model->materials);
                std::vector<mesh::Material> bare = model->materials;
                for (mesh::Material& one : bare) one.texture = one.surface = one.normal = one.glow = one.shade = mesh::Material{}.texture;
                const auto plain = held(bare);
                if (!drawn || !plain) return;
                keep(drawn->made, std::format("morph-{}-{}", sample.name, frame));
                std::size_t changed = 0;
                for (std::size_t at = 0; at + 3 < drawn->made.size() && at + 3 < first.size(); at += 4) changed += std::memcmp(drawn->made.data() + at, first.data() + at, 4) != 0;
                if (frame == 0) first = drawn->made;
                else expect(gt(changed, std::size_t{500})) << sample.name << " frame " << frame << ": the device drew other weights";
                std::string weights;
                for (const float weight : frames[frame][0]) weights += std::format("{}{:.2f}", weights.empty() ? "" : " ", weight);
                const auto share = [](const Apart& of) { return 100.0 * static_cast<double>(of.off) / static_cast<double>(std::max<std::size_t>(of.compared, 1)); };
                for (const auto& [as, one] : {std::pair<std::string_view, const Held&>{"as the file is", *drawn}, {"pictures off", *plain}})
                    std::println("{} at [{}], {}: {} pixels drawn; {} of {} further than 1 level from the reference ({:.3f}%; of those drawn {:.3f}%), mean {:.4f} (drawn {:.4f}), worst {}; of them {} beside another draw, {} at a step of over 8 levels",
                                 sample.name, weights, as, one.covered.compared, one.whole.off, one.whole.compared, share(one.whole), share(one.covered), one.whole.mean, one.covered.mean, one.whole.worst, one.where.draws,
                                 one.where.steps);
                expect(gt(drawn->covered.compared, std::size_t{4000})) << sample.name << " fills enough of the frame to be judged: " << drawn->covered.compared;
                // 99.9 % of the frame's pixels within a level of the reference's. Of the pixels drawn too, and each of
                // the others at a step of the reference's picture: with the pictures off (what morphing moves, lit)
                // on every device, and as the file is on a device that keeps a corner to 1/256 of a pixel. One that
                // keeps it to a sixteenth (SwiftShader in Chrome) reads a picture at a slant its own way: measured
                // there, 38 of 18,936 pixels drawn (0.2 %) of the two checkered sheets, none with the pictures off.
                for (const Held* one : {&*drawn, &*plain}) expect(lt(static_cast<double>(one->whole.off), 0.001 * static_cast<double>(one->whole.compared))) << sample.name << " frame " << frame;
                std::vector<const Held*> strictly{&*plain};
                if (device_subpixel_bits >= 8) strictly.push_back(&*drawn);
                for (const Held* one : strictly) {
                    expect(lt(static_cast<double>(one->covered.off), 0.001 * static_cast<double>(one->covered.compared))) << sample.name << " frame " << frame;
                    expect(eq(one->where.steps, one->whole.off)) << sample.name << " frame " << frame << ": " << one->where.steps << " of " << one->whole.off << " at an edge";
                }
            }
        }
    });

    // and in fog: what is drawn is the reference's, surface by surface, and the sky behind it clears upward as the reference's does
    add(suite, "mesh.fog", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        const Yard yard;
        const auto drawn = both(*device, yard, {.fog = {.colour = {0.5f, 0.6f, 0.7f}, .density = 0.08f, .base = -1, .falloff = 0.35f}});
        if (!drawn) return;
        keep(drawn->device, "yard-fog");
        const Apart surfaces = apart(drawn->reference, drawn->device, true, 6);
        std::println("the yard in fog: {} of {} drawn pixels further than 6 levels from the reference ({:.2f}%), mean {:.3f}, worst {}", surfaces.off, surfaces.compared,
                     100.0 * static_cast<double>(surfaces.off) / static_cast<double>(surfaces.compared), surfaces.mean, surfaces.worst);
        expect(lt(static_cast<double>(surfaces.off), 0.001 * static_cast<double>(surfaces.compared)));
        expect(lt(surfaces.mean, 0.1));
        // And the sky: every pixel of the picture, what nothing drew too — clearing upward as the reference's does.
        const Apart all = apart(drawn->reference, drawn->device, false, 6);
        std::println("    with the sky: {} of {} pixels further than 6 levels ({:.2f}%), mean {:.3f}, worst {}", all.off, all.compared, 100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared),
                     all.mean, all.worst);
        expect(lt(static_cast<double>(all.off), 0.001 * static_cast<double>(all.compared)));
        expect(lt(all.mean, 0.1));
    });

    // and the background that goes from one light to another toward the edges, with surfaces that fade into what is behind
    // them from so far off — into that light, or into the picture of the surroundings drawn there
    add(suite, "mesh.backdrop", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        const Yard yard;
        const mesh::Fog fade{.colour = {1, 0, 0}, .density = 0.12f, .clear = 6, .into_background = true};  // (the colour is not used)
        std::vector<float> rgb(64 * 32 * 3);
        for (int row = 0; row < 32; ++row)
            for (int column = 0; column < 64; ++column) {
                const std::size_t at = (static_cast<std::size_t>(row) * 64 + static_cast<std::size_t>(column)) * 3;
                rgb[at] = static_cast<float>(column) / 64, rgb[at + 1] = static_cast<float>(row) / 32, rgb[at + 2] = 0.5f;
            }
        const auto surroundings = mesh::Surroundings::made(rgb, 64, 32);
        if (!(expect(surroundings.has_value()))) return;
        const mesh::Options backed{.background = {0.3f, 0.2f, 0.5f}, .edges = math::Vec3{0.02f, 0.15f, 0.05f}, .fog = fade};
        mesh::Options pictured{.fog = fade, .environment = {.on = true, .picture = &*surroundings, .behind = true}};
        for (const auto& [named, options, about] : {std::tuple{"two lights", backed, static_cast<const mesh::Surroundings*>(nullptr)}, std::tuple{"the picture", pictured, &*surroundings}}) {
            const auto drawn = both(*device, yard, options, about);
            if (!drawn) return;
            keep(drawn->device, about ? "yard-fade-picture" : "yard-fade");
            const Apart all = apart(drawn->reference, drawn->device, false, 6);
            std::println("surfaces fading into {}: {} of {} pixels further than 6 levels from the reference ({:.3f}%), mean {:.3f}, worst {}", named, all.off, all.compared,
                         100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst);
            expect(lt(static_cast<double>(all.off), 0.001 * static_cast<double>(all.compared)));
            expect(lt(all.mean, 0.1));
        }
    });

    // who drew a pixel, asked of the device: its ids picture names the reference's draw at every pixel but an edge's; and a pixel of the ball is the ball
    add(suite, "mesh.ids", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        const Yard yard;
        scene::Extracted seen;
        scene::extract(yard.world, yard.view(), seen);
        mesh::Targets reference;
        reference.resize(static_cast<int>(width), static_cast<int>(height));
        mesh::Pass on_cpu;
        on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, {}}, reference, as_device({.shadows = false}));

        auto pass = mesh::gpu::Pass::make(*device);
        if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return;
        if (!(expect(pass->load(yard.meshes).has_value()))) return;
        const auto ids = device->create(rhi::TextureDesc{rhi::Format::r32_uint, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mesh.ids"});
        const auto depth = device->create(rhi::TextureDesc{rhi::Format::d32_float, width, height, rhi::TextureUsage::depth_target, "mesh.ids.depth"});
        if (!(expect(ids.has_value() && depth.has_value()) << (ids ? (depth ? "" : depth.error().message) : ids.error().message))) return;
        rhi::CommandList list;
        pass->record_ids(list, yard.world, seen, yard.view(), *ids, *depth, width, height);
        const auto submitted = device->submit(list);
        if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return;
        expect(device->wait(*submitted).has_value());
        const auto pixels = device->read(*ids, rhi::Region{0, 0, width, height});
        if (!(expect(pixels.has_value()) << (pixels ? "" : pixels.error().message))) return;
        expect(eq(pixels->size(), std::size_t{width} * height * 4));

        std::size_t other = 0, drawn = 0;
        for (std::uint32_t y = 0; y < height; ++y)
            for (std::uint32_t x = 0; x < width; ++x) {
                const std::uint32_t said = mesh::gpu::who(*pixels, width, x, y), is = reference.ids[static_cast<std::size_t>(y) * width + x].draw;
                drawn += said != mesh::none, other += said != is;
            }
        std::println("who drew each pixel, on the device: {} pixels drawn; {} of {} name another draw than the reference ({:.3f}%)", drawn, other, std::size_t{width} * height,
                     100.0 * static_cast<double>(other) / (static_cast<double>(width) * height));
        expect(lt(static_cast<double>(other), 0.001 * width * height)) << "an edge's pixels";
        // The middle of the ball, as the scene's own id: draw → instance → id.
        const std::optional<mesh::Source> ball = mesh::at(reference, 225, 140);
        const std::uint32_t said = mesh::gpu::who(*pixels, width, 225, 140);
        if (!(expect(ball.has_value() && said != mesh::none && said < seen.draws.size()))) return;
        expect(eq(yard.world.instances()[seen.draws[said].instance].id, scene::Id{11}) && eq(ball->instance, scene::Id{11}));
        static_cast<void>(device->wait_idle());
        device->destroy(*ids), device->destroy(*depth);
    });

    // how deep what stops the eye is, read back: the reference's depth at every pixel both drew, the far end where neither drew
    add(suite, "mesh.depth", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        const Yard yard;
        scene::Extracted seen;
        scene::extract(yard.world, yard.view(), seen);
        mesh::Targets reference;
        reference.resize(static_cast<int>(width), static_cast<int>(height));
        mesh::Pass on_cpu;
        on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, {}}, reference, as_device({.shadows = false}));

        auto pass = mesh::gpu::Pass::make(*device);
        if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return;
        if (!(expect(pass->load(yard.meshes).has_value()))) return;
        const auto deep = device->create(rhi::TextureDesc{rhi::Format::r32_float, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mesh.deep"});
        const auto depth = device->create(rhi::TextureDesc{rhi::Format::d32_float, width, height, rhi::TextureUsage::depth_target, "mesh.deep.depth"});
        if (!(expect(deep.has_value() && depth.has_value()) << (deep ? (depth ? "" : depth.error().message) : deep.error().message))) return;
        rhi::CommandList list;
        pass->record_depth(list, yard.world, seen, yard.view(), *deep, *depth, width, height);
        const auto submitted = device->submit(list);
        if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return;
        expect(device->wait(*submitted).has_value());
        const auto pixels = device->read(*deep, rhi::Region{0, 0, width, height});
        if (!(expect(pixels.has_value()) << (pixels ? "" : pixels.error().message))) return;
        expect(eq(pixels->size(), std::size_t{width} * height * 4));

        std::size_t drawn = 0, other = 0, far_wrong = 0;
        double worst = 0, sum = 0;
        for (std::size_t index = 0; index < std::size_t{width} * height; ++index) {
            float said = 0;
            std::memcpy(&said, pixels->data() + index * 4, 4);
            const float is = reference.depth[index];
            if (is >= 1.0f || said >= 1.0f) {
                far_wrong += (is >= 1.0f) != (said >= 1.0f);
                continue;
            }
            ++drawn;
            const double apart = std::abs(static_cast<double>(said) - static_cast<double>(is));
            sum += apart, worst = std::max(worst, apart);
            other += apart > 1e-4;
        }
        std::println("how deep, on the device: {} pixels both drew; mean {:.2e} worst {:.2e} from the reference; {} further than 1e-4; {} where one drew and the other did not ({:.3f}%)", drawn,
                     drawn ? sum / static_cast<double>(drawn) : 0.0, worst, other, far_wrong, 100.0 * static_cast<double>(far_wrong) / (static_cast<double>(width) * height));
        expect(gt(drawn, std::size_t{1000}));
        expect(lt(static_cast<double>(far_wrong), 0.001 * width * height)) << "an edge's pixels";
        expect(lt(static_cast<double>(other), 0.001 * static_cast<double>(drawn))) << "pixels of the same surface";
        static_cast<void>(device->wait_idle());
        device->destroy(*deep), device->destroy(*depth);
    });

    // the sun's shadows by a map are the reference's traced shadows: the same pixels dark, but for a line of them along a shadow's edge
    add(suite, "mesh.shadows.sun", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        const Yard yard(true);
        scene::Extracted seen;
        scene::extract(yard.world, yard.view(), seen);
        mesh::Targets traced, lit;
        traced.resize(static_cast<int>(width), static_cast<int>(height)), lit.resize(static_cast<int>(width), static_cast<int>(height));
        mesh::Pass on_cpu;
        on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, yard.trees}, traced, as_device({.shadows = true}));
        on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, {}}, lit, as_device({.shadows = false}));

        auto pass = mesh::gpu::Pass::make(*device);
        if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return;
        if (!(expect(pass->load(yard.meshes).has_value()))) return;
        mesh::gpu::Shadows shadows{.size = 2048, .distance = 30};
        const auto colour = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mesh.colour"});
        const auto depth = device->create(rhi::TextureDesc{rhi::Format::d32_float, width, height, rhi::TextureUsage::depth_target, "mesh.depth"});
        const auto map = device->create(rhi::TextureDesc{rhi::Format::r32_float, shadows.size, shadows.size, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mesh.shadow"});
        const auto map_depth = device->create(rhi::TextureDesc{rhi::Format::d32_float, shadows.size, shadows.size, rhi::TextureUsage::depth_target, "mesh.shadow.depth"});
        if (!(expect(colour.has_value() && depth.has_value() && map.has_value() && map_depth.has_value()) << (map ? "" : map.error().message))) return;
        shadows.map = *map, shadows.depth = *map_depth;
        rhi::CommandList list;
        pass->record(list, yard.world, seen, yard.view(), yard.materials, *colour, *depth, width, height, {.shadows = true}, &shadows);
        const auto submitted = device->submit(list);
        if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return;
        expect(device->wait(*submitted).has_value());
        const auto pixels = device->read(*colour, rhi::Region{0, 0, width, height});
        if (!(expect(pixels.has_value()) << (pixels ? "" : pixels.error().message))) return;
        keep(*pixels, "yard-shadows");
        expect(eq(pass->last().casters, 4u)) << "the floor, the box, the ball, the post: the lamp's globe casts nothing";

        // Where the reference is in shadow (darker than itself with no shadows), and where the device is.
        std::size_t traced_dark = 0, device_dark = 0, both_dark = 0;
        for (std::size_t pixel = 0; pixel < traced.ids.size(); ++pixel) {
            const auto level = [&](std::span<const std::uint8_t> from) { return from[pixel * 4] + from[pixel * 4 + 1] + from[pixel * 4 + 2]; };
            const int unshadowed = level(lit.colour);
            const int on_device = std::to_integer<int>((*pixels)[pixel * 4]) + std::to_integer<int>((*pixels)[pixel * 4 + 1]) + std::to_integer<int>((*pixels)[pixel * 4 + 2]);
            const bool dark_traced = level(traced.colour) < unshadowed - 24, dark_device = on_device < unshadowed - 24;
            traced_dark += dark_traced, device_dark += dark_device, both_dark += dark_traced && dark_device;
        }
        const Apart all = apart(traced, *pixels, false, 6);
        std::println("the sun's shadows, a map of {}² against rays: {} pixels in shadow by the reference, {} by the device, {} by both; {} of {} pixels further than 6 levels apart ({:.2f}%), mean {:.3f}",
                     shadows.size, traced_dark, device_dark, both_dark, all.off, all.compared, 100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean);
        // Measured on lavapipe: 1002 by the reference, 1036 by the device, 985 by both; 71 pixels apart.
        expect(gt(traced_dark, std::size_t{800})) << "the box, the ball and the post each throw one";
        expect(gt(static_cast<double>(both_dark), 0.97 * static_cast<double>(traced_dark))) << "what the rays shadow, the map shadows";
        expect(gt(static_cast<double>(both_dark), 0.93 * static_cast<double>(device_dark))) << "and little else: a texel's width along an edge";
        expect(lt(static_cast<double>(all.off), 0.002 * static_cast<double>(all.compared)));
        static_cast<void>(device->wait_idle());
        device->destroy(*colour), device->destroy(*depth), device->destroy(*map), device->destroy(*map_depth);
    });

    // a polished ball and a gold post on the device are the reference's: the highlights where it has them, as bright
    add(suite, "mesh.polished", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        const Yard yard(false, true);
        const auto drawn = both(*device, yard, {.environment = {.on = true}});  // with a sky about it for the gold to mirror
        if (!drawn) return;
        keep(drawn->device, "yard-polished");
        const Apart all = apart(drawn->reference, drawn->device, false, 6);
        std::println("the yard with a polished ball and a gold post: {} of {} pixels further than 6 levels from the reference ({:.2f}%), mean {:.3f}, worst {}", all.off, all.compared,
                     100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst);
        expect(lt(static_cast<double>(all.off), 0.001 * static_cast<double>(all.compared)));
        expect(lt(all.mean, 0.1));
        // Instances their places mirror (a negative scale): the box and the ball are their own mirror images, so
        // the frame is the one above — in the reference and on the device, neither thing inside out or left out.
        Yard mirrored(false, true);
        expect(mirrored.world.move(10, math::Transform{{-2.2f, 0, 0}, math::Quat::about({0, 1, 0}, 0.6f), {1, 1, -1}}.matrix()).has_value());
        expect(mirrored.world.move(11, math::Transform{{0.4f, 0, 0.8f}, {}, {-1, 1, 1}}.matrix()).has_value());
        const auto turned = both(*device, mirrored, {.environment = {.on = true}});
        if (!turned) return;
        const Apart turned_all = apart(turned->reference, turned->device, false, 6);
        std::size_t other = 0;
        for (std::size_t byte = 0; byte + 3 < turned->reference.colour.size(); byte += 4)
            for (std::size_t channel = 0; channel < 3; ++channel)
                if (std::abs(static_cast<int>(turned->reference.colour[byte + channel]) - static_cast<int>(drawn->reference.colour[byte + channel])) > 6) {
                    ++other;
                    break;
                }
        std::println("with the box and the ball mirrored by their places: {} of {} pixels further than 6 levels from the reference, mean {:.3f}; {} pixels of the reference other than unmirrored", turned_all.off,
                     turned_all.compared, turned_all.mean, other);
        expect(lt(static_cast<double>(turned_all.off), 0.001 * static_cast<double>(turned_all.compared)));
        expect(lt(turned_all.mean, 0.1));
        expect(lt(static_cast<double>(other), 0.001 * static_cast<double>(turned_all.compared)));
    });
    // a clear coat, a sheen and what a surface mirrors by its specular strength and colour, on the device: a coated
    // box, a polished ball mirroring a red and a post of cloth, the reference's
    add(suite, "mesh.coat", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        Yard yard(false, true);
        yard.materials[0].clearcoat = 1, yard.materials[0].clearcoat_roughness = 0.15f;
        yard.materials[2].specular = 0.8f, yard.materials[2].specular_colour = {1, 0.3f, 0.3f}, yard.materials[2].ior = 1.7f;
        yard.materials[3].sheen = {1, 0.5f, 0.7f}, yard.materials[3].sheen_roughness = 0.5f, yard.materials[3].metallic = 0;  // the post: cloth
        // A thin film on the polished ball.
        yard.materials[2].iridescence = 1, yard.materials[2].film_thickness = 380;
        // A drawn-out highlight on a second ball of steel, brushed around its axis.
        yard.materials.push_back({.base = {0.9f, 0.9f, 0.92f}, .roughness = 0.3f, .metallic = 1, .anisotropy = 0.8f, .anisotropy_rotation = 0.3f});
        expect(yard.world.add({.id = 14, .mesh = 2, .material = static_cast<std::uint32_t>(yard.materials.size() - 1), .world = math::Transform{{-0.9f, -0.4f, 2.2f}, {}, {0.6f, 0.6f, 0.6f}}.matrix(),
                               .bounds = geom::bounds(yard.made[2].mesh)})
                   .has_value());
        // And a physical spot (glTF's), soft between its two cones, over the box.
        expect(yard.world.add(scene::Light{.id = 4, .kind = scene::LightKind::spot, .colour = {1, 0.9f, 0.7f}, .intensity = 40, .at = {-2.2f, 3, 0.5f}, .toward = {0, -1, -0.1f}, .range = 12, .cone = 0.7f,
                                           .falloff = scene::Falloff::physical, .inner_cone = 0.3f})
                   .has_value());
        // And one that no surface shows: its light on them, no highlight.
        expect(yard.world.add(scene::Light{.id = 5, .kind = scene::LightKind::point, .colour = {0.5f, 0.7f, 1}, .intensity = 1.5f, .at = {1.5f, 2, 2.5f}, .range = 9, .highlight = false}).has_value());
        const auto drawn = both(*device, yard, {.environment = {.on = true}});
        if (!drawn) return;
        keep(drawn->device, "yard-coat");
        const Apart all = apart(drawn->reference, drawn->device, false, 6);
        std::println("a coated box, a ball mirroring red, a post with a sheen and a ball of brushed steel: {} of {} pixels further than 6 levels from the reference ({:.2f}%), mean {:.3f}, worst {}", all.off, all.compared,
                     100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst);
        // Measured: 42 and 41 of 129,600 pixels on lavapipe and an RTX 4080 (5 and 4 before the brushed ball).
        expect(lt(static_cast<double>(all.off), 0.001 * static_cast<double>(all.compared)));
        expect(lt(all.mean, 0.1));
    });
    // a surface is matt by what it is at the pixel: with a coat or a sheen it is not, whatever its pictures say of its
    // roughness and metal; where a coat's picture leaves no coat it is
    add(suite, "mesh.coat.matt", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        Yard yard;
        const mesh::Texture whole = plain_picture({255, 255, 255}, mesh::Coding::plain), none = plain_picture({0, 0, 0}, mesh::Coding::plain);
        const std::array<const mesh::Texture*, 2> textures{&whole, &none};
        yard.materials[0].clearcoat = 1, yard.materials[0].clearcoat_roughness = 0.15f, yard.materials[0].surface = 0;  // the box: lacquered
        yard.materials[3].sheen = {1, 0.5f, 0.7f}, yard.materials[3].sheen_roughness = 0.5f, yard.materials[3].surface = 0;  // the post: velvet
        yard.materials[2].clearcoat = 1, yard.materials[2].clearcoat_roughness = 0.1f, yard.materials[2].coat = 1;  // the ball: its coat's picture leaves none
        const auto drawn = both(*device, yard, {.environment = {.on = true}}, nullptr, {}, {}, textures);
        if (!drawn) return;
        keep(drawn->device, "yard-coat-matt");
        const Apart all = apart(drawn->reference, drawn->device, false, 6);
        std::println("a lacquered box and a velvet post with their surface's picture, a ball whose coat's picture leaves no coat: {} of {} pixels further than 6 levels from the reference ({:.2f}%), mean {:.3f}, worst {}",
                     all.off, all.compared, 100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst);
        expect(lt(static_cast<double>(all.off), 0.001 * static_cast<double>(all.compared)));
        expect(lt(all.mean, 0.1));
    });
    // a coat over a thin film: the film colours what the surface mirrors, not what its coat does
    add(suite, "mesh.coat.film", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        Yard yard(false, true);
        for (const std::size_t which : {std::size_t{2}, std::size_t{3}})
            yard.materials[which].iridescence = 1, yard.materials[which].film_thickness = 380, yard.materials[which].clearcoat = 1, yard.materials[which].clearcoat_roughness = 0.08f;
        const auto drawn = both(*device, yard, {.environment = {.on = true}});
        if (!drawn) return;
        keep(drawn->device, "yard-coat-film");
        const Apart all = apart(drawn->reference, drawn->device, false, 6);
        std::println("a filmed ball and a filmed post under a coat: {} of {} pixels further than 6 levels from the reference ({:.2f}%), mean {:.3f}, worst {}", all.off, all.compared,
                     100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst);
        expect(lt(static_cast<double>(all.off), 0.001 * static_cast<double>(all.compared)));
        expect(lt(all.mean, 0.1));
    });
    // lit by a picture of the surroundings — a sky, a ground and a lamp — the yard's matt floor and box, its polished ball and its gold post are on the device what the reference draws: the same numbers, read the same way
    add(suite, "mesh.about", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        const Yard yard(true, true);
        // A sky brighter overhead, a warm ground, and a lamp eight degrees wide up to the right.
        const math::Vec3 lamp_way = math::normalized(math::Vec3{1, 1, 0.6f});
        std::vector<float> rgb(256 * 128 * 3);
        for (int row = 0; row < 128; ++row)
            for (int column = 0; column < 256; ++column) {
                const double down = (row + 0.5) / 128 * math::det::pi, turn = ((column + 0.5) / 256 - 0.5) * math::det::two_pi;
                const math::Vec3 way{static_cast<float>(math::det::sin(down) * math::det::cos(turn)), static_cast<float>(math::det::cos(down)), static_cast<float>(math::det::sin(down) * math::det::sin(turn))};
                math::Vec3 light = way.y > 0 ? math::Vec3{0.3f, 0.5f, 0.9f} * (0.5f + 0.9f * way.y) : math::Vec3{0.3f, 0.24f, 0.18f};
                light = light + math::Vec3{12, 10, 7} * static_cast<float>(math::det::exp(-(1.0 - static_cast<double>(math::dot(way, lamp_way))) / 0.01));
                const std::size_t at = (static_cast<std::size_t>(row) * 256 + static_cast<std::size_t>(column)) * 3;
                rgb[at] = light.x, rgb[at + 1] = light.y, rgb[at + 2] = light.z;
            }
        const auto surroundings = mesh::Surroundings::made(rgb, 256, 128);
        if (!(expect(surroundings.has_value()))) return;
        const mesh::Options lit_by{.environment = {.on = true, .picture = &*surroundings}};
        const auto drawn = both(*device, yard, lit_by, &*surroundings);
        if (!drawn) return;
        keep(drawn->device, "yard-about");
        const Apart all = apart(drawn->reference, drawn->device, false, 6);
        std::println("the yard lit by a picture of the surroundings: {} of {} pixels further than 6 levels from the reference ({:.2f}%), mean {:.3f}, worst {}", all.off, all.compared,
                     100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst);
        expect(eq(drawn->stats.about, 1u));
        expect(lt(static_cast<double>(all.off), 0.001 * static_cast<double>(all.compared)));
        expect(lt(all.mean, 0.1));
        // With a picture named and none loaded the frame is drawn as with no picture, and says so.
        const auto without = both(*device, yard, lit_by);
        if (!without) return;
        expect(eq(without->stats.about, 0u));
        // With the picture behind everything as well (`Environment::behind`): where nothing is drawn, the picture
        // along the pixel's own way, on the device as in the reference.
        mesh::Options and_behind = lit_by;
        and_behind.environment.behind = true;
        const auto whole = both(*device, yard, and_behind, &*surroundings);
        if (!whole) return;
        keep(whole->device, "yard-about-behind");
        const Apart with_behind = apart(whole->reference, whole->device, false, 6);
        std::size_t other_than_bare = 0;
        for (std::size_t byte = 0; byte + 3 < whole->reference.colour.size(); byte += 4)
            other_than_bare += std::abs(static_cast<int>(whole->reference.colour[byte + 2]) - static_cast<int>(drawn->reference.colour[byte + 2])) > 6;
        std::println("with the picture behind everything: {} of {} pixels further than 6 levels from the reference ({:.2f}%), mean {:.3f}, worst {}; {} pixels of the reference are other than without it", with_behind.off,
                     with_behind.compared, 100.0 * static_cast<double>(with_behind.off) / static_cast<double>(with_behind.compared), with_behind.mean, with_behind.worst, other_than_bare);
        expect(lt(static_cast<double>(with_behind.off), 0.001 * static_cast<double>(with_behind.compared)));
        expect(lt(with_behind.mean, 0.1));
        expect(gt(other_than_bare, std::size_t{1000}));
        // A ball of brushed steel before the yard: its highlight drawn out, what it mirrors of the picture asked
        // along its lobe 64 ways (mrender.mesh's `mirrored_drawn_out`), on the device as in the reference.
        Yard brushed(true, true);
        brushed.materials.push_back({.base = {0.9f, 0.9f, 0.92f}, .roughness = 0.3f, .metallic = 1, .anisotropy = 0.8f, .anisotropy_rotation = 0.3f});
        expect(brushed.world.add({.id = 50, .mesh = 2, .material = static_cast<std::uint32_t>(brushed.materials.size() - 1), .world = math::Transform{{1.2f, -0.1f, 2.0f}, {}, {0.8f, 0.8f, 0.8f}}.matrix(),
                                  .bounds = geom::bounds(brushed.made[2].mesh)})
                   .has_value());
        // And a ball of velvet: its sheen asks the picture along its own lobe (mrender.mesh's `sheen_about`).
        mesh::Material velvet{.base = {0.05f, 0.08f, 0.3f}, .roughness = 0.8f, .metallic = 0};
        velvet.sheen = {0.8f, 0.8f, 0.8f}, velvet.sheen_roughness = 0.4f;
        brushed.materials.push_back(velvet);
        expect(brushed.world.add({.id = 51, .mesh = 2, .material = static_cast<std::uint32_t>(brushed.materials.size() - 1), .world = math::Transform{{-1.6f, -0.1f, 1.6f}, {}, {0.8f, 0.8f, 0.8f}}.matrix(),
                                  .bounds = geom::bounds(brushed.made[2].mesh)})
                   .has_value());
        const auto steel = both(*device, brushed, lit_by, &*surroundings);
        if (!steel) return;
        keep(steel->device, "yard-about-brushed");
        std::vector<std::byte> steel_reference(steel->reference.colour.size());
        std::memcpy(steel_reference.data(), steel->reference.colour.data(), steel->reference.colour.size());
        keep(steel_reference, "yard-about-brushed-reference");
        const Apart with_steel = apart(steel->reference, steel->device, false, 6);
        std::size_t steel_seen = 0, steel_off = 0, velvet_seen = 0, velvet_off = 0;
        for (std::size_t pixel = 0; pixel < steel->reference.ids.size(); ++pixel) {
            const std::uint32_t is = steel->reference.ids[pixel].draw;
            if (is == mesh::none || steel->reference.draws[is].id < 50) continue;
            const bool of_steel = steel->reference.draws[is].id == 50;
            ++(of_steel ? steel_seen : velvet_seen);
            for (std::size_t channel = 0; channel < 3; ++channel)
                if (std::abs(static_cast<int>(steel->reference.colour[pixel * 4 + channel]) - std::to_integer<int>(steel->device[pixel * 4 + channel])) > 6) {
                    ++(of_steel ? steel_off : velvet_off);
                    break;
                }
        }
        std::println("with a ball of brushed steel and one of velvet: {} of {} pixels further than 6 levels from the reference, mean {:.3f}, worst {}; of the steel's {}, {}; of the velvet's {}, {}", with_steel.off,
                     with_steel.compared, with_steel.mean, with_steel.worst, steel_seen, steel_off, velvet_seen, velvet_off);
        expect(gt(steel_seen, std::size_t{2000})) << steel_seen;
        // Measured on an RTX 4080 and on lavapipe: 2 pixels elsewhere; of the ball's 3,662, 148 and 150 (4.0%) — on
        // the edges of its drawn-out rings, where the horizon's edge stretched over it moves a pixel with the
        // device's single precision in a way's direction (the reference chooses its ways in double).
        expect(gt(velvet_seen, std::size_t{2000})) << velvet_seen;
        expect(lt(static_cast<double>(with_steel.off - steel_off - velvet_off), 0.001 * static_cast<double>(with_steel.compared)));
        expect(lt(static_cast<double>(velvet_off), 0.005 * static_cast<double>(velvet_seen)));
        expect(lt(static_cast<double>(steel_off), 0.045 * static_cast<double>(steel_seen)));
    });
    // a lamp brighter than the display glows on the device as in the reference: the light kept before the curve, what is above it spread, then shown
    add(suite, "mesh.glow", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        Yard yard;
        yard.materials[4].emissive = {9.0f, 5.0f, 1.6f};
        const mesh::Bloom bloom{.threshold = 1, .radius = 6, .strength = 0.6f};
        scene::Extracted seen;
        scene::extract(yard.world, yard.view(), seen);
        mesh::Targets reference;
        reference.resize(static_cast<int>(width), static_cast<int>(height));
        mesh::Pass on_cpu;
        on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, {}}, reference, as_device({.shadows = false}));
        const std::vector<std::uint8_t> plain = reference.colour;
        mesh::Glow glow_on_cpu;
        const auto told = glow_on_cpu.show(reference.light, static_cast<int>(width), static_cast<int>(height), {.bloom = bloom}, reference.colour);

        auto pass = mesh::gpu::Pass::make(*device, false, true);
        if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return;
        if (!(expect(pass->load(yard.meshes).has_value()))) return;
        auto glow = mesh::gpu::Glow::make(*device);
        if (!(expect(glow.has_value()) << (glow ? "" : glow.error().message))) return;
        const auto of_light = [&](std::string_view label) {
            const auto made = device->create(rhi::TextureDesc{rhi::Format::rgba16_float, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, label});
            if (!(expect(made.has_value()) << (made ? "" : made.error().message))) return rhi::Texture{};
            return *made;
        };
        const rhi::Texture light = of_light("mesh.light"), one = of_light("mesh.glow.one"), other = of_light("mesh.glow.other");
        const auto colour = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mesh.colour"});
        const auto depth = device->create(rhi::TextureDesc{rhi::Format::d32_float, width, height, rhi::TextureUsage::depth_target, "mesh.depth"});
        if (!(expect(colour.has_value() && depth.has_value()))) return;
        const auto shown_with = [&](const mesh::Bloom& how, const mesh::Tone& tone = {}) {
            rhi::CommandList list;
            pass->record(list, yard.world, seen, yard.view(), yard.materials, light, *depth, width, height, {.shadows = false});
            glow->record(list, light, one, other, *colour, width, height, {.bloom = how, .tone = tone});
            const auto submitted = device->submit(list);
            if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return std::vector<std::byte>{};
            expect(device->wait(*submitted).has_value());
            auto pixels = device->read(*colour, rhi::Region{0, 0, width, height});
            if (!(expect(pixels.has_value()) << (pixels ? "" : pixels.error().message))) return std::vector<std::byte>{};
            return std::move(*pixels);
        };
        const std::vector<std::byte> glowing = shown_with(bloom), without = shown_with({});
        keep(glowing, "yard-glow");
        const Apart all = apart(reference, glowing, false, 6);
        mesh::Targets unspread = reference;
        unspread.colour = plain;
        const Apart bare = apart(unspread, without, false, 6);
        std::size_t lighter = 0, lighter_on_cpu = 0;
        for (std::size_t pixel = 0; pixel < plain.size() / 4; ++pixel) {
            lighter += std::to_integer<int>(glowing[pixel * 4]) > std::to_integer<int>(without[pixel * 4]) + 2;
            lighter_on_cpu += reference.colour[pixel * 4] > plain[pixel * 4] + 2;
        }
        std::println("the yard with a lamp of (9, 5, 1.6): {} pixels brighter than the display; lighter by its glow, {} on the device and {} in the reference; {} of {} pixels further than 6 levels from the reference ({:.2f}%), mean {:.3f}, worst {}; with no radius {} further",
                     told.bright, lighter, lighter_on_cpu, all.off, all.compared, 100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst, bare.off);
        expect(gt(told.bright, 20u));
        expect(gt(lighter, std::size_t{1000})) << "it shows about what is bright";
        expect(lt(lighter > lighter_on_cpu ? lighter - lighter_on_cpu : lighter_on_cpu - lighter, lighter_on_cpu / 50)) << "over as many pixels as in the reference";
        expect(lt(static_cast<double>(all.off), 0.001 * static_cast<double>(all.compared)));
        expect(lt(static_cast<double>(bare.off), 0.001 * static_cast<double>(bare.compared))) << "with no radius: the light through the curve, the plain pass's picture";
        // And through a tone: half the exposure, bent toward white — the reference's curve.
        const mesh::Tone tone{.exposure = 0.5f, .filmic = true};
        mesh::Targets toned = reference;
        static_cast<void>(glow_on_cpu.show(reference.light, static_cast<int>(width), static_cast<int>(height), {.bloom = bloom, .tone = tone}, toned.colour));
        const std::vector<std::byte> toned_on_device = shown_with(bloom, tone);
        keep(toned_on_device, "yard-glow-toned");
        const Apart with_tone = apart(toned, toned_on_device, false, 6);
        std::println("    through a tone: {} of {} pixels further than 6 levels, mean {:.3f}", with_tone.off, with_tone.compared, with_tone.mean);
        expect(lt(static_cast<double>(with_tone.off), 0.001 * static_cast<double>(with_tone.compared)));
        expect(toned.colour != reference.colour);
        // And through the neutral curve, at the exposure the lamp was made for.
        const mesh::Tone neutral{.neutral = true};
        mesh::Targets plainly = reference;
        static_cast<void>(glow_on_cpu.show(reference.light, static_cast<int>(width), static_cast<int>(height), {.bloom = bloom, .tone = neutral}, plainly.colour));
        const std::vector<std::byte> plainly_on_device = shown_with(bloom, neutral);
        keep(plainly_on_device, "yard-glow-neutral");
        const Apart with_neutral = apart(plainly, plainly_on_device, false, 6);
        std::println("    through the neutral curve: {} of {} pixels further than 6 levels, mean {:.3f}", with_neutral.off, with_neutral.compared, with_neutral.mean);
        expect(lt(static_cast<double>(with_neutral.off), 0.001 * static_cast<double>(with_neutral.compared)));
        expect(plainly.colour != reference.colour && plainly.colour != toned.colour);
        static_cast<void>(device->wait_idle());
        device->destroy(light), device->destroy(one), device->destroy(other), device->destroy(*colour), device->destroy(*depth);
    });
    // a lamp's and a spot's shadows by their maps are the reference's traced shadows: the same pixels dark, but for a line of them along a shadow's edge
    add(suite, "mesh.shadows.lamps", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        const Yard yard;
        scene::Extracted seen;
        scene::extract(yard.world, yard.view(), seen);
        mesh::Targets traced, lit;
        traced.resize(static_cast<int>(width), static_cast<int>(height)), lit.resize(static_cast<int>(width), static_cast<int>(height));
        mesh::Pass on_cpu;
        on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, yard.trees}, traced, as_device({.shadows = true}));
        on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, {}}, lit, as_device({.shadows = false}));

        auto pass = mesh::gpu::Pass::make(*device);
        if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return;
        if (!(expect(pass->load(yard.meshes).has_value()))) return;
        mesh::gpu::Shadows shadows{.size = 2048, .distance = 30, .lamp_size = 512, .lamps = 2};
        const auto target = [&](rhi::Format format, std::uint32_t across, std::uint32_t down, std::string_view label) {
            const auto made = device->create(rhi::TextureDesc{format, across, down, format == rhi::Format::d32_float ? rhi::TextureUsage::depth_target : rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, label});
            if (!(expect(made.has_value()) << (made ? "" : made.error().message))) return rhi::Texture{};
            return *made;
        };
        const rhi::Texture colour = target(rhi::Format::rgba8_unorm, width, height, "mesh.colour"), depth = target(rhi::Format::d32_float, width, height, "mesh.depth");
        shadows.map = target(rhi::Format::r32_float, shadows.size, shadows.size, "mesh.shadow"), shadows.depth = target(rhi::Format::d32_float, shadows.size, shadows.size, "mesh.shadow.depth");
        shadows.lamps_map = target(rhi::Format::r32_float, shadows.lamp_size * 6, shadows.lamp_size * shadows.lamps, "mesh.shadow.lamps");
        shadows.lamps_depth = target(rhi::Format::d32_float, shadows.lamp_size * 6, shadows.lamp_size * shadows.lamps, "mesh.shadow.lamps.depth");
        rhi::CommandList list;
        pass->record(list, yard.world, seen, yard.view(), yard.materials, colour, depth, width, height, {.shadows = true}, &shadows);
        const auto submitted = device->submit(list);
        if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return;
        expect(device->wait(*submitted).has_value());
        const auto pixels = device->read(colour, rhi::Region{0, 0, width, height});
        if (!(expect(pixels.has_value()) << (pixels ? "" : pixels.error().message))) return;
        keep(*pixels, "yard-shadows-lamps");
        expect(eq(pass->last().lamps_shadowed, 2u)) << "the lamp and the spot";
        std::size_t traced_dark = 0, device_dark = 0, both_dark = 0;
        for (std::size_t pixel = 0; pixel < traced.ids.size(); ++pixel) {
            const auto level = [&](std::span<const std::uint8_t> from) { return from[pixel * 4] + from[pixel * 4 + 1] + from[pixel * 4 + 2]; };
            const int unshadowed = level(lit.colour);
            const int on_device = std::to_integer<int>((*pixels)[pixel * 4]) + std::to_integer<int>((*pixels)[pixel * 4 + 1]) + std::to_integer<int>((*pixels)[pixel * 4 + 2]);
            const bool dark_traced = level(traced.colour) < unshadowed - 12, dark_device = on_device < unshadowed - 12;
            traced_dark += dark_traced, device_dark += dark_device, both_dark += dark_traced && dark_device;
        }
        const Apart all = apart(traced, *pixels, false, 6);
        std::println("the sun's, a lamp's and a spot's shadows (six views of {}² a lamp, {} drawn): {} pixels dark in the reference, {} on the device, {} in both; {} of {} pixels further than 6 levels ({:.2f}%), mean {:.3f}",
                     shadows.lamp_size, pass->last().lamp_views, traced_dark, device_dark, both_dark, all.off, all.compared, 100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean);
        expect(gt(traced_dark, std::size_t{2000}));
        expect(gt(static_cast<double>(both_dark), 0.97 * static_cast<double>(traced_dark))) << "what the reference shadows, the device shadows";
        expect(gt(static_cast<double>(both_dark), 0.93 * static_cast<double>(device_dark))) << "and little else";
        expect(lt(static_cast<double>(all.off), 0.002 * static_cast<double>(all.compared)));
        expect(lt(pass->last().lamp_views, 12u)) << "a spot's views are only those its cone looks into";
        // A light's view is drawn only the clusters it can hold — and no texel of a map changes, nor a byte of
        // the picture: the same as every cluster drawn into every view.
        const mesh::gpu::Stats kept = pass->last();
        const auto sun_map = device->read(shadows.map, rhi::Region{0, 0, shadows.size, shadows.size});
        const auto lamps_map = device->read(shadows.lamps_map, rhi::Region{0, 0, shadows.lamp_size * 6, shadows.lamp_size * shadows.lamps});
        rhi::CommandList again;
        pass->record(again, yard.world, seen, yard.view(), yard.materials, colour, depth, width, height, {.cull_clusters = false, .shadows = true}, &shadows);
        const auto resubmitted = device->submit(again);
        if (!(expect(resubmitted.has_value()) << (resubmitted ? "" : resubmitted.error().message))) return;
        expect(device->wait(*resubmitted).has_value());
        const mesh::gpu::Stats whole = pass->last();
        const auto whole_pixels = device->read(colour, rhi::Region{0, 0, width, height});
        const auto whole_sun = device->read(shadows.map, rhi::Region{0, 0, shadows.size, shadows.size});
        const auto whole_lamps = device->read(shadows.lamps_map, rhi::Region{0, 0, shadows.lamp_size * 6, shadows.lamp_size * shadows.lamps});
        if (!(expect(sun_map.has_value() && lamps_map.has_value() && whole_pixels.has_value() && whole_sun.has_value() && whole_lamps.has_value()) << "the maps and the picture are read back")) return;
        std::println("    the lights' views: {} clusters looked at, {} outside their view; {} triangles in {} draw calls, where every cluster is {} in {}", kept.shadow_clusters,
                     kept.shadow_clusters_outside, kept.shadow_triangles, kept.shadow_runs, whole.shadow_triangles, whole.shadow_runs);
        expect(*sun_map == *whole_sun) << "the sun's map, texel for texel";
        expect(*lamps_map == *whole_lamps) << "the lamps' map, texel for texel";
        expect(*pixels == *whole_pixels) << "the picture, byte for byte";
        expect(eq(kept.shadow_clusters, whole.shadow_clusters) && eq(whole.shadow_clusters_outside, 0u));
        expect(gt(kept.shadow_clusters_outside, 0u) && lt(kept.shadow_triangles, whole.shadow_triangles)) << "a face of a lamp's six sees a sixth of what is around it";
        static_cast<void>(device->wait_idle());
        device->destroy(colour), device->destroy(depth), device->destroy(shadows.map), device->destroy(shadows.depth), device->destroy(shadows.lamps_map), device->destroy(shadows.lamps_depth);
    });
    // the yard's shadows by rays on the device are the reference's: a sun's, a lamp's, a spot's — points, and balls of light
    add(suite, "mesh.rays.shadows", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        for (const float radius : {0.0f, 0.35f}) {
            Yard yard;
            for (const std::uint32_t light : {2u, 3u}) {
                auto sized = *yard.world.find_light(light);
                sized.radius = radius;
                expect(yard.world.set(sized).has_value());
            }
            const auto drawn = traced_both(*device, yard, {.shadows = true});
            if (!drawn) return;
            if (drawn->stats.untraced) {
                std::println("the device's shaders walk no trees: the maps draw its shadows");
                return;
            }
            keep(drawn->device, radius > 0 ? "rays-shadows-balls" : "rays-shadows");
            expect(eq(drawn->stats.traced, 4u)) << "the floor, the box, the ball, the post";
            const Apart all = apart(drawn->reference, drawn->device, false, 6);
            const Blocks8 blocks = blocks_apart(drawn->reference, drawn->device);
            std::println("shadows by rays, lamps of radius {}: {} of {} pixels further than 6 levels ({:.3f}%), mean {:.3f}, worst {}; blocks of 8 further than 2 levels {}, the furthest {:.2f}", radius, all.off,
                         all.compared, 100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst, blocks.off, blocks.worst);
            expect(lt(static_cast<double>(all.off), 0.002 * static_cast<double>(all.compared)));
            expect(lt(all.mean, 0.15));
        }
    });
    // what smooth surfaces show of the rest, by rays: the quay at night, wet
    add(suite, "mesh.rays.reflections", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        const Yard yard(Yard::AtNight{});
        const auto drawn = traced_both(*device, yard, {.shadows = true, .reflection_rays = 2});
        const auto without = traced_both(*device, yard, {.shadows = true});
        if (!drawn || !without) return;
        if (drawn->stats.untraced) {
            std::println("the device's shaders walk no trees: nothing is mirrored");
            return;
        }
        keep(drawn->device, "rays-reflections");
        const Apart all = apart(drawn->reference, drawn->device, false, 6);
        const Blocks8 blocks = blocks_apart(drawn->reference, drawn->device);
        const Apart shown = apart(drawn->device, without->device, 6);
        std::println("reflections by rays: {} of {} pixels further than 6 levels ({:.3f}%), mean {:.3f}, worst {}; blocks of 8 further than 2 levels {} of {}, the furthest {:.2f}; {} pixels other than without them", all.off,
                     all.compared, 100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst, blocks.off, blocks.compared, blocks.worst, shown.off);
        expect(gt(shown.off, std::size_t{200})) << "something is mirrored";
        expect(lt(static_cast<double>(all.off), 0.005 * static_cast<double>(all.compared)));
        expect(lt(static_cast<double>(blocks.off), 0.005 * static_cast<double>(blocks.compared)));
    });
    // by rays depth is laid before the pass, so that what is hidden is not shaded: the picture is the one the pass makes
    // alone — of two surfaces in one place the one drawn first, and nothing hidden by a surface the pass leaves out
    add(suite, "mesh.rays.hidden", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        const std::array<geom::ClusteredMesh, 2> made{*geom::clustered(geom::sheet(6, 4, 4, 4)), *geom::clustered(geom::sheet(1.4f, 1.4f, 2, 2))};
        const std::array<const geom::ClusteredMesh*, 2> meshes{&made[0], &made[1]};
        const std::array<geom::Bvh, 2> grown{geom::bvh_of(made[0].mesh), geom::bvh_of(made[1].mesh)};
        const std::array<const geom::Bvh*, 2> trees{&grown[0], &grown[1]};
        const std::array<mesh::Material, 5> materials{{{.base = {0.8f, 0.05f, 0.05f}, .unlit = true},
                                                       {.base = {0.05f, 0.8f, 0.05f}, .unlit = true},
                                                       {.base = {0.05f, 0.05f, 0.8f}, .unlit = true},
                                                       {.base = {0.8f, 0.8f, 0.05f}, .opacity = 0.3f, .cutout = 0.5f, .unlit = true},
                                                       {.base = {0.5f, 0.5f, 0.5f}, .roughness = 0.2f}}};
        scene::Scene world;
        const auto put = [&](scene::Id id, std::uint32_t which, std::uint32_t material, const math::Mat4& where) {
            expect(world.add({.id = id, .mesh = which, .material = material, .world = where, .bounds = geom::bounds(made[which].mesh)}).has_value());
        };
        put(1, 0, 0, math::Mat4{});  // the floor, red
        put(2, 0, 1, math::Mat4{});  // green in the same place
        put(3, 1, 2, math::translation({-1.8f, 1, 0}) * math::rotation(math::Quat::about({1, 0, 0}, 3.14159265f)));  // turned away
        put(4, 1, 3, math::translation({1.8f, 1, 0}));  // cut out, all of it
        put(5, 1, 4, math::translation({0, 0.8f, 0}) * math::rotation(math::Quat::about({1, 0, 0}, 0.6f)));  // a tilted pane, lit
        expect(world.add(scene::Light{.id = 1, .intensity = 1, .toward = {-0.3f, -1, -0.4f}}).has_value());
        const scene::View view{.view = math::look_at({0, 5, 0.001f}, {0, 0, 0}, {0, 0, -1}), .projection = math::perspective(0.8f, static_cast<float>(width) / height, 0.5f, 100.0f)};
        scene::Extracted seen;
        scene::extract(world, view, seen);
        for (const std::uint32_t samples : {1u, 4u}) {
            const mesh::Options options{.shadows = true, .samples = samples};
            mesh::Targets reference;
            reference.resize(static_cast<int>(width), static_cast<int>(height));
            mesh::Pass on_cpu;
            on_cpu.draw(world, seen, view, {meshes, materials, trees}, reference, as_device(options));
            auto pass = mesh::gpu::Pass::make(*device, false, false, samples);
            if (!(expect(pass.has_value() && pass->load(meshes).has_value()) << "a pass, its meshes loaded")) return;
            for (std::uint32_t which = 0; which < meshes.size(); ++which) expect(pass->cast(which, grown[which], *meshes[which]).has_value());
            rhi::CommandList list;
            const auto pixels = finished(*device, *pass, list, world, seen, view, materials, options);
            if (!pixels) return;
            if (pass->last().untraced) {
                std::println("the device's shaders walk no trees: nothing is laid before the pass");
                return;
            }
            keep(*pixels, samples > 1 ? "rays-hidden-looks" : "rays-hidden");
            const Apart all = apart(reference, *pixels, false, 6);
            std::println("hidden surfaces by rays, {} looks a pixel: {} of {} pixels further than 6 levels, worst {}", samples, all.off, all.compared, all.worst);
            expect(lt(static_cast<double>(all.off), 0.002 * static_cast<double>(all.compared)));
            // The floor red where nothing is over it, and where what is over it is not drawn.
            for (const auto [x, y] : {std::pair{240u, 250u}, std::pair{96u, 135u}, std::pair{384u, 135u}}) {
                const std::size_t at = (static_cast<std::size_t>(y) * width + x) * 4;
                expect(std::to_integer<int>((*pixels)[at]) > 150 && std::to_integer<int>((*pixels)[at + 1]) < 100) << "red at " << x << ", " << y;
            }
        }
    });
    // a shutter's instants share a ball's places and the reflections' rays between them: eight of a room that stands still,
    // added, are what one picture of it is; and the device draws an instant of eight as the reference does
    add(suite, "mesh.instants", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        const auto level = [](float linear) { return math::color::byte_of_linear(linear); };
        // The reference's light of `yard` under `options`, the mean of `pictures` of them.
        const auto light_of = [](const Yard& yard, mesh::Options options, std::uint32_t pictures) {
            scene::Extracted seen;
            scene::extract(yard.world, yard.view(), seen);
            mesh::Targets targets;
            targets.resize(static_cast<int>(width), static_cast<int>(height));
            mesh::Pass on_cpu;
            std::vector<math::Vec3> sum(static_cast<std::size_t>(width) * height, math::Vec3{0, 0, 0});
            for (std::uint32_t instant = 0; instant < pictures; ++instant) {
                if (pictures > 1) options.instant = instant, options.instants = pictures;
                on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, yard.trees}, targets, as_device(options));
                for (std::size_t pixel = 0; pixel < sum.size(); ++pixel) sum[pixel] = sum[pixel] + targets.light[pixel] * (1.0f / static_cast<float>(pictures));
            }
            return sum;
        };
        const auto compared = [&](std::string_view what, const Yard& yard, const mesh::Options& one, const mesh::Options& each) {
            const std::vector<math::Vec3> alone = light_of(yard, one, 1), added = light_of(yard, each, 8);
            mesh::Targets single;
            single.resize(static_cast<int>(width), static_cast<int>(height));
            std::vector<std::byte> shown(alone.size() * 4);
            for (std::size_t pixel = 0; pixel < alone.size(); ++pixel) {
                const std::array<float, 3> was{alone[pixel].x, alone[pixel].y, alone[pixel].z}, now{added[pixel].x, added[pixel].y, added[pixel].z};
                for (std::size_t channel = 0; channel < 3; ++channel) single.colour[pixel * 4 + channel] = level(was[channel]), shown[pixel * 4 + channel] = std::byte{level(now[channel])};
            }
            const Apart all = apart(single, shown, false, 6);
            const Blocks8 blocks = blocks_apart(single, shown);
            std::println("{}: eight instants added against one picture: {} of {} pixels further than 6 levels, mean {:.3f}, worst {}; the furthest block of 8 {:.2f}", what, all.off, all.compared, all.mean, all.worst, blocks.worst);
            expect(lt(all.mean, 1.0)) << what;
            expect(blocks.worst <= 2.0) << what;
        };
        Yard yard;
        for (const std::uint32_t light : {2u, 3u}) {
            auto sized = *yard.world.find_light(light);
            sized.radius = 0.35f;
            expect(yard.world.set(sized).has_value());
        }
        compared("soft shadows", yard, {.shadows = true}, {.shadows = true});
        // (One ray an instant: together the eight the one picture sends.)
        const Yard wet(Yard::AtNight{});
        compared("reflections", wet, {.shadows = false, .reflection_rays = 8}, {.shadows = false, .reflection_rays = 1});
        const auto drawn = traced_both(*device, yard, {.shadows = true, .instant = 3, .instants = 8});
        if (!drawn) return;
        if (drawn->stats.untraced) {
            std::println("the device's shaders walk no trees: the maps draw its shadows");
            return;
        }
        const Apart all = apart(drawn->reference, drawn->device, false, 6);
        const Blocks8 blocks = blocks_apart(drawn->reference, drawn->device);
        std::println("an instant of eight on the device: {} of {} pixels further than 6 levels from the reference ({:.3f}%), mean {:.3f}, worst {}; the furthest block of 8 {:.2f}", all.off, all.compared,
                     100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst, blocks.worst);
        expect(lt(static_cast<double>(all.off), 0.002 * static_cast<double>(all.compared)));
        expect(lt(all.mean, 0.15));
        expect(blocks.worst <= 2.0);
    });
    // one pass that takes four looks, drawing one, then four, then one: each the reference's at as many; with shadows by
    // rays, where a pixel an outline crosses must still be worked out on the triangle (a box's foot on the floor)
    add(suite, "mesh.looks.turns", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        const Yard yard;
        auto pass = mesh::gpu::Pass::make(*device, false, false, 4);
        if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return;
        if (!(expect(pass->load(yard.meshes).has_value()))) return;
        for (std::uint32_t which = 0; which < yard.meshes.size(); ++which) expect(pass->cast(which, yard.grown[which], *yard.meshes[which]).has_value());
        scene::Extracted seen;
        scene::extract(yard.world, yard.view(), seen);
        std::vector<std::byte> first;
        for (const std::uint32_t looks : {1u, 4u, 1u}) {
            if (looks > pass->samples()) continue;
            const mesh::Options options{.shadows = true, .samples = looks};
            mesh::Targets reference;
            reference.resize(static_cast<int>(width), static_cast<int>(height));
            mesh::Pass on_cpu;
            on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, yard.trees}, reference, as_device(options));
            rhi::CommandList list;
            const auto pixels = finished(*device, *pass, list, yard.world, seen, yard.view(), yard.materials, options);
            if (!pixels) return;
            if (pass->last().untraced) {
                std::println("the device's shaders walk no trees: not run");
                return;
            }
            Between between;
            take_in(between, reference.colour);
            const float step = std::ldexp(1.0f, -static_cast<int>(device_subpixel_bits));
            for (const math::Vec2 aside : {math::Vec2{step, 0}, math::Vec2{-step, 0}, math::Vec2{0, step}, math::Vec2{0, -step}}) {
                mesh::Options moved = as_device(options);
                moved.jitter = aside;
                mesh::Targets other;
                other.resize(static_cast<int>(width), static_cast<int>(height));
                on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, yard.trees}, other, moved);
                take_in(between, other.colour);
            }
            const Apart all = apart(reference, *pixels, false, 6);
            const Blocks8 blocks = blocks_apart(reference, *pixels);
            std::println("{} looks of a pass that takes four: {} of {} pixels further than 6 levels from the reference ({:.3f}%), mean {:.3f}, worst {}; the furthest block of 8 {:.2f}", looks, all.off, all.compared,
                         100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst, blocks.worst);
            keep(*pixels, std::format("turns-{}", looks));
            if (looks == 4) keep(std::as_bytes(std::span(reference.colour)), "turns-4-reference");
            const std::size_t beyond = outside(between, *pixels, 6);
            std::println("    {} of them further than 6 levels from it with every corner a step of the device's aside (1/{} of a pixel)", beyond, 1u << device_subpixel_bits);
            expect(lt(blocks.worst, 3.0)) << looks << "looks, the block at" << blocks.left << blocks.top;
            // (A pixel an outline crosses, worked out beside its triangle, is in the box's shadow under the floor it stands
            // on: a row of them, 75 pixels on the RTX 4080 before the shading was held to the triangle.)
            expect(lt(static_cast<double>(beyond), 0.0004 * static_cast<double>(all.compared))) << looks;
            expect(lt(all.mean, 0.1)) << looks;
            if (looks != 1) continue;
            if (first.empty()) first = *pixels;
            else expect(*pixels == first) << "one look after four: the bytes of one look before";
        }
    });
    // the harbour at night on the device is the reference's: lamps' and a spot's shadows by maps for its traced ones, the wet quay, fog, the lamps' glow
    add(suite, "mesh.harbour", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        const Yard harbour{Yard::AtNight{}};
        const mesh::Options night{.background = {0.004f, 0.005f, 0.01f}, .ambient = {0.006f, 0.007f, 0.012f}, .shadows = true, .fog = {.colour = {0.02f, 0.026f, 0.04f}, .density = 0.045f, .base = -1, .falloff = 0.35f},
                                  .environment = {.on = true, .above = {0.01f, 0.014f, 0.03f}, .level = {0.035f, 0.04f, 0.06f}, .below = {0.004f, 0.004f, 0.005f}}};
        const mesh::Bloom bloom{.threshold = 1, .radius = 7, .strength = 0.6f};
        scene::Extracted seen;
        scene::extract(harbour.world, harbour.view(), seen);
        mesh::Targets reference;
        reference.resize(static_cast<int>(width), static_cast<int>(height));
        mesh::Pass on_cpu;
        on_cpu.draw(harbour.world, seen, harbour.view(), {harbour.meshes, harbour.materials, harbour.trees}, reference, as_device(night));
        mesh::Glow glow_on_cpu;
        static_cast<void>(glow_on_cpu.show(reference.light, static_cast<int>(width), static_cast<int>(height), {.bloom = bloom}, reference.colour));

        auto pass = mesh::gpu::Pass::make(*device, false, true);
        if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return;
        if (!(expect(pass->load(harbour.meshes).has_value()))) return;
        auto glow = mesh::gpu::Glow::make(*device);
        if (!(expect(glow.has_value()) << (glow ? "" : glow.error().message))) return;
        mesh::gpu::Shadows shadows{.size = 2048, .distance = 40, .lamp_size = 512, .lamps = 4};
        const auto target = [&](rhi::Format format, std::uint32_t across, std::uint32_t down, std::string_view label) {
            const auto made = device->create(rhi::TextureDesc{format, across, down, format == rhi::Format::d32_float ? rhi::TextureUsage::depth_target : rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, label});
            if (!(expect(made.has_value()) << (made ? "" : made.error().message))) return rhi::Texture{};
            return *made;
        };
        const rhi::Texture colour = target(rhi::Format::rgba8_unorm, width, height, "mesh.colour"), depth = target(rhi::Format::d32_float, width, height, "mesh.depth");
        const rhi::Texture light = target(rhi::Format::rgba16_float, width, height, "mesh.light"), one = target(rhi::Format::rgba16_float, width, height, "mesh.glow.one"),
                           other = target(rhi::Format::rgba16_float, width, height, "mesh.glow.other");
        shadows.map = target(rhi::Format::r32_float, shadows.size, shadows.size, "mesh.shadow"), shadows.depth = target(rhi::Format::d32_float, shadows.size, shadows.size, "mesh.shadow.depth");
        shadows.lamps_map = target(rhi::Format::r32_float, shadows.lamp_size * 6, shadows.lamp_size * shadows.lamps, "mesh.shadow.lamps");
        shadows.lamps_depth = target(rhi::Format::d32_float, shadows.lamp_size * 6, shadows.lamp_size * shadows.lamps, "mesh.shadow.lamps.depth");
        rhi::CommandList list;
        pass->record(list, harbour.world, seen, harbour.view(), harbour.materials, light, depth, width, height, night, &shadows);
        glow->record(list, light, one, other, colour, width, height, {.bloom = bloom});
        const auto submitted = device->submit(list);
        if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return;
        expect(device->wait(*submitted).has_value());
        const auto pixels = device->read(colour, rhi::Region{0, 0, width, height});
        if (!(expect(pixels.has_value()) << (pixels ? "" : pixels.error().message))) return;
        keep(*pixels, "harbour");
        const Apart all = apart(reference, *pixels, false, 6);
        const mesh::gpu::Stats& stats = pass->last();
        std::println("the harbour on {}: {} draws, {} lights, {} lamps and spots with shadows in {} views, {} casters in the moon's map; {} of {} pixels further than 6 levels from the reference ({:.2f}%), mean {:.3f}, worst {}",
                     device->caps().device, stats.draws, stats.lamps, stats.lamps_shadowed, stats.lamp_views, stats.casters, all.off, all.compared, 100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst);
        expect(eq(stats.lamps, 5u) && eq(stats.lamps_shadowed, 4u) && eq(stats.missing, 0u));
        expect(lt(static_cast<double>(all.off), 0.004 * static_cast<double>(all.compared)));
        static_cast<void>(device->wait_idle());
        for (const rhi::Texture made : {colour, depth, light, one, other, shadows.map, shadows.depth, shadows.lamps_map, shadows.lamps_depth}) device->destroy(made);
    });
    // lamps that are balls are mirrored as the balls they show, on the device as by the reference: the harbour with its
    // lamps given their size and light and its quay all but a mirror; no shadows (the device casts them from the lamps'
    // middles)
    add(suite, "mesh.balls", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        Yard harbour{Yard::AtNight{}};
        const std::vector<scene::Light> lamps(harbour.world.lights().begin(), harbour.world.lights().end());
        std::uint32_t balls = 0;
        for (scene::Light lamp : lamps)
            if (lamp.kind != scene::LightKind::sun) {
                lamp.radius = 0.18f, lamp.radiance = lamp.colour * 6.0f, ++balls;
                expect(harbour.world.set(lamp).has_value());
            }
        harbour.materials[4].roughness = 0.1f;
        const mesh::Options night{.background = {0.004f, 0.005f, 0.01f}, .ambient = {0.006f, 0.007f, 0.012f}};
        const auto drawn = both(*device, harbour, night);
        if (!drawn) return;
        keep(drawn->device, "balls");
        const Apart all = apart(drawn->reference, drawn->device, false, 6);
        std::println("the harbour with {} lamps that are balls on {}: {} of {} pixels further than 6 levels from the reference ({:.2f}%), mean {:.3f}, worst {}", balls, device->caps().device, all.off, all.compared,
                     100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst);
        expect(gt(balls, 0u));
        expect(lt(static_cast<double>(all.off), 0.004 * static_cast<double>(all.compared)));
    });
    // frames gathered over time on the device are the reference's: sixteen frames each sampled a little aside, then the box moved a long way in one — the picture the reference's resolve gives, kept from frame to frame by the graph's histories
    add(suite, "mesh.temporal", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        Yard yard;
        mesh::Pass on_cpu;
        mesh::Temporal gathered_on_cpu;
        mesh::Targets reference;
        reference.resize(static_cast<int>(width), static_cast<int>(height));
        std::vector<std::uint8_t> resolved;

        auto pass = mesh::gpu::Pass::make(*device, false, true);
        if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return;
        if (!(expect(pass->load(yard.meshes).has_value()))) return;
        auto temporal = mesh::gpu::Temporal::make(*device);
        auto glow = mesh::gpu::Glow::make(*device);
        if (!(expect(temporal.has_value() && glow.has_value()) << (temporal ? "" : temporal.error().message))) return;
        const auto colour = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mesh.colour"});
        if (!(expect(colour.has_value()))) return;
        {
            mrender::TexturePool pool(*device);
            const auto sampled_target = rhi::TextureUsage::color_target | rhi::TextureUsage::sampled;
            const mrender::TextureNeed of_light{width, height, rhi::Format::rgba16_float, sampled_target}, of_who{width, height, rhi::Format::r32_float, sampled_target},
                of_depth{width, height, rhi::Format::d32_float, rhi::TextureUsage::depth_target};
            std::uint32_t last_past = 0;
            // One frame on both: the reference's draw and resolve; the device's four passes in a graph.
            const auto frame = [&](std::uint32_t number) {
                const mesh::Options options{.shadows = false, .jitter = mesh::jitter_of(number)};
                scene::Extracted seen;
                scene::extract(yard.world, yard.view(), seen);
                on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, {}}, reference, as_device(options));
                const mesh::Temporal::Told told = gathered_on_cpu.resolve(reference, resolved);

                pool.begin_frame();
                mrender::Graph graph(pool);
                const auto light = graph.transient(of_light, "light"), velocity = graph.transient(of_light, "velocity"), depth = graph.transient(of_depth, "depth");
                const auto who = graph.history("mesh.who", of_who, "who"), gathered = graph.history("mesh.gathered", of_light, "gathered");
                if (!(expect(light.has_value() && velocity.has_value() && depth.has_value() && who.has_value() && gathered.has_value()))) return mesh::Temporal::Told{};
                const bool begun = who->past == 1 && gathered->past == 1;
                last_past = gathered->past;
                graph.pass({.name = "mesh.light", .writes = {*light, *depth}},
                           [&](rhi::CommandList& list) { pass->record(list, yard.world, seen, yard.view(), yard.materials, *light, *depth, width, height, options); });
                // Who and how far, of one drawing of the scene where the device has two colour targets a pass.
                graph.pass({.name = "mesh.velocity-who", .writes = {*velocity, who->now, *depth}}, [&](rhi::CommandList& list) {
                    pass->record_velocity_and_who(list, yard.world, seen, yard.view(), *velocity, who->now, *depth, width, height, options);
                });
                std::vector<rhi::Texture> reads{*light, *velocity, who->now};
                if (begun) reads.push_back(who->before), reads.push_back(gathered->before);
                graph.pass({.name = "mesh.resolve", .reads = reads, .writes = {gathered->now}},
                           [&](rhi::CommandList& list) { temporal->record(list, *light, *velocity, who->now, who->before, gathered->before, gathered->now, width, height, begun); });
                graph.pass({.name = "mesh.show", .reads = {gathered->now}, .writes = {*colour}},
                           [&](rhi::CommandList& list) { glow->record(list, gathered->now, *light, *velocity, *colour, width, height, {}); });
                rhi::CommandList list;
                const auto report = graph.record(list, {&*colour, 1});
                if (!(expect(report.has_value()) << (report ? "" : report.error().front().text))) return mesh::Temporal::Told{};
                expect(eq(report->recorded, std::size_t{4}) && eq(report->histories, std::size_t{2}));
                const auto submitted = device->submit(list);
                if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return mesh::Temporal::Told{};
                expect(device->wait(*submitted).has_value());
                return told;
            };
            const auto compared = [&](std::string_view name) {
                auto pixels = device->read(*colour, rhi::Region{0, 0, width, height});
                if (!(expect(pixels.has_value()) << (pixels ? "" : pixels.error().message))) return Apart{};
                keep(*pixels, name);
                mesh::Targets shown = reference;
                shown.colour = resolved;
                return apart(shown, *pixels, false, 6);
            };
            mesh::Temporal::Told told;
            for (std::uint32_t number = 0; number < 16; ++number) told = frame(number);
            expect(eq(last_past, 1u)) << "each frame reads the last frame's";
            const Apart still = compared("yard-gathered");
            std::println("16 frames gathered ({} pixels carried in the last): {} of {} pixels further than 6 levels from the reference's resolve ({:.2f}%), mean {:.3f}, worst {}", told.carried, still.off,
                         still.compared, 100.0 * static_cast<double>(still.off) / static_cast<double>(still.compared), still.mean, still.worst);
            expect(lt(static_cast<double>(still.off), 0.001 * static_cast<double>(still.compared)));
            // The box goes a long way to the left in one frame: where it was is the floor again at once.
            const math::Mat4 was = yard.world.find(10)->world;
            expect(yard.world.move(10, math::translation({-1.5f, 0, 0}) * was).has_value());
            told = frame(16);
            const Apart moved = compared("yard-gathered-moved");
            std::println("    the box moved: the reference carried {} pixels, {} were another thing's; {} of {} pixels further than 6 levels ({:.2f}%), mean {:.3f}", told.carried, told.another, moved.off,
                         moved.compared, 100.0 * static_cast<double>(moved.off) / static_cast<double>(moved.compared), moved.mean);
            expect(gt(told.another, 500u));
            expect(lt(static_cast<double>(moved.off), 0.001 * static_cast<double>(moved.compared)));
            std::println("    the pool: {} textures made in 17 frames, {} histories", pool.made(), pool.histories());
            expect(eq(pool.made(), std::size_t{7})) << "three of a frame and two histories of two: made once";
            static_cast<void>(device->wait_idle());
        }
        device->destroy(*colour);
    });
    // who drew a pixel and how far it moved, of one drawing of the scene: the same two pictures, byte for byte, as a pass each gives — after a still frame and after the box has moved
    add(suite, "mesh.velocity-who", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        Yard yard(true);
        auto together = mesh::gpu::Pass::make(*device, false, true), apart = mesh::gpu::Pass::make(*device, false, true);
        if (!(expect(together.has_value() && apart.has_value()) << (together ? "" : together.error().message))) return;
        if (!(expect(together->load(yard.meshes).has_value() && apart->load(yard.meshes).has_value()))) return;
        const auto sampled_target = rhi::TextureUsage::color_target | rhi::TextureUsage::sampled;
        std::array<rhi::Texture, 5> made{};
        const std::array<rhi::TextureDesc, 5> wanted{rhi::TextureDesc{rhi::Format::rgba16_float, width, height, sampled_target, "velocity.together"},
                                                     rhi::TextureDesc{rhi::Format::r32_float, width, height, sampled_target, "who.together"},
                                                     rhi::TextureDesc{rhi::Format::rgba16_float, width, height, sampled_target, "velocity.apart"},
                                                     rhi::TextureDesc{rhi::Format::r32_float, width, height, sampled_target, "who.apart"},
                                                     rhi::TextureDesc{rhi::Format::d32_float, width, height, rhi::TextureUsage::depth_target, "depth"}};
        bool all = true;
        for (std::size_t index = 0; index < made.size(); ++index) {
            const auto one = device->create(wanted[index]);
            all = all && one.has_value();
            if (one) made[index] = *one;
        }
        if (expect(all)) {
            std::size_t moving = 0, named = 0;
            for (std::uint32_t number = 0; number < 3; ++number) {
                // The third frame: the box has gone to the left, and the view is aside by its jitter.
                if (number == 2) {
                    const math::Mat4 was = yard.world.find(10)->world;
                    expect(yard.world.move(10, math::translation({-0.4f, 0, 0}) * was).has_value());
                }
                const mesh::Options options{.shadows = false, .jitter = mesh::jitter_of(number)};
                scene::Extracted seen;
                scene::extract(yard.world, yard.view(), seen);
                rhi::CommandList list;
                together->record_velocity_and_who(list, yard.world, seen, yard.view(), made[0], made[1], made[4], width, height, options);
                apart->record_who(list, yard.world, seen, yard.view(), made[3], made[4], width, height, options);
                apart->record_velocity(list, yard.world, seen, yard.view(), made[2], made[4], width, height, options);
                const auto submitted = device->submit(list);
                if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) break;
                expect(device->wait(*submitted).has_value());
                const auto velocity_one = device->read(made[0], rhi::Region{0, 0, width, height}), velocity_two = device->read(made[2], rhi::Region{0, 0, width, height});
                const auto who_one = device->read(made[1], rhi::Region{0, 0, width, height}), who_two = device->read(made[3], rhi::Region{0, 0, width, height});
                if (!(expect(velocity_one.has_value() && velocity_two.has_value() && who_one.has_value() && who_two.has_value()))) break;
                std::size_t velocity_differs = 0, who_differs = 0;
                for (std::size_t at = 0; at < velocity_one->size(); ++at) velocity_differs += (*velocity_one)[at] != (*velocity_two)[at];
                for (std::size_t at = 0; at < who_one->size(); ++at) who_differs += (*who_one)[at] != (*who_two)[at];
                expect(eq(velocity_differs, std::size_t{0}) && eq(who_differs, std::size_t{0})) << std::format("frame {}: {} bytes of the velocity and {} of who differ", number, velocity_differs, who_differs);
                if (number == 2) {
                    // The pictures say something: pixels that moved (a half float's x that is not 0), pixels someone drew.
                    for (std::size_t pixel = 0; pixel < static_cast<std::size_t>(width) * height; ++pixel) {
                        std::uint16_t across = 0;
                        float         who = 0;
                        std::memcpy(&across, velocity_one->data() + pixel * 8, 2);
                        std::memcpy(&who, who_one->data() + pixel * 4, 4);
                        moving += (across & 0x7fffu) != 0;
                        named += who > 0;
                    }
                }
            }
            std::println("    who and how far of one drawing ({} colour targets a pass): the same bytes as a pass each over three frames; {} pixels moved in the third, {} drawn by someone",
                         device->caps().max_color_targets, moving, named);
            expect(gt(moving, std::size_t{100}) && gt(named, std::size_t{1000}));
        }
        static_cast<void>(device->wait_idle());
        for (const rhi::Texture texture : made)
            if (texture) device->destroy(texture);
    });
    // how open a place is, on the device: rays stepped through what the eye sees darken the yard where the reference's rays through the scene do — under the ball, by the box and the post
    add(suite, "mesh.open", [](Rig& rig) {
        Yard yard(true);
        const auto found = opened_against(rig, yard, {}, 1.5f, "yard-open");
        if (!found) return;
        // Measured on lavapipe: the reference darkens a block by 1.69 levels on the whole and the device by 1.45 (it
        // knows what the eye sees: the far side of the ball shuts nothing); a block is 0.27 levels from the
        // reference with it and 1.69 without, the worst 5.3; all 65 blocks the reference darkens, the device darkens.
        expect(gt(found->dark_blocks, 40)) << "under the ball, by the box, by the post";
        expect(ge(found->dark_both * 100, found->dark_blocks * 95)) << "where the reference's rays darken, the device's do";
        expect(lt(found->off_with, 0.3 * found->off_without) && lt(found->off_with, 0.5)) << "and by about as much: " << found->off_with << " against " << found->off_without;
        expect(lt(found->darkened_device, found->darkened_reference * 1.05) && gt(found->darkened_device, found->darkened_reference * 0.7)) << "a little less, never more: what the eye does not see shuts nothing";
        expect(lt(found->worst, 9.0));
    });
    // … and a surface's own colour there is the pixel's: its picture's and its mesh's colour with the material's factor
    add(suite, "mesh.open.coloured", [](Rig& rig) {
        Yard yard(true);
        const mesh::Texture dark = plain_picture({63, 63, 63}, mesh::Coding::colour);  // a twentieth of the light
        const std::array<const mesh::Texture*, 1> textures{&dark};
        for (const std::size_t which : {std::size_t{0}, std::size_t{1}, std::size_t{2}, std::size_t{3}}) yard.materials[which].base = {1, 1, 1}, yard.materials[which].texture = 0;
        const auto found = opened_against(rig, yard, textures, 1.5f, "yard-open-coloured");
        if (!found) return;
        expect(gt(found->darkened_reference, 0.3)) << found->darkened_reference;
        expect(lt(found->off_with, 0.3 * found->off_without) && lt(found->off_with, 0.5)) << found->off_with << " against " << found->off_without;
        expect(lt(found->darkened_device, found->darkened_reference * 1.05) && gt(found->darkened_device, found->darkened_reference * 0.7)) << found->darkened_device << " of " << found->darkened_reference;
    });
    // … and as far off as any surface is: the yard and the eye a hundred times as large
    add(suite, "mesh.open.far", [](Rig& rig) {
        Yard yard(true);
        yard.enlarge(100);
        const auto found = opened_against(rig, yard, {}, 150.0f, "yard-open-far");
        if (!found) return;
        expect(gt(found->dark_blocks, 40)) << found->dark_blocks;
        expect(ge(found->dark_both * 100, found->dark_blocks * 95)) << found->dark_both << " of " << found->dark_blocks;
        expect(lt(found->off_with, 0.3 * found->off_without) && lt(found->off_with, 0.5)) << found->off_with << " against " << found->off_without;
        expect(lt(found->darkened_device, found->darkened_reference * 1.05) && gt(found->darkened_device, found->darkened_reference * 0.7)) << found->darkened_device << " of " << found->darkened_reference;
    });
    // a floor of tiles on the device is the reference's: sharp near, the mean of its tiles far away, each size of the picture read as the reference reads it
    add(suite, "mesh.textures", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        Yard yard(true);
        // The floor's texture coordinates repeat every four units; its material is the tiles' own colours.
        for (math::Vec2& uv : yard.made[1].mesh.uvs) uv = {uv.x * 50, uv.y * 50};
        std::vector<std::uint8_t> bytes(64 * 64 * 4, 255);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                const std::uint8_t level = ((x / 8) + (y / 8)) % 2 ? 235 : 70;
                bytes[static_cast<std::size_t>(y * 64 + x) * 4] = level, bytes[static_cast<std::size_t>(y * 64 + x) * 4 + 1] = level, bytes[static_cast<std::size_t>(y * 64 + x) * 4 + 2] = level;
            }
        mesh::Texture tiles = *mesh::Texture::made(bytes, 64, 64);
        const std::array<const mesh::Texture*, 1> textures{&tiles};
        yard.materials.push_back({{1, 1, 1}, {}, 1, 0, 0});
        scene::Instance floor = *yard.world.find(1);
        floor.material = static_cast<std::uint32_t>(yard.materials.size() - 1);
        expect(yard.world.set(floor).has_value());
        // Drawn by both and held: as the picture repeats, and with it turned about past its edge one way and
        // stopped at its edge the other, the box a surface no light changes; then besides with a colour at each
        // corner and the picture laid by the floor's second set of coordinates.
        enum class Kind { repeated, edged, cornered };
        const auto held = [&](Kind kind) {
            const bool edged = kind != Kind::repeated;
            // … and the floor's material laying the picture its own way: coarser, turned and moved.
            if (kind == Kind::edged) tiles.across = mesh::Edge::mirrors, tiles.down = mesh::Edge::stops, yard.materials[0].unlit = true, yard.materials.back().placing = mesh::Placings::all(mesh::Placing::made({0.3f, 0.6f}, 0.5f, {0.3f, 0.2f}));
            if (kind == Kind::cornered) {
                // The floor's coordinates moved to its second set (its first all 0), the picture laid by that; its
                // corners red to blue across it. The box hides by its corners from none at its foot to all at its
                // top, and is cut where it hides less than half.
                geom::Mesh& ground = yard.made[1].mesh;
                ground.second_uvs = ground.uvs, ground.uvs.assign(ground.uvs.size(), {0, 0});
                const geom::Box3 extent = geom::bounds(ground);
                for (const math::Vec3& at : ground.positions) {
                    const float share = (at.x - extent.low.x) / (extent.high.x - extent.low.x);
                    ground.colours.push_back({1 - share * 0.8f, 0.6f, 0.2f + share * 0.8f, 1});
                }
                yard.materials.back().placing = mesh::Placings::all(mesh::Placing::made({0.3f, 0.6f}, 0.5f, {0.3f, 0.2f}, 1));
                geom::Mesh& box = yard.made[0].mesh;
                const geom::Box3 tall = geom::bounds(box);
                for (const math::Vec3& at : box.positions) box.colours.push_back({1, 1, 1, (at.y - tall.low.y) / (tall.high.y - tall.low.y)});
                yard.materials[0].cutout = 0.5f;
            }
            scene::Extracted seen;
            scene::extract(yard.world, yard.view(), seen);
            mesh::Targets reference;
            reference.resize(static_cast<int>(width), static_cast<int>(height));
            mesh::Pass on_cpu;
            on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, {}, textures}, reference, as_device({.shadows = false}));

            auto pass = mesh::gpu::Pass::make(*device);
            if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return;
            if (!(expect(pass->load(yard.meshes).has_value()))) return;
            const auto loaded = pass->load_textures(textures);
            if (!(expect(loaded.has_value()) << (loaded ? "" : loaded.error().message))) return;
            const auto colour = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mesh.colour"});
            const auto depth = device->create(rhi::TextureDesc{rhi::Format::d32_float, width, height, rhi::TextureUsage::depth_target, "mesh.depth"});
            if (!(expect(colour.has_value() && depth.has_value()))) return;
            rhi::CommandList list;
            pass->record(list, yard.world, seen, yard.view(), yard.materials, *colour, *depth, width, height, {.shadows = false});
            const auto submitted = device->submit(list);
            if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return;
            expect(device->wait(*submitted).has_value());
            const auto pixels = device->read(*colour, rhi::Region{0, 0, width, height});
            if (!(expect(pixels.has_value()) << (pixels ? "" : pixels.error().message))) return;
            keep(*pixels, kind == Kind::cornered ? "yard-tiles-cornered" : edged ? "yard-tiles-edged" : "yard-tiles");
            const Apart all = apart(reference, *pixels, false, 6), loosely = apart(reference, *pixels, false, 16);
            std::println("a floor of tiles{}{}: {} draw textured; {} of {} pixels further than 6 levels from the reference ({:.2f}%), {} further than 16; mean {:.3f}, worst {}",
                         edged ? ", laid coarser, turned and moved by its material, turned about past its edge one way and stopped at it the other, the box unlit" : "",
                         kind == Kind::cornered ? "; laid by its second set of coordinates, coloured at its corners, the box cut out by its corners' own" : "", pass->last().textured, all.off, all.compared, 100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), loosely.off, all.mean, all.worst);
            expect(eq(pass->last().textured, 1u));
            // The reference takes the screen's differences of the texture coordinate as a device does (within a
            // pixel's own two by two), so both take the same places along a pixel's strip: what is left is the
            // few pixels at the edges of things.
            expect(lt(static_cast<double>(all.off), 0.002 * static_cast<double>(all.compared)));
            expect(lt(static_cast<double>(loosely.off), 0.0002 * static_cast<double>(loosely.compared)));
            if (kind == Kind::cornered) {
                // Who drew each pixel leaves out what the colour pass left out: the box cut by its corners' own,
                // read by the ids pass's inputs as the colour pass reads them (each input at its own place).
                pass->use(yard.materials);
                const auto ids = device->create(rhi::TextureDesc{rhi::Format::r32_uint, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mesh.ids"});
                if (!expect(ids.has_value())) return;
                rhi::CommandList named;
                pass->record_ids(named, yard.world, seen, yard.view(), *ids, *depth, width, height);
                const auto done = device->submit(named);
                if (!expect(done.has_value() && device->wait(*done).has_value())) return;
                const auto said = device->read(*ids, rhi::Region{0, 0, width, height});
                if (!expect(said.has_value())) return;
                std::size_t other = 0, box = 0;
                for (std::uint32_t y = 0; y < height; ++y)
                    for (std::uint32_t x = 0; x < width; ++x) {
                        const std::uint32_t one = mesh::gpu::who(*said, width, x, y), is = reference.ids[static_cast<std::size_t>(y) * width + x].draw;
                        other += one != is;
                        box += is != mesh::none && is < seen.draws.size() && yard.world.instances()[seen.draws[is].instance].id == 10;
                    }
                std::println("    who drew each pixel, the box cut by its corners: {} pixels of the box; {} of {} name another draw than the reference", box, other, std::size_t{width} * height);
                expect(gt(box, std::size_t{200}) && lt(static_cast<double>(other), 0.001 * width * height));
                device->destroy(*ids);
            }
            static_cast<void>(device->wait_idle());
            device->destroy(*colour), device->destroy(*depth);
        };
        held(Kind::repeated);
        held(Kind::edged);
        held(Kind::cornered);
    });
    // a picture packed for devices goes to the device as its blocks — an eighth of the bytes — and the floor it tiles is the reference's, as the same picture as pixels is; a picture as large as a game's, uploaded both ways
    add(suite, "mesh.blocks", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        const mesh::Blocks kind = mesh::gpu::blocks_of(device->caps());
        // KTX-Software's own test picture (tests/resources/ktx2, Apache-2.0, The Khronos Group): 64 × 64, ETC1S,
        // every size down to a texel in the file, each its own colour (red the largest, then through the rainbow) —
        // so a size read from anywhere but the file shows. The reference reads every size as mrender.asset does;
        // the device takes the same sizes as blocks.
        const std::span<const std::uint8_t> file(mip_file);
        const auto levels = mlibs::image::decode_ktx2_levels(file);
        if (!(expect(levels.has_value() && !levels->empty()) << (levels ? "" : levels.error()))) return;
        const mlibs::image::Image* const pixels = &levels->front();
        std::vector<std::span<const std::uint8_t>> sizes;
        for (const mlibs::image::Image& size : *levels) sizes.push_back(size.rgba);
        mesh::Texture packed = *mesh::Texture::made_of_sizes(sizes, pixels->width, pixels->height), plain = packed;
        packed.packed = mrender::asset::packed_ktx2(file, kind);
        expect(eq(packed.packed.sizes.size(), std::size_t{7}) && eq(mesh::gpu::format_of(device->caps(), plain), rhi::Format::rgba16_float));
        const rhi::Format format = mesh::gpu::format_of(device->caps(), packed);
        expect(rhi::is_blocks(format)) << "the device samples " << rhi::name(format);
        // The bytes on the device, every size: blocks against light.
        const auto bytes_as = [](rhi::Format as, std::uint32_t side) {
            std::size_t sum = 0;
            for (std::uint32_t size = 0; size < rhi::levels_of(side, side); ++size)
                sum += (rhi::is_blocks(as) ? rhi::row_bytes(as, rhi::level_extent(side, size)) : std::size_t{8} * rhi::level_extent(side, size)) * rhi::rows_of(as, rhi::level_extent(side, size));
            return sum;
        };
        Yard yard(true);
        for (math::Vec2& uv : yard.made[1].mesh.uvs) uv = {uv.x * 50, uv.y * 50};
        yard.materials.push_back({{1, 1, 1}, {}, 1, 0, 0});
        scene::Instance floor = *yard.world.find(1);
        floor.material = static_cast<std::uint32_t>(yard.materials.size() - 1);
        expect(yard.world.set(floor).has_value());
        scene::Extracted seen;
        scene::extract(yard.world, yard.view(), seen);
        const std::array<const mesh::Texture*, 1> as_pixels{&plain};
        mesh::Targets reference;
        reference.resize(static_cast<int>(width), static_cast<int>(height));
        mesh::Pass on_cpu;
        on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, {}, as_pixels}, reference, as_device({.shadows = false}));
        const auto drawn_with = [&](const mesh::Texture& picture) -> std::vector<std::byte> {
            auto pass = mesh::gpu::Pass::make(*device);
            if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message)) || !expect(pass->load(yard.meshes).has_value())) return {};
            const std::array<const mesh::Texture*, 1> textures{&picture};
            const auto loaded = pass->load_textures(textures);
            if (!(expect(loaded.has_value()) << (loaded ? "" : loaded.error().message))) return {};
            const auto colour = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mesh.colour"});
            const auto depth = device->create(rhi::TextureDesc{rhi::Format::d32_float, width, height, rhi::TextureUsage::depth_target, "mesh.depth"});
            if (!expect(colour.has_value() && depth.has_value())) return {};
            rhi::CommandList list;
            pass->record(list, yard.world, seen, yard.view(), yard.materials, *colour, *depth, width, height, {.shadows = false});
            const auto submitted = device->submit(list);
            if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return {};
            expect(device->wait(*submitted).has_value());
            auto read = device->read(*colour, rhi::Region{0, 0, width, height});
            static_cast<void>(device->wait_idle());
            device->destroy(*colour), device->destroy(*depth);
            if (!expect(read.has_value())) return {};
            expect(eq(pass->last().textured, 1u));
            return std::move(*read);
        };
        const std::vector<std::byte> as_blocks = drawn_with(packed), as_light = drawn_with(plain);
        if (as_blocks.empty() || as_light.empty()) return;
        keep(as_blocks, "yard-blocks");
        const Apart blocks_apart = apart(reference, as_blocks, false, 6), blocks_loosely = apart(reference, as_blocks, false, 16), light_apart = apart(reference, as_light, false, 6);
        std::println("a floor of a picture packed for devices, on {} as {} ({} bytes every size, {} as light: {:.3f}): {} of {} pixels further than 6 levels from the reference, {} further than 16, mean {:.3f}, worst {}; as light {} further than 6, mean {:.3f}",
                     device->caps().device, rhi::name(format), bytes_as(format, 64), bytes_as(rhi::Format::rgba16_float, 64), static_cast<double>(bytes_as(format, 64)) / static_cast<double>(bytes_as(rhi::Format::rgba16_float, 64)),
                     blocks_apart.off, blocks_apart.compared, blocks_loosely.off, blocks_apart.mean, blocks_apart.worst, light_apart.off, light_apart.mean);
        // Of every size an eighth (a block of 16 texels in 16 bytes against 8 bytes a texel), but the sizes under a
        // block, which are a whole block each.
        expect(lt(bytes_as(format, 64) * 7, bytes_as(rhi::Format::rgba16_float, 64))) << "blocks are an eighth of the light's bytes";
        // The transcoder's two outputs of one file — its BC7 (or ASTC, ETC2) and its pixels — drawn by the same
        // device: what packing changes, apart from how the device samples a picture at all. Within what the floor of
        // tiles is held to against the reference (`mesh.textures`), and a mean a fifth of a level.
        // Measured on an RTX 4080 (BC7): against the reference 45 further than 6 levels, 8 further than 16, mean
        // 0.062 — the same picture as light 45 and 0.060. On Apple's paravirtual device (BC7) 406 and 387: its
        // sampling of this sRGB picture's sizes is itself 0.3 % from the reference (red 102), the blocks add 19.
        const Apart packed_apart = apart(as_light, as_blocks, 6), packed_loosely = apart(as_light, as_blocks, 16);
        std::println("the blocks against the same picture as light on {}: {} of {} pixels further than 6 levels, {} further than 16, mean {:.3f}", device->caps().device,
                     packed_apart.off, packed_apart.compared, packed_loosely.off, packed_apart.mean);
        expect(lt(static_cast<double>(packed_apart.off), 0.002 * static_cast<double>(packed_apart.compared)) &&
               lt(static_cast<double>(packed_loosely.off), 0.0002 * static_cast<double>(packed_loosely.compared)))
            << "the blocks drawn are the picture as this device draws it";
        expect(lt(packed_apart.mean, 0.2));
        // And against the reference no further than the device's own drawing of the picture is, and a little.
        expect(!(static_cast<double>(blocks_apart.off) > static_cast<double>(light_apart.off) + 0.0005 * static_cast<double>(blocks_apart.compared)))
            << "packing adds at most 0.05 % of the pixels to how far the device is from the reference";
        // A picture as large as a game's, 1024 × 1024: the file's largest size laid sixteen times each way, as
        // blocks are laid (each block stands alone), against the same pixels as light — the bytes and the time
        // from the call to the device having it.
        const std::uint32_t side = 1024, tiles = side / 64;
        std::vector<std::uint8_t> large_pixels(static_cast<std::size_t>(side) * side * 4);
        for (std::uint32_t y = 0; y < side; ++y)
            for (std::uint32_t tile = 0; tile < tiles; ++tile)
                std::memcpy(large_pixels.data() + (static_cast<std::size_t>(y) * side + tile * 64) * 4, pixels->rgba.data() + static_cast<std::size_t>(y % 64) * 64 * 4, 64 * 4);
        mesh::Texture large = *mesh::Texture::made(large_pixels, static_cast<int>(side), static_cast<int>(side)), large_light = large;
        // Its sizes as blocks: each size of the file laid as many times as it fits, then the file's own smaller ones.
        large.packed.kind = packed.packed.kind;
        for (std::uint32_t size = 0; size < rhi::levels_of(side, side); ++size) {
            const std::uint32_t extent = rhi::level_extent(side, size), file_size = size < 4 ? 0 : size - 4;
            const std::vector<std::uint8_t>& from = packed.packed.sizes[std::min<std::size_t>(file_size, packed.packed.sizes.size() - 1)];
            const std::uint32_t from_blocks = rhi::rows_of(format, rhi::level_extent(64, file_size)), blocks = rhi::rows_of(format, extent);
            std::vector<std::uint8_t> laid(rhi::row_bytes(format, extent) * blocks);
            for (std::uint32_t row = 0; row < blocks; ++row)
                for (std::uint32_t column = 0; column < blocks; ++column)
                    std::memcpy(laid.data() + (static_cast<std::size_t>(row) * blocks + column) * rhi::block_bytes, from.data() + (static_cast<std::size_t>(row % from_blocks) * from_blocks + column % from_blocks) * rhi::block_bytes, rhi::block_bytes);
            large.packed.sizes.push_back(std::move(laid));
        }
        const auto load_time = [&](const mesh::Texture& picture) {
            auto pass = mesh::gpu::Pass::make(*device);
            if (!expect(pass.has_value())) return 0.0;
            const std::array<const mesh::Texture*, 1> textures{&picture};
            double best = 1e9;
            for (int round = 0; round < 3; ++round) {
                const auto started = std::chrono::steady_clock::now();
                expect(pass->load_textures(textures).has_value());
                best = std::min(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
            }
            return best;
        };
        expect(eq(mesh::gpu::format_of(device->caps(), large), format));
        const double blocks_ms = load_time(large), light_ms = load_time(large_light);
        std::println("    1024 × 1024 every size: {:.2f} MiB as {} against {:.2f} MiB as light; loaded (the best of 3, from the call to the device having it: the light made halves on the way) in {:.2f} ms against {:.2f} ms", bytes_as(format, side) / 1048576.0,
                     rhi::name(format), bytes_as(rhi::Format::rgba16_float, side) / 1048576.0, blocks_ms, light_ms);
        if (current) current->evidence("blocks-bytes", std::to_string(bytes_as(format, side))), current->evidence("light-bytes", std::to_string(bytes_as(rhi::Format::rgba16_float, side))),
            current->evidence("blocks-ms", std::format("{:.2f}", blocks_ms)), current->evidence("light-ms", std::format("{:.2f}", light_ms));
    }, {"blocks"});
    // the layers' own pictures on the device are the reference's, all read through one sheet (WebGL2's 16 samplers):
    // a clear coat's amount, roughness and normal, a sheen's colour, a drawn-out highlight's way and strength, a
    // film's amount and thickness — four balls before the yard, under the plain surroundings and under a picture
    add(suite, "mesh.layers", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        // Stripes: red across, green down, blue in squares; and bumps: a normal leaning around in rings.
        std::vector<std::uint8_t> striped(64 * 64 * 4, 255), bumped(64 * 64 * 4, 255);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                const std::size_t at = static_cast<std::size_t>(y * 64 + x) * 4;
                striped[at] = static_cast<std::uint8_t>(40 + x * 3), striped[at + 1] = static_cast<std::uint8_t>(30 + y * 3), striped[at + 2] = ((x / 16) + (y / 16)) % 2 ? 230 : 60;
                const double turn = math::det::two_pi * (x + y) / 32.0;
                bumped[at] = static_cast<std::uint8_t>(128 + 60 * math::det::cos(turn)), bumped[at + 1] = static_cast<std::uint8_t>(128 + 60 * math::det::sin(turn)), bumped[at + 2] = 230;
            }
        mesh::Texture stripes = *mesh::Texture::made(striped, 64, 64), mirrored_stripes = stripes, stopped_stripes = stripes;
        mirrored_stripes.across = mesh::Edge::mirrors, stopped_stripes.down = mesh::Edge::stops;
        const mesh::Texture bumps = *mesh::Texture::made(bumped, 64, 64, mesh::Coding::plain);
        const std::array<const mesh::Texture*, 4> textures{&stripes, &mirrored_stripes, &stopped_stripes, &bumps};
        Yard yard(true, true);
        const mesh::Placings twice = mesh::Placings::all(mesh::Placing::made({0, 0}, 0, {2, 2}));
        mesh::Material coated{.base = {0.6f, 0.05f, 0.04f}, .roughness = 0.6f, .metallic = 0};
        coated.clearcoat = 1, coated.clearcoat_roughness = 0.5f, coated.coat = 0, coated.coat_rough = 1, coated.coat_normal = 3, coated.coat_normal_scale = 0.8f, coated.placing = twice;
        mesh::Material velvet{.base = {0.05f, 0.08f, 0.3f}, .roughness = 0.8f, .metallic = 0};
        velvet.sheen = {0.9f, 0.9f, 0.9f}, velvet.sheen_roughness = 0.4f, velvet.sheen_picture = 2;
        mesh::Material brushed{.base = {0.9f, 0.9f, 0.92f}, .roughness = 0.3f, .metallic = 1};
        brushed.anisotropy = 0.9f, brushed.anisotropy_rotation = 0.4f, brushed.anisotropy_picture = 0;
        mesh::Material filmed{.base = {0.1f, 0.1f, 0.1f}, .roughness = 0.2f, .metallic = 0};
        filmed.iridescence = 1, filmed.film_ior = 1.3f, filmed.film_thinnest = 100, filmed.film_thickness = 600, filmed.film = 1, filmed.film_thick = 0;
        const std::array<std::pair<mesh::Material, math::Vec3>, 4> balls{std::pair{coated, math::Vec3{-2.4f, -0.1f, 1.8f}}, std::pair{velvet, math::Vec3{-0.8f, -0.1f, 2.2f}},
                                                                          std::pair{brushed, math::Vec3{0.8f, -0.1f, 2.2f}}, std::pair{filmed, math::Vec3{2.4f, -0.1f, 1.8f}}};
        for (std::uint32_t which = 0; which < balls.size(); ++which) {
            yard.materials.push_back(balls[which].first);
            expect(yard.world.add({.id = 60 + which, .mesh = 2, .material = static_cast<std::uint32_t>(yard.materials.size() - 1), .world = math::Transform{balls[which].second, {}, {0.7f, 0.7f, 0.7f}}.matrix(),
                                   .bounds = geom::bounds(yard.made[2].mesh)})
                       .has_value());
        }
        // A sky brighter overhead and a warm ground, for the pictured surroundings.
        std::vector<float> rgb(128 * 64 * 3);
        for (int row = 0; row < 64; ++row)
            for (int column = 0; column < 128; ++column) {
                const double down = (row + 0.5) / 64 * math::det::pi;
                const math::Vec3 light = math::det::cos(down) > 0 ? math::Vec3{0.3f, 0.5f, 0.9f} * static_cast<float>(0.5 + 0.9 * math::det::cos(down)) : math::Vec3{0.3f, 0.24f, 0.18f};
                const std::size_t at = (static_cast<std::size_t>(row) * 128 + static_cast<std::size_t>(column)) * 3;
                rgb[at] = light.x, rgb[at + 1] = light.y, rgb[at + 2] = light.z;
            }
        const auto surroundings = mesh::Surroundings::made(rgb, 128, 64);
        if (!(expect(surroundings.has_value()))) return;
        for (const bool pictured : {false, true}) {
            const mesh::Options lit_by{.shadows = false, .environment = pictured ? mesh::Environment{.on = true, .picture = &*surroundings} : mesh::Environment{.on = true}};
            scene::Extracted seen;
            scene::extract(yard.world, yard.view(), seen);
            mesh::Targets reference;
            reference.resize(static_cast<int>(width), static_cast<int>(height));
            mesh::Pass on_cpu;
            on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, {}, textures}, reference, as_device(lit_by));
            auto pass = mesh::gpu::Pass::make(*device);
            if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return;
            if (!(expect(pass->load(yard.meshes).has_value()))) return;
            const auto loaded = pass->load_textures(textures);
            if (!(expect(loaded.has_value()) << (loaded ? "" : loaded.error().message))) return;
            if (pictured && !(expect(pass->load_surroundings(&*surroundings).has_value()))) return;
            const auto colour = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mesh.colour"});
            const auto depth = device->create(rhi::TextureDesc{rhi::Format::d32_float, width, height, rhi::TextureUsage::depth_target, "mesh.depth"});
            if (!(expect(colour.has_value() && depth.has_value()))) return;
            rhi::CommandList list;
            pass->record(list, yard.world, seen, yard.view(), yard.materials, *colour, *depth, width, height, lit_by);
            const mesh::gpu::Stats told = pass->last();
            const auto submitted = device->submit(list);
            if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return;
            expect(device->wait(*submitted).has_value());
            const auto pixels = device->read(*colour, rhi::Region{0, 0, width, height});
            if (!(expect(pixels.has_value()) << (pixels ? "" : pixels.error().message))) return;
            keep(*pixels, pictured ? "yard-layers-pictured" : "yard-layers");
            std::vector<std::byte> of_reference(reference.colour.size());
            std::memcpy(of_reference.data(), reference.colour.data(), reference.colour.size());
            keep(of_reference, pictured ? "yard-layers-pictured-reference" : "yard-layers-reference");
            const Apart all = apart(reference, *pixels, false, 6);
            std::array<std::size_t, 4> ball_seen{}, ball_off{};
            for (std::size_t pixel = 0; pixel < reference.ids.size(); ++pixel) {
                const std::uint32_t is = reference.ids[pixel].draw;
                if (is == mesh::none || reference.draws[is].id < 60) continue;
                const std::size_t ball = reference.draws[is].id - 60;
                ++ball_seen[ball];
                for (std::size_t channel = 0; channel < 3; ++channel)
                    if (std::abs(static_cast<int>(reference.colour[pixel * 4 + channel]) - std::to_integer<int>((*pixels)[pixel * 4 + channel])) > 6) {
                        ++ball_off[ball];
                        break;
                    }
            }
            std::println("the layers' own pictures{}: {} draws with pictures; {} of {} pixels further than 6 levels from the reference, mean {:.3f}, worst {}; coat {} of {}, sheen {} of {}, drawn out {} of {}, film {} of {}",
                         pictured ? " under a picture" : "", told.textured, all.off, all.compared, all.mean, all.worst, ball_off[0], ball_seen[0], ball_off[1], ball_seen[1], ball_off[2], ball_seen[2], ball_off[3], ball_seen[3]);
            expect(ge(told.textured, 6u)) << told.textured;
            // Measured on lavapipe and an RTX 4080: of each ball's 2,700–2,950 pixels at most 3 further than 6
            // levels, the drawn-out one's 8 and 14 (its rings' edges, as `mesh.about`'s); 13–19 over the frame.
            for (std::size_t ball = 0; ball < 4; ++ball) {
                expect(gt(ball_seen[ball], std::size_t{1000})) << ball;
                expect(lt(static_cast<double>(ball_off[ball]), 0.008 * static_cast<double>(ball_seen[ball]))) << ball << ": " << ball_off[ball] << " of " << ball_seen[ball];
            }
            expect(lt(static_cast<double>(all.off), 0.0005 * static_cast<double>(all.compared)));
            static_cast<void>(device->wait_idle());
            device->destroy(*colour), device->destroy(*depth);
        }
    });
    // the surface's other pictures on the device are the reference's: roughness and metal, the normal (by the mesh's tangents and, on a mesh with none, worked out at the pixel), emission and shade from pictures
    add(suite, "mesh.surface", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        Yard yard;
        for (math::Vec2& uv : yard.made[1].mesh.uvs) uv = {uv.x * 50, uv.y * 50};
        // The box's faces with no tangents: the picture's ways are worked out from where its corners are.
        yard.made[0].mesh.tangents.clear();
        const auto picture = [](mesh::Coding coding, auto&& texel) {
            std::vector<std::uint8_t> bytes(64 * 64 * 4, 255);
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x) {
                    const std::array<std::uint8_t, 3> said = texel(x, y);
                    for (std::size_t channel = 0; channel < 3; ++channel) bytes[static_cast<std::size_t>(y * 64 + x) * 4 + channel] = said[channel];
                }
            return *mesh::Texture::made(bytes, 64, 64, coding);
        };
        // Tiles; bumps (a dome a tile, as a normal); the surface's numbers — shade in red toward a tile's edge,
        // rough and smooth tiles in green, strips of metal in blue; and a glow of two colours.
        const mesh::Texture tiles = picture(mesh::Coding::colour, [](int x, int y) {
            const std::uint8_t level = ((x / 8) + (y / 8)) % 2 ? 235 : 110;
            return std::array<std::uint8_t, 3>{level, level, level};
        });
        const mesh::Texture bumps = picture(mesh::Coding::plain, [](int x, int y) {
            const float across = (static_cast<float>(x % 16) + 0.5f) / 8.0f - 1.0f, down = (static_cast<float>(y % 16) + 0.5f) / 8.0f - 1.0f;
            const math::Vec3 way = math::normalized(math::Vec3{across * 0.7f, -down * 0.7f, 1});
            const auto byte = [](float value) { return static_cast<std::uint8_t>(std::clamp((value * 0.5f + 0.5f) * 255.0f + 0.5f, 0.0f, 255.0f)); };
            return std::array<std::uint8_t, 3>{byte(way.x), byte(way.y), byte(way.z)};
        });
        const mesh::Texture numbers = picture(mesh::Coding::plain, [](int x, int y) {
            const int from_edge = std::min({x % 16, 15 - x % 16, y % 16, 15 - y % 16});
            return std::array<std::uint8_t, 3>{static_cast<std::uint8_t>(95 + from_edge * 20), static_cast<std::uint8_t>(((x / 16) + (y / 16)) % 2 ? 230 : 70), static_cast<std::uint8_t>((x / 8) % 2 ? 255 : 0)};
        });
        const mesh::Texture lit = picture(mesh::Coding::colour, [](int x, int y) {
            return (x / 8 + y / 4) % 2 ? std::array<std::uint8_t, 3>{255, 160, 40} : std::array<std::uint8_t, 3>{20, 40, 200};
        });
        const std::array<const mesh::Texture*, 4> textures{&tiles, &bumps, &numbers, &lit};
        // The floor: all of them but the glow. The box: bumps, half again as steep. The ball: its roughness and
        // metal from the picture, and what it gives off.
        yard.materials.push_back({.base = {1, 1, 1}, .roughness = 1, .metallic = 1, .texture = 0, .surface = 2, .normal = 1, .shade = 2, .shade_strength = 0.8f});
        yard.materials.push_back({.base = {0.8f, 0.2f, 0.15f}, .normal = 1, .normal_scale = 1.5f});
        yard.materials.push_back({.base = {0.15f, 0.4f, 0.8f}, .emissive = {0.5f, 0.5f, 0.5f}, .roughness = 0.9f, .metallic = 1, .surface = 2, .glow = 3});
        const std::array<std::pair<scene::Id, std::uint32_t>, 3> given{{{1, 5}, {10, 6}, {11, 7}}};
        for (const auto& [id, material] : given) {
            scene::Instance instance = *yard.world.find(id);
            instance.material = material;
            expect(yard.world.set(instance).has_value());
        }
        scene::Extracted seen;
        scene::extract(yard.world, yard.view(), seen);
        const mesh::Options options{.shadows = false, .environment = {.on = true}};
        mesh::Targets reference;
        reference.resize(static_cast<int>(width), static_cast<int>(height));
        mesh::Pass on_cpu;
        on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, {}, textures}, reference, as_device(options));

        auto pass = mesh::gpu::Pass::make(*device);
        if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return;
        if (!(expect(pass->load(yard.meshes).has_value()))) return;
        const auto loaded = pass->load_textures(textures);
        if (!(expect(loaded.has_value()) << (loaded ? "" : loaded.error().message))) return;
        const auto colour = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mesh.colour"});
        const auto depth = device->create(rhi::TextureDesc{rhi::Format::d32_float, width, height, rhi::TextureUsage::depth_target, "mesh.depth"});
        if (!(expect(colour.has_value() && depth.has_value()))) return;
        rhi::CommandList list;
        pass->record(list, yard.world, seen, yard.view(), yard.materials, *colour, *depth, width, height, options);
        const auto submitted = device->submit(list);
        if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return;
        expect(device->wait(*submitted).has_value());
        const auto pixels = device->read(*colour, rhi::Region{0, 0, width, height});
        if (!(expect(pixels.has_value()) << (pixels ? "" : pixels.error().message))) return;
        keep(*pixels, "yard-surface");
        std::vector<std::byte> of_reference(reference.colour.size());
        std::memcpy(of_reference.data(), reference.colour.data(), reference.colour.size());
        keep(of_reference, "yard-surface-reference");
        // Each thing by itself: the pixels the reference says it drew.
        const auto apart_of = [&](scene::Id id, int near) {
            Apart one;
            double sum = 0;
            for (std::size_t pixel = 0; pixel < reference.ids.size(); ++pixel) {
                if (reference.ids[pixel].draw == mesh::none || reference.draws[reference.ids[pixel].draw].id != id) continue;
                ++one.compared;
                int most = 0;
                for (std::size_t channel = 0; channel < 3; ++channel) {
                    const int difference = std::abs(static_cast<int>(reference.colour[pixel * 4 + channel]) - std::to_integer<int>((*pixels)[pixel * 4 + channel]));
                    most = std::max(most, difference), sum += difference;
                }
                one.off += most > near, one.worst = std::max(one.worst, most);
            }
            one.mean = one.compared ? sum / (static_cast<double>(one.compared) * 3) : 0;
            return one;
        };
        const Apart all = apart(reference, *pixels, false, 6), floor = apart_of(1, 6), box = apart_of(10, 6), ball = apart_of(11, 6);
        std::println("the surface's pictures: {} draws with pictures; {} of {} pixels further than 6 levels from the reference ({:.2f}%), mean {:.3f}, worst {}; the floor {} of {} (mean {:.3f}), the box {} of {} (mean {:.3f}), the ball {} of {} (mean {:.3f})",
                     pass->last().textured, all.off, all.compared, 100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst, floor.off, floor.compared, floor.mean, box.off,
                     box.compared, box.mean, ball.off, ball.compared, ball.mean);
        expect(eq(pass->last().textured, 3u));
        expect(gt(floor.compared, 10000u) && gt(box.compared, 1500u) && gt(ball.compared, 1500u));
        expect(lt(static_cast<double>(all.off), 0.004 * static_cast<double>(all.compared)));
        expect(lt(floor.mean, 0.8) && lt(box.mean, 0.8) && lt(ball.mean, 0.8));
        static_cast<void>(device->wait_idle());
        device->destroy(*colour), device->destroy(*depth);
    });
    // how far off each surface is (`record_surface`, what the particles, the opening and the thick glass ask) is told
    // as far as it is: no nearer distance stands in for a long one; past the farthest a half float holds, "that or farther"
    add(suite, "mesh.surface.far", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        const geom::ClusteredMesh wall = *geom::clustered(geom::sheet(1, 1, 2, 2));
        const std::array<const geom::ClusteredMesh*, 1> meshes{&wall};
        const std::vector<mesh::Material> materials{{}};
        auto pass = mesh::gpu::Pass::make(*device);
        if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return;
        if (!(expect(pass->load(meshes).has_value()))) return;
        const auto surface = device->create(rhi::TextureDesc{rhi::Format::rgba16_float, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mesh.surface"});
        const auto depth = device->create(rhi::TextureDesc{rhi::Format::d32_float, width, height, rhi::TextureUsage::depth_target, "mesh.depth"});
        if (!(expect(surface.has_value() && depth.has_value()))) return;
        constexpr float farthest = 65024;  // ids.slang's `farthest_known`
        for (const float away : {10.0f, 249.0f, 500.0f, 3000.0f, 40000.0f, 200000.0f}) {
            scene::Scene world;
            expect(world.add({.id = 1, .mesh = 0, .material = 0,
                              .world = math::translation({0, 0, -away}) * math::rotation(math::Quat::about({1, 0, 0}, 1.5707964f)) * math::scaling({4 * away, 4 * away, 4 * away}),
                              .bounds = geom::bounds(wall.mesh)})
                       .has_value());
            const scene::View view{.view = math::look_at({0, 0, 0}, {0, 0, -1}, {0, 1, 0}), .projection = math::perspective(1.0f, static_cast<float>(width) / height, away * 0.001f, away * 10)};
            scene::Extracted seen;
            scene::extract(world, view, seen);
            rhi::CommandList list;
            pass->record_surface(list, world, seen, view, *surface, *depth, width, height);
            const auto submitted = device->submit(list);
            if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return;
            expect(device->wait(*submitted).has_value());
            const auto read = device->read(*surface, rhi::Region{0, 0, width, height});
            if (!(expect(read.has_value()) << (read ? "" : read.error().message))) return;
            double worst = 0;
            for (const std::array<std::uint32_t, 2> at : {std::array<std::uint32_t, 2>{width / 2, height / 2}, {7, 9}, {width - 3, height / 3}}) {
                std::array<std::uint16_t, 4> halves{};
                std::memcpy(halves.data(), read->data() + (static_cast<std::size_t>(at[1]) * width + at[0]) * 8, 8);
                const float told = of_half(halves[2]) + of_half(halves[3]);
                // The eye's way through the pixel's middle, to the wall `away` ahead.
                const float tangent = std::tan(0.5f), across = ((static_cast<float>(at[0]) + 0.5f) / width * 2 - 1) * tangent * width / height,
                            down = (1 - (static_cast<float>(at[1]) + 0.5f) / height * 2) * tangent;
                const float far = std::min(away * std::sqrt(1 + across * across + down * down), farthest);
                worst = std::max(worst, static_cast<double>(std::abs(told - far) / far));
            }
            std::println("a wall {} ahead: told at most {:.6f} of the distance wrong", away, worst);
            expect(lt(worst, 2e-4)) << "a wall " << away << " ahead";
        }
        static_cast<void>(device->wait_idle());
        device->destroy(*surface), device->destroy(*depth);
    });
    // surfaces seen from both sides and cut out by their picture, on the device: a fence of pickets seen from before and one seen from behind are the reference's — in the colour, in the shadows the pickets throw and the gaps do not, in who drew each pixel
    add(suite, "mesh.cut", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        Yard yard(true);
        // A sheet stood up, three long and one and a half high, its picture across it once.
        yard.made.push_back(*geom::clustered(geom::sheet(3, 1.5f, 6, 3)));
        yard.meshes.clear(), yard.grown.clear(), yard.trees.clear();
        for (const geom::ClusteredMesh& one : yard.made) yard.meshes.push_back(&one), yard.grown.push_back(geom::bvh_of(one.mesh));
        for (const geom::Bvh& tree : yard.grown) yard.trees.push_back(&tree);
        // Pickets: eight across, each pointed at its top, two rails behind them; between them nothing (clear, and
        // black as clear texels are kept).
        std::vector<std::uint8_t> bytes(128 * 64 * 4, 0);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 128; ++x) {
                const int across = x % 16, from_middle = std::abs(across * 2 - 15);
                const bool picket = across >= 3 && across <= 12 && y >= 6 + from_middle, rail = (y >= 20 && y < 25) || (y >= 48 && y < 53);
                if (!picket && !rail) continue;
                const std::size_t at = static_cast<std::size_t>(y * 128 + x) * 4;
                bytes[at] = picket ? 222 : 150, bytes[at + 1] = picket ? 184 : 110, bytes[at + 2] = picket ? 120 : 70, bytes[at + 3] = 255;
            }
        const mesh::Texture pickets = *mesh::Texture::made(bytes, 128, 64);
        const std::array<const mesh::Texture*, 1> textures{&pickets};
        yard.materials.push_back({.base = {1, 1, 1}, .texture = 0, .cutout = 0.5f, .two_sided = true});
        const std::uint32_t fence = static_cast<std::uint32_t>(yard.materials.size() - 1), sheet = static_cast<std::uint32_t>(yard.made.size() - 1);
        // One facing the eye, before the ball; one seen from behind, to the right, turned a little.
        const math::Quat upright = math::Quat::about({1, 0, 0}, 1.5707964f);
        expect(yard.world.add({.id = 20, .mesh = sheet, .material = fence, .world = math::Transform{{-0.9f, -0.25f, 2.6f}, upright, {1, 1, 1}}.matrix(), .bounds = geom::bounds(yard.made[sheet].mesh)}).has_value());
        expect(yard.world.add({.id = 21, .mesh = sheet, .material = fence, .world = math::Transform{{2.9f, -0.25f, 1.9f}, math::Quat::about({0, 1, 0}, 2.7f) * upright, {1, 1, 1}}.matrix(), .bounds = geom::bounds(yard.made[sheet].mesh)}).has_value());
        scene::Extracted seen;
        scene::extract(yard.world, yard.view(), seen);
        mesh::Targets reference;
        reference.resize(static_cast<int>(width), static_cast<int>(height));
        mesh::Pass on_cpu;
        on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, yard.trees, textures}, reference, as_device({.shadows = true}));
        const std::uint64_t cut_by_reference = on_cpu.last().cut;
        std::size_t front = 0, back = 0;
        for (const mesh::Pixel& pixel : reference.ids)
            if (pixel.draw != mesh::none) front += reference.draws[pixel.draw].id == 20, back += reference.draws[pixel.draw].id == 21;
        expect(gt(cut_by_reference, std::uint64_t{3000}) && gt(front, std::size_t{3000}) && gt(back, std::size_t{2000})) << cut_by_reference << ' ' << front << ' ' << back;

        auto pass = mesh::gpu::Pass::make(*device);
        if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return;
        if (!(expect(pass->load(yard.meshes).has_value()))) return;
        const auto loaded = pass->load_textures(textures);
        if (!(expect(loaded.has_value()) << (loaded ? "" : loaded.error().message))) return;
        pass->use(yard.materials);
        mesh::gpu::Shadows shadows{.size = 2048, .distance = 30};
        const auto target = [&](rhi::Format format, std::uint32_t wide, std::uint32_t high, std::string_view label) {
            const auto made = device->create(rhi::TextureDesc{format, wide, high, rhi::is_depth(format) ? rhi::TextureUsage::depth_target : rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, label});
            if (!(expect(made.has_value()) << (made ? "" : made.error().message))) return rhi::Texture{};
            return *made;
        };
        const rhi::Texture colour = target(rhi::Format::rgba8_unorm, width, height, "mesh.colour"), depth = target(rhi::Format::d32_float, width, height, "mesh.depth");
        const rhi::Texture ids = target(rhi::Format::r32_uint, width, height, "mesh.ids"), who = target(rhi::Format::r32_float, width, height, "mesh.who");
        shadows.map = target(rhi::Format::r32_float, shadows.size, shadows.size, "mesh.shadow"), shadows.depth = target(rhi::Format::d32_float, shadows.size, shadows.size, "mesh.shadow.depth");
        if (!colour || !depth || !ids || !who || !shadows.map || !shadows.depth) return;
        rhi::CommandList list;
        pass->record(list, yard.world, seen, yard.view(), yard.materials, colour, depth, width, height, {.shadows = true}, &shadows);
        pass->record_ids(list, yard.world, seen, yard.view(), ids, depth, width, height);
        pass->record_who(list, yard.world, seen, yard.view(), who, depth, width, height);
        const auto submitted = device->submit(list);
        if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return;
        expect(device->wait(*submitted).has_value());
        const auto pixels = device->read(colour, rhi::Region{0, 0, width, height}), named = device->read(ids, rhi::Region{0, 0, width, height}), by_instance = device->read(who, rhi::Region{0, 0, width, height});
        if (!(expect(pixels.has_value() && named.has_value() && by_instance.has_value()) << (pixels ? "" : pixels.error().message))) return;
        keep(*pixels, "yard-fence");
        std::vector<std::byte> of_reference(reference.colour.size());
        std::memcpy(of_reference.data(), reference.colour.data(), reference.colour.size());
        keep(of_reference, "yard-fence-reference");

        // Who drew each pixel: the device's names against the reference's, and of the fences' own pixels how many
        // the two agree on (a picket's outline is the picture's, read by each as it reads it). The pass that names
        // instances leaves out the same pixels as the one that names draws.
        std::size_t other = 0, fence_either = 0, fence_both = 0, passes_differ = 0;
        for (std::uint32_t y = 0; y < height; ++y)
            for (std::uint32_t x = 0; x < width; ++x) {
                const std::size_t pixel = static_cast<std::size_t>(y) * width + x;
                const std::uint32_t said = mesh::gpu::who(*named, width, x, y), is = reference.ids[pixel].draw;
                other += said != is;
                const bool fence_said = said != mesh::none && said < seen.draws.size() && seen.draws[said].id >= 20, fence_is = is != mesh::none && reference.draws[is].id >= 20;
                fence_either += fence_said || fence_is, fence_both += fence_said && fence_is;
                float instance = 0;
                std::memcpy(&instance, by_instance->data() + pixel * 4, 4);
                passes_differ += (instance > 0) != (said != mesh::none) || (said != mesh::none && said < seen.draws.size() && instance != static_cast<float>((seen.draws[said].id & 0xffffffu) + 1));
            }
        const Apart all = apart(reference, *pixels, false, 6), loosely = apart(reference, *pixels, false, 24);
        std::println("fences cut out by their picture, one seen from behind: the reference leaves {} samples out; {} of {} pixels name another draw than the reference ({:.3f}%); of {} pixels either says are a "
                     "fence's, both say {} ({:.2f}%); {} of {} pixels further than 6 levels from the reference ({:.2f}%), {} further than 24, mean {:.3f}; the two passes that name differ at {} pixels",
                     cut_by_reference, other, std::size_t{width} * height, 100.0 * static_cast<double>(other) / (static_cast<double>(width) * height), fence_either, fence_both,
                     100.0 * static_cast<double>(fence_both) / static_cast<double>(std::max<std::size_t>(fence_either, 1)), all.off, all.compared,
                     100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), loosely.off, all.mean, passes_differ);
        expect(eq(passes_differ, std::size_t{0}));
        // Measured on an RTX 4080: 6 pixels name another draw; of 9,297 fence pixels the two agree on 9,295; 138
        // pixels further than 6 levels (a texel's width along the shadows' edges), mean 0.13.
        expect(lt(static_cast<double>(other), 0.001 * width * height)) << "an edge's pixels, and a picket's";
        expect(gt(static_cast<double>(fence_both), 0.99 * static_cast<double>(fence_either)));
        expect(lt(static_cast<double>(all.off), 0.004 * static_cast<double>(all.compared)));
        expect(lt(all.mean, 0.3));
        static_cast<void>(device->wait_idle());
        for (const rhi::Texture made : {colour, depth, ids, who, shadows.map, shadows.depth}) device->destroy(made);
    });
    // light through a surface, on the device: a thin amber pane and a ball of glass whose inside takes the red's
    // complement by the way gone, before the yard — what is whole drawn first, its light kept at every size, the
    // glass reading it where the eye's ray, bent in, leaves (the ball's way out estimated from its far sides) —
    // against the reference, which follows the ball's way exactly
    // four looks onto the light itself (`Pass::make(device, false, true, 4)`): its mean is the reference's of four looks,
    // with and without surfaces that let light through, which are tried against each look's depth
    add(suite, "mesh.looks.light", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        Yard yard(true);
        yard.made.push_back(*geom::clustered(geom::sheet(2.4f, 1.6f, 4, 4)));
        yard.meshes.clear(), yard.grown.clear(), yard.trees.clear();
        for (const geom::ClusteredMesh& one : yard.made) yard.meshes.push_back(&one), yard.grown.push_back(geom::bvh_of(one.mesh));
        for (const geom::Bvh& tree : yard.grown) yard.trees.push_back(&tree);
        const std::uint32_t pane = static_cast<std::uint32_t>(yard.materials.size()), sheet = static_cast<std::uint32_t>(yard.made.size() - 1);
        yard.materials.push_back({.base = {1.0f, 0.8f, 0.45f}, .roughness = 0.05f, .two_sided = true, .transmission = 1});
        auto pass = mesh::gpu::Pass::make(*device, false, true, 4);
        if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return;
        if (pass->samples() != 4) {
            std::println("four looks: this device cannot; not run");
            return;
        }
        if (!(expect(pass->load(yard.meshes).has_value()))) return;
        pass->use(yard.materials);
        // Both pictures' light through the display's curve, the reference's where `apart` reads its colour.
        const auto level = [](float linear) { return math::color::byte_of_linear(linear); };
        const mesh::Options options{.shadows = false, .samples = 4};
        for (const bool glazed : {false, true}) {
            if (glazed)
                expect(yard.world.add({.id = 40, .mesh = sheet, .material = pane,
                                       .world = math::Transform{{-1.3f, 0.1f, 2.2f}, math::Quat::about({0, 1, 0}, 0.3f) * math::Quat::about({1, 0, 0}, 1.5707964f), {1, 1, 1}}.matrix(),
                                       .bounds = geom::bounds(yard.made[sheet].mesh)})
                           .has_value());
            scene::Extracted seen;
            scene::extract(yard.world, yard.view(), seen);
            mesh::Targets reference;
            reference.resize(static_cast<int>(width), static_cast<int>(height));
            mesh::Pass on_cpu;
            on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, yard.trees}, reference, as_device(options));
            const auto light = device->create(rhi::TextureDesc{rhi::Format::rgba16_float, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mesh.looks.light"});
            const auto depth = device->create(rhi::TextureDesc{rhi::Format::d32_float, width, height, rhi::TextureUsage::depth_target, "mesh.looks.depth"});
            if (!(expect(light.has_value() && depth.has_value()))) return;
            rhi::CommandList list;
            pass->record(list, yard.world, seen, yard.view(), yard.materials, *light, *depth, width, height, options);
            const auto submitted = device->submit(list);
            if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return;
            expect(device->wait(*submitted).has_value());
            const auto read = device->read(*light, rhi::Region{0, 0, width, height});
            static_cast<void>(device->wait_idle());
            device->destroy(*light), device->destroy(*depth);
            if (!(expect(read.has_value()) << (read ? "" : read.error().message))) return;
            std::vector<std::byte> shown(static_cast<std::size_t>(width) * height * 4);
            for (std::size_t pixel = 0; pixel < static_cast<std::size_t>(width) * height; ++pixel) {
                std::array<std::uint16_t, 4> halves{};
                std::memcpy(halves.data(), read->data() + pixel * 8, 8);
                const std::array<float, 3> wanted{reference.light[pixel].x, reference.light[pixel].y, reference.light[pixel].z};
                for (std::size_t channel = 0; channel < 3; ++channel)
                    shown[pixel * 4 + channel] = std::byte{level(of_half(halves[channel]))}, reference.colour[pixel * 4 + channel] = level(wanted[channel]);
            }
            keep(shown, glazed ? "yard-looks-glass" : "yard-looks-light");
            const Apart all = apart(reference, shown, false, 6);
            std::println("four looks onto the light{}: {} of {} pixels further than 6 levels from the reference ({:.3f}%), mean {:.3f}, worst {}", glazed ? " with a pane" : "", all.off, all.compared,
                         100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst);
            expect(eq(pass->last().glass, glazed ? 1u : 0u));
            expect(lt(static_cast<double>(all.off), 0.001 * static_cast<double>(all.compared)));
            expect(lt(all.mean, 0.1));
        }
    });

    // and developed: the lens's three spreads, the vignette, the grade, the grain and the dither, each the reference's
    add(suite, "mesh.develop", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        Yard yard;
        yard.materials[4].emissive = {9.0f, 5.0f, 1.6f};
        scene::Extracted seen;
        scene::extract(yard.world, yard.view(), seen);
        mesh::Targets reference;
        reference.resize(static_cast<int>(width), static_cast<int>(height));
        mesh::Pass on_cpu;
        on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, {}}, reference, as_device({.shadows = false}));
        auto pass = mesh::gpu::Pass::make(*device, false, true);
        if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return;
        if (!(expect(pass->load(yard.meshes).has_value()))) return;
        auto glow = mesh::gpu::Glow::make(*device);
        if (!(expect(glow.has_value()) << (glow ? "" : glow.error().message))) return;
        const auto of_light = [&](std::string_view label) {
            const auto made = device->create(rhi::TextureDesc{rhi::Format::rgba16_float, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, label});
            if (!(expect(made.has_value()) << (made ? "" : made.error().message))) return rhi::Texture{};
            return *made;
        };
        const rhi::Texture light = of_light("develop.light"), one = of_light("develop.one"), other = of_light("develop.other");
        const auto colour = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "develop.colour"});
        const auto depth = device->create(rhi::TextureDesc{rhi::Format::d32_float, width, height, rhi::TextureUsage::depth_target, "develop.depth"});
        if (!(expect(colour.has_value() && depth.has_value()))) return;
        const mesh::Bloom bloom{.threshold = 1, .radius = 6, .strength = 0.6f};
        const mesh::Grade grade{.contrast = 1.15f, .saturation = 0.8f, .shadows = {0.8f, 0.9f, 1.2f}, .lights = {1.1f, 1, 0.85f}};
        const std::array<std::pair<std::string_view, mesh::Develop>, 3> ways{{
            {"the lens's three spreads", {.bloom = {.threshold = 1, .radius = 6, .strength = 0.6f, .wide = true}}},
            {"vignette, grade and grain", {.vignette = 0.6f, .grade = grade, .grain = 0.08f, .frame = 41}},
            {"all, through the neutral curve, dithered", {.bloom = bloom, .vignette = 0.4f, .grade = grade, .grain = 0.05f, .frame = 1234567, .tone = {.exposure = 1.2f, .neutral = true, .dithered = true}}},
        }};
        mesh::Glow glow_on_cpu;
        for (const auto& [named, how] : ways) {
            mesh::Targets developed = reference;
            static_cast<void>(glow_on_cpu.show(reference.light, static_cast<int>(width), static_cast<int>(height), how, developed.colour));
            rhi::CommandList list;
            pass->record(list, yard.world, seen, yard.view(), yard.materials, light, *depth, width, height, {.shadows = false});
            glow->record(list, light, one, other, *colour, width, height, how);
            const auto submitted = device->submit(list);
            if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return;
            expect(device->wait(*submitted).has_value());
            const auto pixels = device->read(*colour, rhi::Region{0, 0, width, height});
            if (!(expect(pixels.has_value()) << (pixels ? "" : pixels.error().message))) return;
            keep(*pixels, "yard-develop");
            const Apart all = apart(developed, *pixels, false, 6);
            std::println("developed, {}: {} of {} pixels further than 6 levels from the reference ({:.3f}%), mean {:.3f}, worst {}", named, all.off, all.compared,
                         100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst);
            expect(lt(static_cast<double>(all.off), 0.001 * static_cast<double>(all.compared))) << named;
            expect(lt(all.mean, 0.2)) << named;
        }
        static_cast<void>(device->wait_idle());
        for (const rhi::Texture one_of : {light, one, other, *colour, *depth}) device->destroy(one_of);
    });

    add(suite, "mesh.glass", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        Yard yard(true);
        yard.made.push_back(*geom::clustered(geom::sheet(2.4f, 1.6f, 4, 4)));
        yard.meshes.clear(), yard.grown.clear(), yard.trees.clear();
        for (const geom::ClusteredMesh& one : yard.made) yard.meshes.push_back(&one), yard.grown.push_back(geom::bvh_of(one.mesh));
        for (const geom::Bvh& tree : yard.grown) yard.trees.push_back(&tree);
        const std::uint32_t first = static_cast<std::uint32_t>(yard.materials.size()), sheet = static_cast<std::uint32_t>(yard.made.size() - 1);
        yard.materials.push_back({.base = {1.0f, 0.8f, 0.45f}, .roughness = 0.05f, .two_sided = true, .transmission = 1});
        yard.materials.push_back({.base = {1, 1, 1}, .roughness = 0.08f, .transmission = 1, .thickness = 2, .attenuation = {0.95f, 0.55f, 0.3f}, .attenuation_distance = 2.5f});
        auto pass = mesh::gpu::Pass::make(*device, false, true);
        if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return;
        if (!(expect(pass->load(yard.meshes).has_value()))) return;
        pass->use(yard.materials);
        auto glow = mesh::gpu::Glow::make(*device);
        if (!(expect(glow.has_value()) << (glow ? "" : glow.error().message))) return;
        std::vector<rhi::Texture> all_made;
        const auto target = [&](rhi::Format format, std::string_view label) {
            const auto made = device->create(rhi::TextureDesc{format, width, height, rhi::is_depth(format) ? rhi::TextureUsage::depth_target : rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, label});
            if (!(expect(made.has_value()) << (made ? "" : made.error().message))) return rhi::Texture{};
            all_made.push_back(*made);
            return *made;
        };
        const rhi::Texture light = target(rhi::Format::rgba16_float, "mesh.light"), one = target(rhi::Format::rgba16_float, "mesh.glow.one"), other = target(rhi::Format::rgba16_float, "mesh.glow.other"),
                           colour = target(rhi::Format::rgba8_unorm, "mesh.colour"), depth = target(rhi::Format::d32_float, "mesh.depth");
        if (std::ranges::any_of(all_made, [](rhi::Texture made) { return !made; })) return;
        // The world as it stands, on the CPU and on the device.
        struct Drawn {
            mesh::Targets             reference;
            std::vector<std::byte>    pixels;
            mesh::gpu::Stats          told{};
        };
        const auto drawn = [&]() -> std::optional<Drawn> {
            Drawn made;
            scene::Extracted seen;
            scene::extract(yard.world, yard.view(), seen);
            made.reference.resize(static_cast<int>(width), static_cast<int>(height));
            mesh::Pass on_cpu;
            // The reference with the meshes' trees: the ball's way through it is the exact one (the device estimates it
            // from the far sides it draws).
            on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, yard.trees}, made.reference, as_device({.shadows = false}));
            mesh::Glow shown_on_cpu;
            shown_on_cpu.show(made.reference.light, static_cast<int>(width), static_cast<int>(height), {}, made.reference.colour);
            rhi::CommandList list;
            pass->record(list, yard.world, seen, yard.view(), yard.materials, light, depth, width, height, {.shadows = false});
            made.told = pass->last();
            glow->record(list, light, one, other, colour, width, height, {});
            const auto submitted = device->submit(list);
            if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return std::nullopt;
            expect(device->wait(*submitted).has_value());
            auto pixels = device->read(colour, rhi::Region{0, 0, width, height});
            if (!(expect(pixels.has_value()) << (pixels ? "" : pixels.error().message))) return std::nullopt;
            made.pixels = std::move(*pixels);
            return made;
        };
        // The yard alone first (red 107): where the device is already apart from the reference with no glass there.
        const std::optional<Drawn> alone = drawn();
        if (!alone) return;
        const math::Quat upright = math::Quat::about({1, 0, 0}, 1.5707964f);
        expect(yard.world.add({.id = 40, .mesh = sheet, .material = first, .world = math::Transform{{-1.3f, 0.1f, 2.2f}, math::Quat::about({0, 1, 0}, 0.3f) * upright, {1, 1, 1}}.matrix(),
                               .bounds = geom::bounds(yard.made[sheet].mesh)})
                   .has_value());
        expect(yard.world.add({.id = 41, .mesh = 2, .material = first + 1, .world = math::Transform{{1.5f, -0.2f, 2.0f}, {}, {0.8f, 0.8f, 0.8f}}.matrix(), .bounds = geom::bounds(yard.made[2].mesh)})
                   .has_value());
        const std::optional<Drawn> glassy = drawn();
        if (!glassy) return;
        const mesh::Targets& reference = glassy->reference;
        const std::vector<std::byte>* const pixels = &glassy->pixels;
        const auto told = glassy->told;
        keep(*pixels, "yard-glass");
        std::vector<std::byte> of_reference(reference.colour.size());
        std::memcpy(of_reference.data(), reference.colour.data(), reference.colour.size());
        keep(of_reference, "yard-glass-reference");
        expect(eq(told.glass, 2u) && gt(told.behind_sizes, 8u)) << told.glass << ' ' << told.behind_sizes;
        // Over all of it, and over the pixels the pane and the ball are seen at (the reference's own).
        const Apart all = apart(reference, *pixels, false, 6);
        std::array<std::size_t, 2> seen_at{}, off_at{};  // the pane's, the ball's
        std::array<double, 2> levels{};                   // their summed largest channel's difference
        std::size_t pane_rim = 0, pane_face = 0;
        std::vector<std::size_t> pane_face_at;
        for (std::size_t pixel = 0; pixel < reference.ids.size(); ++pixel) {
            const std::uint32_t is = reference.ids[pixel].draw;
            if (is == mesh::none || reference.draws[is].id < 40) continue;
            const std::size_t which = reference.draws[is].id == 40 ? 0 : 1;
            ++seen_at[which];
            int largest = 0;
            for (std::size_t channel = 0; channel < 3; ++channel)
                largest = std::max(largest, std::abs(static_cast<int>(reference.colour[pixel * 4 + channel]) - std::to_integer<int>((*pixels)[pixel * 4 + channel])));
            levels[which] += largest;
            for (std::size_t channel = 0; channel < 3; ++channel)
                if (std::abs(static_cast<int>(reference.colour[pixel * 4 + channel]) - std::to_integer<int>((*pixels)[pixel * 4 + channel])) > 6) {
                    ++off_at[which];
                    // Where on the pane (red 107): at its rim (a neighbour not the pane's) or on its face.
                    if (which == 0) {
                        const std::size_t x = pixel % width, y = pixel / width;
                        const auto pane_at = [&](std::size_t at) {
                            const std::uint32_t draw = reference.ids[at].draw;
                            return draw != mesh::none && reference.draws[draw].id == 40;
                        };
                        const bool rim = x == 0 || y == 0 || x + 1 == width || y + 1 == height || !pane_at(pixel - 1) || !pane_at(pixel + 1) ||
                                         !pane_at(pixel - width) || !pane_at(pixel + width);
                        ++(rim ? pane_rim : pane_face);
                        if (!rim) pane_face_at.push_back(pixel);
                    }
                    break;
                }
        }
        // The ball's box on the picture (the reference's pixels of it): a face pixel inside sees the ball through the pane.
        std::size_t left = width, top = height, right = 0, bottom = 0;
        for (std::size_t pixel = 0; pixel < reference.ids.size(); ++pixel) {
            const std::uint32_t draw = reference.ids[pixel].draw;
            if (draw == mesh::none || reference.draws[draw].id <= 40) continue;
            left = std::min(left, pixel % width), right = std::max(right, pixel % width);
            top = std::min(top, pixel / width), bottom = std::max(bottom, pixel / width);
        }
        const auto over_ball = std::ranges::count_if(pane_face_at, [&](std::size_t pixel) {
            const std::size_t x = pixel % width, y = pixel / width;
            return x >= left && x <= right && y >= top && y <= bottom;
        });
        // A face pixel the yard alone already has apart by more than 2 levels: what is behind the pane differs, not the pane.
        const auto apart_alone = std::ranges::count_if(pane_face_at, [&](std::size_t pixel) {
            int largest = 0;
            for (std::size_t channel = 0; channel < 3; ++channel)
                largest = std::max(largest, std::abs(static_cast<int>(alone->reference.colour[pixel * 4 + channel]) - std::to_integer<int>(alone->pixels[pixel * 4 + channel])));
            return largest > 2;
        });
        std::println("the pane's pixels past 6 levels: {} at its rim, {} on its face ({} within the ball's box, {} apart in the yard alone)", pane_rim, pane_face, over_ball, apart_alone);
        // Where the rest are, and how far apart (the reference's and the device's colours).
        for (const std::size_t pixel : pane_face_at | std::views::take(20))
            std::println("  face ({}, {}): reference {} {} {}, device {} {} {}", pixel % width, pixel / width, reference.colour[pixel * 4], reference.colour[pixel * 4 + 1], reference.colour[pixel * 4 + 2],
                         std::to_integer<int>((*pixels)[pixel * 4]), std::to_integer<int>((*pixels)[pixel * 4 + 1]), std::to_integer<int>((*pixels)[pixel * 4 + 2]));
        const std::size_t elsewhere = all.off - off_at[0] - off_at[1];
        const auto percent = [](std::size_t part, std::size_t whole) { return 100.0 * static_cast<double>(part) / static_cast<double>(std::max<std::size_t>(whole, 1)); };
        std::println("light through a pane and a ball of glass: {} of {} pixels further than 6 levels from the reference, mean {:.3f}, worst {}; elsewhere {}; the pane {} of {} ({:.2f}%); the ball {} of {} ({:.2f}%), mean {:.2f} levels; {} sizes kept",
                     all.off, all.compared, all.mean, all.worst, elsewhere, off_at[0], seen_at[0], percent(off_at[0], seen_at[0]), off_at[1], seen_at[1], percent(off_at[1], seen_at[1]),
                     levels[1] / static_cast<double>(std::max<std::size_t>(seen_at[1], 1)), told.behind_sizes);
        expect(gt(seen_at[0] + seen_at[1], std::size_t{4000})) << seen_at[0] + seen_at[1];
        // What is whole and the thin pane are the reference's: 3 of 129,600 pixels and none of the pane's on an RTX
        // 4080 and on lavapipe; 33 and 21 on SwiftShader (WebGPU, WebGL2) before the far sides were drawn.
        expect(lt(static_cast<double>(elsewhere), 0.0005 * static_cast<double>(all.compared)));
        expect(lt(static_cast<double>(off_at[0]), 0.002 * static_cast<double>(seen_at[0])));
        // The ball: the device estimates the way through from the far sides it draws and walks the way out over the
        // frame (Wyman 2005 and a march); the reference follows it exactly through the mesh's tree. Measured on an
        // RTX 4080 and on lavapipe alike: 688 of its 3,674 pixels further than 6 levels (18.7%), mean 11.9 levels —
        // read at the straight exit (as before the far sides) 2,547 (69.3%), mean 46.2. The rest is at its rim, where
        // the far side's picture runs out under the bent ray, and where the true ray meets the side of a thing the
        // eye does not see: red 87.
        expect(lt(static_cast<double>(off_at[1]), 0.19 * static_cast<double>(seen_at[1])));
        expect(lt(levels[1], 12.0 * static_cast<double>(seen_at[1])));
        static_cast<void>(device->wait_idle());
        for (const rhi::Texture made : all_made) device->destroy(made);
    });
    // surfaces seen through, on the device: panes of glass before the yard and before one another, one of them thinning across its picture, are the reference's — each pixel's light what the nearest hides of it, then the next of what is left, whatever order they are drawn in; they throw no shadow and are not who stops the eye
    add(suite, "mesh.through", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        Yard yard(true);
        yard.made.push_back(*geom::clustered(geom::sheet(3, 1.5f, 6, 3)));
        yard.meshes.clear(), yard.grown.clear(), yard.trees.clear();
        for (const geom::ClusteredMesh& one : yard.made) yard.meshes.push_back(&one), yard.grown.push_back(geom::bvh_of(one.mesh));
        for (const geom::Bvh& tree : yard.grown) yard.trees.push_back(&tree);
        // A picture that hides less and less from left to right: all of the pane's light at its left, none at its right.
        std::vector<std::uint8_t> bytes(64 * 16 * 4, 0);
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 64; ++x) {
                const std::size_t at = static_cast<std::size_t>(y * 64 + x) * 4;
                bytes[at] = 255, bytes[at + 1] = 236, bytes[at + 2] = 200, bytes[at + 3] = static_cast<std::uint8_t>(255 - x * 4);
            }
        const mesh::Texture thinning = *mesh::Texture::made(bytes, 64, 16);
        const std::array<const mesh::Texture*, 1> textures{&thinning};
        const std::uint32_t first = static_cast<std::uint32_t>(yard.materials.size()), sheet = static_cast<std::uint32_t>(yard.made.size() - 1);
        yard.materials.push_back({.base = {0.2f, 0.5f, 0.9f}, .roughness = 0.3f, .opacity = 0.35f, .two_sided = true, .see_through = true});
        yard.materials.push_back({.base = {0.9f, 0.25f, 0.2f}, .roughness = 0.5f, .opacity = 0.6f, .two_sided = true, .see_through = true});
        yard.materials.push_back({.base = {0.3f, 0.85f, 0.4f}, .roughness = 0.5f, .opacity = 0.5f, .two_sided = true, .see_through = true});
        yard.materials.push_back({.base = {1, 1, 1}, .texture = 0, .opacity = 0.9f, .two_sided = true, .see_through = true});
        // Stood up before the eye one behind another and aside of one another — given the farthest first, then the
        // nearest, then the two between: where they are over one another the order they are laid in is their depths'.
        const math::Quat upright = math::Quat::about({1, 0, 0}, 1.5707964f);
        const auto pane = [&](scene::Id id, std::uint32_t material, math::Vec3 at, float turned) {
            expect(yard.world.add({.id = id, .mesh = sheet, .material = first + material, .world = math::Transform{at, math::Quat::about({0, 1, 0}, turned) * upright, {1, 1, 1}}.matrix(), .bounds = geom::bounds(yard.made[sheet].mesh)}).has_value());
        };
        pane(30, 2, {0.6f, 0.2f, 1.2f}, -0.2f), pane(31, 0, {-0.1f, 0.1f, 3.4f}, 0.15f), pane(32, 1, {0.3f, 0.5f, 2.3f}, 0.0f), pane(33, 3, {2.6f, -0.2f, 2.9f}, -0.5f);
        scene::Extracted seen;
        scene::extract(yard.world, yard.view(), seen);
        auto pass = mesh::gpu::Pass::make(*device, false, true);
        if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return;
        if (!(expect(pass->load(yard.meshes).has_value()))) return;
        const auto loaded = pass->load_textures(textures);
        if (!(expect(loaded.has_value()) << (loaded ? "" : loaded.error().message))) return;
        pass->use(yard.materials);
        auto glow = mesh::gpu::Glow::make(*device);
        if (!(expect(glow.has_value()) << (glow ? "" : glow.error().message))) return;
        std::vector<rhi::Texture> all_made;
        const auto target = [&](rhi::Format format, std::uint32_t wide, std::uint32_t high, std::string_view label) {
            const auto made = device->create(rhi::TextureDesc{format, wide, high, rhi::is_depth(format) ? rhi::TextureUsage::depth_target : rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, label});
            if (!(expect(made.has_value()) << (made ? "" : made.error().message))) return rhi::Texture{};
            all_made.push_back(*made);
            return *made;
        };
        const rhi::Texture light = target(rhi::Format::rgba16_float, width, height, "mesh.light"), one = target(rhi::Format::rgba16_float, width, height, "mesh.glow.one"),
                           other = target(rhi::Format::rgba16_float, width, height, "mesh.glow.other"), colour = target(rhi::Format::rgba8_unorm, width, height, "mesh.colour"),
                           depth = target(rhi::Format::d32_float, width, height, "mesh.depth"), who = target(rhi::Format::r32_float, width, height, "mesh.who");
        mesh::gpu::Shadows shadows{.size = 2048, .distance = 30};
        shadows.map = target(rhi::Format::r32_float, shadows.size, shadows.size, "mesh.shadow"), shadows.depth = target(rhi::Format::d32_float, shadows.size, shadows.size, "mesh.shadow.depth");
        mesh::gpu::Layers layers;
        layers.behind = target(rhi::Format::r32_float, width, height, "mesh.through.behind"), layers.deep[0] = target(rhi::Format::r32_float, width, height, "mesh.through.deep.0");
        layers.deep[1] = target(rhi::Format::r32_float, width, height, "mesh.through.deep.1"), layers.depth = target(rhi::Format::d32_float, width, height, "mesh.through.depth");
        layers.layer = target(rhi::Format::rgba16_float, width, height, "mesh.through.layer"), layers.gathered = target(rhi::Format::rgba16_float, width, height, "mesh.through.gathered");
        if (std::ranges::any_of(all_made, [](rhi::Texture made) { return !made; }) || all_made.size() != 14) return;
        bool shadowed = false;
        mesh::Options asked;
        mesh::gpu::Stats told;
        const auto drawn = [&](const mesh::gpu::Layers* with, bool named) {
            rhi::CommandList list;
            asked.shadows = shadowed;
            pass->record(list, yard.world, seen, yard.view(), yard.materials, light, depth, width, height, asked, &shadows, with);
            told = pass->last();
            glow->record(list, light, one, other, colour, width, height, {});
            if (named) pass->record_who(list, yard.world, seen, yard.view(), who, depth, width, height);
            const auto submitted = device->submit(list);
            if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return std::vector<std::byte>{};
            expect(device->wait(*submitted).has_value());
            auto pixels = device->read(colour, rhi::Region{0, 0, width, height});
            if (!(expect(pixels.has_value()) << (pixels ? "" : pixels.error().message))) return std::vector<std::byte>{};
            return std::move(*pixels);
        };
        // Twice: without shadows — the laying over by itself — and with the sun's, which the panes take and do not throw.
        std::array<std::size_t, 5> compared_bare{};
        std::vector<std::byte> pixels_bare;
        std::vector<std::uint8_t> panes;
        const auto against = [&] {
            mesh::Targets reference;
            reference.resize(static_cast<int>(width), static_cast<int>(height));
            mesh::Pass on_cpu;
            on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, yard.trees, textures}, reference, as_device({.shadows = shadowed}));
            mesh::Glow shown_on_cpu;
            shown_on_cpu.show(reference.light, static_cast<int>(width), static_cast<int>(height), {}, reference.colour);
            // How many of them are over one another, a pixel: the reference's own count.
            std::array<std::size_t, 6> deep{};
            panes.assign(std::size_t{width} * height, 0);
            for (const mesh::Through& one : reference.through) ++panes[one.pixel];
            for (const std::uint8_t count : panes) ++deep[std::min<std::size_t>(count, 5)];
            expect(gt(deep[1], std::size_t{5000}) && gt(deep[2], std::size_t{3000}) && gt(deep[3], std::size_t{500}) && gt(deep[4], std::size_t{300}) && eq(deep[5], std::size_t{0}))
                << deep[1] << ' ' << deep[2] << ' ' << deep[3] << ' ' << deep[4] << ' ' << deep[5];

            const std::vector<std::byte> pixels = drawn(&layers, true);
            if (pixels.empty()) return false;
            expect(eq(told.through, 4u) && eq(told.layers, 4u) && eq(told.through_whole, 0u)) << told.through << ' ' << told.layers << ' ' << told.through_whole;
            keep(pixels, shadowed ? "yard-panes-shadowed" : "yard-panes");
            std::vector<std::byte> of_reference(reference.colour.size());
            std::memcpy(of_reference.data(), reference.colour.data(), reference.colour.size());
            keep(of_reference, shadowed ? "yard-panes-shadowed-reference" : "yard-panes-reference");
            // Who stops the eye: never a pane (the pass that names instances, against the reference's names).
            const auto by_instance = device->read(who, rhi::Region{0, 0, width, height});
            if (!(expect(by_instance.has_value()))) return false;
            std::size_t named_a_pane = 0, named_another = 0;
            for (std::size_t pixel = 0; pixel < reference.ids.size(); ++pixel) {
                float instance = 0;
                std::memcpy(&instance, by_instance->data() + pixel * 4, 4);
                const std::uint32_t is = reference.ids[pixel].draw;
                const float is_instance = is == mesh::none ? 0.0f : static_cast<float>((reference.draws[is].id & 0xffffffu) + 1);
                named_a_pane += instance >= 31 && instance <= 34, named_another += instance != is_instance;
            }
            // The picture: over all of it, and over the pixels a pane is seen at — by how many are over one another.
            const Apart all = apart(reference, pixels, false, 6);
            // Within: a pixel whose eight neighbours have the same panes over the same thing — no edge of anything
            // goes through it, so what it shows is the laying over itself, not where an edge fell.
            std::array<std::size_t, 5> off{}, compared{}, off_within{}, within{};
            std::array<double, 5> sum{};
            const auto same_about = [&](std::uint32_t x, std::uint32_t y) {
                if (x == 0 || y == 0 || x + 1 == width || y + 1 == height) return false;
                const std::size_t pixel = std::size_t{y} * width + x;
                for (int down = -1; down <= 1; ++down)
                    for (int across = -1; across <= 1; ++across) {
                        const std::size_t beside = static_cast<std::size_t>(static_cast<int>(y) + down) * width + static_cast<std::size_t>(static_cast<int>(x) + across);
                        if (panes[beside] != panes[pixel] || reference.ids[beside].draw != reference.ids[pixel].draw) return false;
                    }
                return true;
            };
            for (std::uint32_t y = 0; y < height; ++y)
                for (std::uint32_t x = 0; x < width; ++x) {
                    const std::size_t pixel = std::size_t{y} * width + x, count = std::min<std::size_t>(panes[pixel], 4);
                    int most = 0;
                    for (std::size_t channel = 0; channel < 3; ++channel) most = std::max(most, std::abs(static_cast<int>(reference.colour[pixel * 4 + channel]) - std::to_integer<int>(pixels[pixel * 4 + channel])));
                    ++compared[count], off[count] += most > 6, sum[count] += most;
                    if (same_about(x, y)) ++within[count], off_within[count] += most > 6;
                }
            std::println("panes seen through, four of them, up to four over one another{}: {} of {} pixels further than 6 levels from the reference ({:.2f}%), mean {:.3f}, worst {}; behind one pane {} of {} "
                         "(a pixel's largest difference {:.2f} on average), behind two {} of {} ({:.2f}), behind three {} of {} ({:.2f}), behind four {} of {} ({:.2f}), with none {} of {}; away from every edge {} of {}, {} of {}, {} of {}, {} of {}; the pass that names who stops the eye names a "
                         "pane at {} pixels, another than the reference at {}",
                         shadowed ? ", with the sun's shadows by its map" : "", all.off, all.compared, 100.0 * static_cast<double>(all.off) / static_cast<double>(all.compared), all.mean, all.worst, off[1], compared[1], sum[1] / static_cast<double>(compared[1]), off[2],
                         compared[2], sum[2] / static_cast<double>(compared[2]), off[3], compared[3], sum[3] / static_cast<double>(compared[3]), off[4], compared[4], sum[4] / static_cast<double>(compared[4]), off[0], compared[0], off_within[1], within[1], off_within[2], within[2], off_within[3], within[3], off_within[4], within[4], named_a_pane, named_another);
            expect(eq(named_a_pane, std::size_t{0}));
            expect(lt(static_cast<double>(named_another), 0.001 * width * height));
            expect(lt(static_cast<double>(all.off), 0.002 * static_cast<double>(all.compared)));
            expect(lt(all.mean, 0.2));
            // Away from every edge the laying over is the reference's, however many are over one another. (With the
            // sun's shadows a shadow's edge crosses the panes too: the map's against the reference's ray, as everywhere.)
            for (const std::size_t count : {std::size_t{1}, std::size_t{2}, std::size_t{3}, std::size_t{4}})
                expect(gt(within[count], std::size_t{200}) && lt(static_cast<double>(off_within[count]), (shadowed ? 0.05 : 0.0005) * static_cast<double>(within[count]))) << count << ' ' << off_within[count] << ' ' << within[count];
            if (!shadowed) compared_bare = compared, pixels_bare = pixels;
            return true;
        };
        if (!against()) return;
        shadowed = true;
        if (!against()) return;
        shadowed = false;
        // One layer only: a pixel keeps its nearest pane and loses the others — where one pane is, nothing changes.
        layers.count = 1;
        const std::vector<std::byte> nearest_only = drawn(&layers, false);
        if (nearest_only.empty()) return;
        std::array<std::size_t, 5> changed{};
        for (std::size_t pixel = 0; pixel < panes.size(); ++pixel)
            changed[std::min<std::size_t>(panes[pixel], 4)] += std::memcmp(nearest_only.data() + pixel * 4, pixels_bare.data() + pixel * 4, 3) != 0;
        expect(eq(told.layers, 1u));
        expect(eq(changed[0], std::size_t{0}) && lt(static_cast<double>(changed[1]), 0.005 * static_cast<double>(compared_bare[1])) && gt(static_cast<double>(changed[3] + changed[4]), 0.9 * static_cast<double>(compared_bare[3] + compared_bare[4])))
            << changed[0] << ' ' << changed[1] << ' ' << changed[2] << ' ' << changed[3] << ' ' << changed[4];
        // With no layers given they are drawn whole, and say so.
        const std::vector<std::byte> whole = drawn(nullptr, false);
        expect(eq(told.through, 4u) && eq(told.through_whole, 4u) && eq(told.layers, 0u));
        std::println("with one layer {} of {} pixels behind one pane change, {} of {} behind two, {} of {} behind three, {} of {} behind four; drawn whole {} draws", changed[1], compared_bare[1], changed[2], compared_bare[2], changed[3],
                     compared_bare[3], changed[4], compared_bare[4], told.through_whole);
        // The layers' pipelines are each made at the first frame that lays a pane: those of the shader that reads the
        // surroundings' picture, and of the one that walks the trees.
        std::vector<float> sky(64 * 32 * 3, 0.4f);
        const auto surroundings = mesh::Surroundings::made(sky, 64, 32);
        if (!(expect(surroundings.has_value()))) return;
        if (!(expect(pass->load_surroundings(&*surroundings).has_value()))) return;
        layers.count = 4;
        for (const bool rays : {false, true}) {
            if (rays)
                for (std::uint32_t which = 0; which < yard.meshes.size(); ++which) expect(pass->cast(which, yard.grown[which], *yard.meshes[which]).has_value());
            asked = rays ? mesh::Options{} : mesh::Options{.environment = {.on = true, .picture = &*surroundings}};
            shadowed = rays;
            mesh::Targets reference;
            reference.resize(static_cast<int>(width), static_cast<int>(height));
            mesh::Options by_it = asked;
            by_it.shadows = shadowed;
            mesh::Pass on_cpu;
            on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, yard.trees, textures}, reference, as_device(by_it));
            mesh::Glow shown_on_cpu;
            shown_on_cpu.show(reference.light, static_cast<int>(width), static_cast<int>(height), {}, reference.colour);
            const std::vector<std::byte> laid = drawn(&layers, false);
            if (laid.empty()) return;
            const Apart all = apart(reference, laid, false, 6);
            keep(laid, rays ? "yard-panes-rays" : "yard-panes-about");
            std::println("the panes {}: {} draws in {} layers, {} drawn whole; {} of {} pixels further than 6 levels from the reference, mean {:.3f}, worst {}", rays ? "with rays" : "lit by a picture", told.through,
                         told.layers, told.through_whole, all.off, all.compared, all.mean, all.worst);
            expect(eq(told.through, 4u) && eq(told.layers, 4u) && eq(told.through_whole, 0u));
            expect(lt(static_cast<double>(all.off), 0.002 * static_cast<double>(all.compared)));
            expect(lt(all.mean, 0.2));
        }
        static_cast<void>(device->wait_idle());
        for (const rhi::Texture made : all_made) device->destroy(made);
    });
    // a solid seen through that lets light through, in a frame with a solid of glass too: its layer goes the thickness
    // its material gives (the layers' slots hold the layers' depths, not the far sides), as the reference does with no
    // tree to walk
    add(suite, "mesh.through.solid", [](Rig& rig) {
        rhi::Device* const device = &rig.device;
        Yard yard(true);
        const std::uint32_t first = static_cast<std::uint32_t>(yard.materials.size());
        yard.materials.push_back({.base = {1, 1, 1}, .roughness = 0.08f, .transmission = 1, .thickness = 1.6f});
        yard.materials.push_back({.base = {0.6f, 0.95f, 0.7f}, .roughness = 0.08f, .opacity = 0.8f, .see_through = true, .transmission = 1, .thickness = 1.6f});
        expect(yard.world.add({.id = 40, .mesh = 2, .material = first, .world = math::Transform{{-1.7f, 0.0f, 2.2f}, {}, {0.75f, 0.75f, 0.75f}}.matrix(), .bounds = geom::bounds(yard.made[2].mesh)}).has_value());
        expect(yard.world.add({.id = 41, .mesh = 2, .material = first + 1, .world = math::Transform{{1.6f, 0.0f, 2.2f}, {}, {0.75f, 0.75f, 0.75f}}.matrix(), .bounds = geom::bounds(yard.made[2].mesh)}).has_value());
        scene::Extracted seen;
        scene::extract(yard.world, yard.view(), seen);
        auto pass = mesh::gpu::Pass::make(*device, false, true);
        if (!(expect(pass.has_value()) << (pass ? "" : pass.error().message))) return;
        if (!(expect(pass->load(yard.meshes).has_value()))) return;
        pass->use(yard.materials);
        auto glow = mesh::gpu::Glow::make(*device);
        if (!(expect(glow.has_value()) << (glow ? "" : glow.error().message))) return;
        std::vector<rhi::Texture> all_made;
        const auto target = [&](rhi::Format format, std::string_view label) {
            const auto made = device->create(rhi::TextureDesc{format, width, height, rhi::is_depth(format) ? rhi::TextureUsage::depth_target : rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, label});
            if (!(expect(made.has_value()) << (made ? "" : made.error().message))) return rhi::Texture{};
            all_made.push_back(*made);
            return *made;
        };
        const rhi::Texture light = target(rhi::Format::rgba16_float, "mesh.light"), one = target(rhi::Format::rgba16_float, "mesh.glow.one"), other = target(rhi::Format::rgba16_float, "mesh.glow.other"),
                           colour = target(rhi::Format::rgba8_unorm, "mesh.colour"), depth = target(rhi::Format::d32_float, "mesh.depth");
        mesh::gpu::Layers layers;
        layers.behind = target(rhi::Format::r32_float, "mesh.through.behind"), layers.deep[0] = target(rhi::Format::r32_float, "mesh.through.deep.0");
        layers.deep[1] = target(rhi::Format::r32_float, "mesh.through.deep.1"), layers.depth = target(rhi::Format::d32_float, "mesh.through.depth");
        layers.layer = target(rhi::Format::rgba16_float, "mesh.through.layer"), layers.gathered = target(rhi::Format::rgba16_float, "mesh.through.gathered");
        if (std::ranges::any_of(all_made, [](rhi::Texture made) { return !made; })) return;
        mesh::Targets reference;
        reference.resize(static_cast<int>(width), static_cast<int>(height));
        mesh::Pass on_cpu;
        on_cpu.draw(yard.world, seen, yard.view(), {yard.meshes, yard.materials, {}}, reference, as_device({.shadows = false}));
        mesh::Glow shown_on_cpu;
        shown_on_cpu.show(reference.light, static_cast<int>(width), static_cast<int>(height), {}, reference.colour);
        rhi::CommandList list;
        pass->record(list, yard.world, seen, yard.view(), yard.materials, light, depth, width, height, {.shadows = false}, nullptr, &layers);
        const mesh::gpu::Stats told = pass->last();
        glow->record(list, light, one, other, colour, width, height, {});
        const auto submitted = device->submit(list);
        if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return;
        expect(device->wait(*submitted).has_value());
        const auto pixels = device->read(colour, rhi::Region{0, 0, width, height});
        if (!(expect(pixels.has_value()) << (pixels ? "" : pixels.error().message))) return;
        keep(*pixels, "yard-through-solid");
        std::vector<std::byte> of_reference(reference.colour.size());
        std::memcpy(of_reference.data(), reference.colour.data(), reference.colour.size());
        keep(of_reference, "yard-through-solid-reference");
        expect(eq(told.through, 1u) && eq(told.layers, 4u) && eq(told.glass, 2u)) << told.through << ' ' << told.layers << ' ' << told.glass;
        // The pixels within the ball seen through (the reference's own: each of its eight neighbours is its too).
        std::vector<bool> its(std::size_t{width} * height, false);
        for (const mesh::Through& laid : reference.through) its[laid.pixel] = true;
        std::size_t within = 0, off = 0;
        double levels = 0;
        for (std::uint32_t y = 1; y + 1 < height; ++y)
            for (std::uint32_t x = 1; x + 1 < width; ++x) {
                const std::size_t pixel = std::size_t{y} * width + x;
                bool inside = true;
                for (int down = -1; down <= 1; ++down)
                    for (int across = -1; across <= 1; ++across) inside = inside && its[static_cast<std::size_t>(static_cast<int>(pixel) + down * static_cast<int>(width) + across)];
                if (!inside) continue;
                int most = 0;
                for (std::size_t channel = 0; channel < 3; ++channel) most = std::max(most, std::abs(static_cast<int>(reference.colour[pixel * 4 + channel]) - std::to_integer<int>((*pixels)[pixel * 4 + channel])));
                ++within, off += most > 6, levels += most;
            }
        std::println("a ball seen through beside a ball of glass: {} of its {} pixels further than 6 levels from the reference, {:.2f} levels on average", off, within, levels / static_cast<double>(std::max<std::size_t>(within, 1)));
        expect(gt(within, std::size_t{1500})) << within;
        expect(lt(static_cast<double>(off), 0.002 * static_cast<double>(within))) << off << " of " << within;
        static_cast<void>(device->wait_idle());
        for (const rhi::Texture made : all_made) device->destroy(made);
    });
    return suite;
}

}  // namespace

mlibs::rhi::ShaderFormats shader_formats() { return Pass::shader_formats(); }

std::vector<std::string> cases() {
    std::vector<std::string> out;
    for (const Listed& one : suite_of()) out.push_back(one.id);
    return out;
}

void declare(rhi::Device& device, mlibs::cts::Against who, Options options, std::source_location at) {
    if (who.subject.empty()) who.subject = device.caps().device;
    // What the device has, as the cases ask it: the runner's answer where it gave one, and the device's own.
    who.has = [&device, given = std::move(who.has)](std::string_view capability) {
        if (capability == "blocks") return mesh::gpu::blocks_of(device.caps()) != mesh::Blocks::none;
        return !given || given(capability);
    };
    Rig rig{device};
    Cases all = suite_of();
    mlibs::cts::against(
        std::move(who),
        [&rig, &all, &options, at] {
            for (Listed& one : all)
                mlibs::cts::declare({.id = std::move(one.id), .contract = "mrender.mesh.gpu@1", .level = mlibs::cts::Level::tolerance, .needs = std::move(one.needs),
                                     .body = [&rig, &options, body = std::move(one.body)](mlibs::cts::Check& check) {
                                         current = &check, scratch = &options.scratch, device_subpixel_bits = rig.device.caps().subpixel_bits;
                                         body(rig);
                                         current = nullptr, scratch = nullptr, device_subpixel_bits = 8;
                                     }},
                                    at);
        },
        at);
}

}  // namespace mrender::mesh::gpu::cts
