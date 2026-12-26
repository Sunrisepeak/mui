module mrender.particle.gpu.cts;

import std;
import mlibs.rhi;
import mlibs.cts;
import mlibs.math;
import mlibs.geom;
import mrender.particle.gpu;
import mrender.mesh.gpu;

namespace mrender::particle::gpu::cts {

namespace particle = mrender::particle;
namespace mesh = mrender::mesh;
namespace scene = mrender::scene;
namespace math = mlibs::math;
namespace geom = mlibs::geom;
namespace rhi = mlibs::rhi;

namespace {

thread_local mlibs::cts::Check* current = nullptr;

// `expect(found) << "why"`: a check of the running case's, said as it is made (mlibs.cts's Said).
mlibs::cts::Said expect(bool held, std::source_location at = std::source_location::current()) {
    return {current, held, at};
}

constexpr std::uint32_t width = 320, height = 180;

// A floor and a wall behind it, grey; the sun; the eye a little above the floor looking at the wall. All of it
// `size` times as large as it is told here.
struct Room {
    std::vector<geom::ClusteredMesh> made;
    std::vector<const geom::ClusteredMesh*> meshes;
    std::vector<mesh::Material> materials{{{0.4f, 0.4f, 0.4f}, {}}};
    scene::Scene world;
    scene::View view;
    explicit Room(float size = 1)
        : view{.view = math::look_at(math::Vec3{0, 1, 4} * size, math::Vec3{0, 0.6f, -2} * size, {0, 1, 0}),
               .projection = math::perspective(1.0f, static_cast<float>(width) / height, 0.1f * size, 100.0f * size)} {
        made.push_back(*geom::clustered(geom::sheet(20 * size, 20 * size, 2, 2)));
        meshes.push_back(&made[0]);
        expect(world.add({.id = 1, .mesh = 0, .material = 0, .world = math::Mat4{}, .bounds = geom::bounds(made[0].mesh)}).has_value());
        expect(world.add({.id = 2, .mesh = 0, .material = 0, .world = math::translation(math::Vec3{0, 0, -3} * size) * math::rotation(math::Quat::about({1, 0, 0}, 1.5707964f)), .bounds = geom::bounds(made[0].mesh)}).has_value());
        expect(world.add(scene::Light{.id = 1, .kind = scene::LightKind::sun, .colour = {1, 1, 1}, .intensity = 0.8f, .toward = {-0.3f, -1, -0.4f}}).has_value());
    }
};

// Sparks over the floor (added, some brighter than white), and puffs (laid over) — two of them touching the wall,
// one through the floor. Made the same way every time.
struct Particles {
    std::vector<particle::Particle> sparks, puffs;
    Particles() {
        std::uint64_t seed = 7;
        const auto unit = [&] {
            seed = seed * 6364136223846793005ull + 1442695040888963407ull;
            return static_cast<float>(seed >> 40) / static_cast<float>(1ull << 24);
        };
        for (std::uint32_t index = 0; index < 120; ++index)
            sparks.push_back({.at = {unit() * 4 - 2, 0.1f + unit() * 1.5f, unit() * 3 - 2.5f}, .size = 0.04f + unit() * 0.08f, .colour = {2.5f, 1.2f + unit(), 0.3f, 1}, .id = index});
        for (std::uint32_t index = 0; index < 24; ++index)
            puffs.push_back({.at = {unit() * 3 - 1.5f, 0.2f + unit() * 1.2f, -2.95f + unit() * 2}, .size = 0.3f + unit() * 0.5f, .colour = {0.6f, 0.62f, 0.66f, 0.35f + unit() * 0.4f}, .turn = unit() * 6, .id = index});
        puffs.push_back({.at = {0.3f, 0.02f, -0.5f}, .size = 0.8f, .colour = {0.5f, 0.5f, 0.5f, 0.6f}, .id = 99});  // half through the floor
    }
};

float of_half(std::uint16_t half) {
    const std::uint32_t sign = (half & 0x8000u) << 16, exponent = (half >> 10) & 0x1fu, fraction = half & 0x3ffu;
    if (exponent == 0) return (sign ? -1.0f : 1.0f) * std::ldexp(static_cast<float>(fraction), -24);
    return std::bit_cast<float>(sign | ((exponent + 112) << 23) | (fraction << 13));
}

// The device's frame of light: the meshes, then (unless none) the batches over it.
std::optional<std::vector<math::Vec3>> on_device(rhi::Device& device, const Room& room, std::span<const particle::Batch> batches, const std::optional<particle::Moment>& moment = {}) {
    auto meshes = mesh::gpu::Pass::make(device, false, true);
    auto particles = Pass::make(device);
    if (!(expect(meshes.has_value() && particles.has_value()) << (meshes ? (particles ? "" : particles.error().message) : meshes.error().message))) return std::nullopt;
    if (!expect(meshes->load(room.meshes).has_value())) return std::nullopt;
    meshes->use(room.materials);
    const auto target = [&](rhi::Format format, rhi::TextureUsage usage, const char* label) { return device.create(rhi::TextureDesc{format, width, height, usage, label}); };
    const auto sampled_target = rhi::TextureUsage::color_target | rhi::TextureUsage::sampled;
    const auto light = target(rhi::Format::rgba16_float, sampled_target, "particle.light"), surface = target(rhi::Format::rgba16_float, sampled_target, "particle.surface");
    const auto depth = target(rhi::Format::d32_float, rhi::TextureUsage::depth_target, "particle.depth");
    if (!expect(light.has_value() && surface.has_value() && depth.has_value())) return std::nullopt;
    scene::Extracted seen;
    scene::extract(room.world, room.view, seen);
    rhi::CommandList list;
    const mesh::Options options{.shadows = false};
    meshes->record(list, room.world, seen, room.view, room.materials, *light, *depth, width, height, options);
    meshes->record_surface(list, room.world, seen, room.view, *surface, *depth, width, height, options);
    if (!batches.empty()) {
        const auto recorded = particles->record(list, batches, room.view, *light, *surface, width, height, moment);
        if (!(expect(recorded.has_value()) << (recorded ? "" : recorded.error().message))) return std::nullopt;
    }
    const auto submitted = device.submit(list);
    if (!(expect(submitted.has_value()) << (submitted ? "" : submitted.error().message))) return std::nullopt;
    expect(device.wait(*submitted).has_value());
    const auto read = device.read(*light, rhi::Region{0, 0, width, height});
    if (!expect(read.has_value())) return std::nullopt;
    std::vector<math::Vec3> out(static_cast<std::size_t>(width) * height);
    for (std::size_t pixel = 0; pixel < out.size(); ++pixel) {
        std::array<std::uint16_t, 3> halves{};
        std::memcpy(halves.data(), read->data() + pixel * 8, 6);
        out[pixel] = {of_half(halves[0]), of_half(halves[1]), of_half(halves[2])};
    }
    static_cast<void>(device.wait_idle());
    device.destroy(*light), device.destroy(*surface), device.destroy(*depth);
    return out;
}
// The room as the device rasterizes it (its corners kept to `subpixel_bits`, rhi::Caps; red 107), the particles over it.
std::vector<math::Vec3> on_cpu(const Room& room, std::span<const particle::Batch> batches, std::uint32_t subpixel_bits, const std::optional<particle::Moment>& moment = {}) {
    mesh::Targets frame;
    frame.resize(static_cast<int>(width), static_cast<int>(height));
    scene::Extracted seen;
    scene::extract(room.world, room.view, seen);
    mesh::Pass pass;
    pass.draw(room.world, seen, room.view, {room.meshes, room.materials}, frame, {.shadows = false, .subpixel_bits = subpixel_bits});
    particle::draw(batches, room.view, frame, moment);
    return frame.light;
}

struct Rig {
    rhi::Device& device;
};
// What the particles change on the device against what they change in the reference: pixels changed, those further
// than 2% (of the change's largest part, at least 0.02), the mean and the worst.
struct Compared {
    std::size_t changed = 0, off = 0;
    double      mean = 0, worst = 0;
};
std::optional<Compared> compared(Rig& rig, const Room& room, std::span<const particle::Batch> batches, std::string_view what, const std::optional<particle::Moment>& moment = {}) {
    const auto bare = on_device(rig.device, room, {}), drawn = on_device(rig.device, room, batches, moment);
    if (!bare || !drawn) return std::nullopt;
    const std::uint32_t bits = rig.device.caps().subpixel_bits;
    const std::vector<math::Vec3> reference_bare = on_cpu(room, {}, bits), reference = on_cpu(room, batches, bits, moment);
    Compared out;
    double sum = 0;
    for (std::size_t pixel = 0; pixel < reference.size(); ++pixel) {
        const math::Vec3 truth = reference[pixel] - reference_bare[pixel], device_change = (*drawn)[pixel] - (*bare)[pixel];
        if (math::length(truth) < 1e-3f && math::length(device_change) < 1e-3f) continue;
        ++out.changed;
        const float apart = std::max({std::abs(truth.x - device_change.x), std::abs(truth.y - device_change.y), std::abs(truth.z - device_change.z)});
        const float allowed = 0.02f + 0.02f * std::max({std::abs(truth.x), std::abs(truth.y), std::abs(truth.z)});
        out.off += apart > allowed, sum += apart, out.worst = std::max(out.worst, static_cast<double>(apart));
    }
    out.mean = out.changed ? sum / static_cast<double>(out.changed) : 0.0;
    std::println("{} on {}: {} pixels changed; {} further than 2% from the reference's change ({:.2f}%), mean {:.4f}, worst {:.3f}", what, rig.device.caps().device, out.changed, out.off,
                 out.changed ? 100.0 * static_cast<double>(out.off) / static_cast<double>(out.changed) : 0.0, out.mean, out.worst);
    return out;
}

// A puff (a soft round cloud, its cover falling from the middle out, grey with a lighter top) and a spark's ring,
// 64 × 64 — read at many sizes as the particles near and leave the eye.
struct Pictures {
    mesh::Texture puff, ring;
    Pictures() {
        std::vector<std::uint8_t> puffed(64 * 64 * 4, 0), ringed(64 * 64 * 4, 0);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                const float radius = std::hypot(x + 0.5f - 32, y + 0.5f - 32) / 32;
                const std::size_t at = static_cast<std::size_t>(y * 64 + x) * 4;
                const float there = std::clamp(1 - radius, 0.0f, 1.0f);
                const auto byte = [](float value) { return static_cast<std::uint8_t>(std::clamp(value, 0.0f, 1.0f) * 255 + 0.5f); };
                puffed[at] = puffed[at + 1] = byte(0.55f + 0.35f * (1 - static_cast<float>(y) / 63)), puffed[at + 2] = byte(0.65f), puffed[at + 3] = byte(there * there * 1.4f);
                const float band = std::clamp(1 - std::abs(radius - 0.7f) * 6, 0.0f, 1.0f);
                ringed[at] = ringed[at + 1] = ringed[at + 2] = 255, ringed[at + 3] = byte(band);
            }
        puff = *mesh::Texture::made(puffed, 64, 64), ring = *mesh::Texture::made(ringed, 64, 64);
    }
};

struct Listed {
    std::string               id;
    std::function<void(Rig&)> body;
};
using Cases = std::vector<Listed>;

Cases suite_of() {
    Cases suite;
    // what the particles add to the frame on the device is what they add in the reference: sparks added, puffs laid over the farthest first, soft at the wall and the floor
    suite.push_back({"particle.room", [](Rig& rig) {
        const Room room;
        const Particles made;
        const std::array<particle::Batch, 2> batches{particle::Batch{.particles = made.sparks, .blend = particle::Blend::add, .soft = 0.05f, .id = 40},
                                                     particle::Batch{.particles = made.puffs, .blend = particle::Blend::over, .soft = 0.4f, .id = 41}};
        const auto found = compared(rig, room, batches, "particles over a room");
        if (!found) return;
        expect(found->changed > 2000) << found->changed << " pixels changed";
        expect(static_cast<double>(found->off) < 0.01 * static_cast<double>(found->changed)) << found->off << " of " << found->changed;
        expect(found->mean < 0.01);
        const auto drawn = on_device(rig.device, room, batches);
        if (!drawn) return;
        // In any order given, the same picture: the device lays them out as the reference does.
        std::vector<particle::Particle> backwards(made.puffs.rbegin(), made.puffs.rend()), sparks_backwards(made.sparks.rbegin(), made.sparks.rend());
        const std::array<particle::Batch, 2> reordered{particle::Batch{.particles = sparks_backwards, .blend = particle::Blend::add, .soft = 0.05f, .id = 40},
                                                       particle::Batch{.particles = backwards, .blend = particle::Blend::over, .soft = 0.4f, .id = 41}};
        const auto again = on_device(rig.device, room, reordered);
        if (!again) return;
        std::size_t differing = 0;
        for (std::size_t pixel = 0; pixel < again->size(); ++pixel) differing += math::length((*again)[pixel] - (*drawn)[pixel]) > 2e-3f;
        expect(differing < 50) << differing << " pixels differ with the particles given backwards";
    }});
    // a picture's particles on the device are the reference's: smoke laid over by its soft cover, rings added, read at the size the reference reads, between two sizes as it does
    suite.push_back({"particle.pictured", [](Rig& rig) {
        const Room room;
        const Particles made;
        const Pictures pictures;
        // Rings near and far (their texels a pixel from under 1 to over 8), the puffs as the room's.
        std::vector<particle::Particle> rings;
        for (std::uint32_t index = 0; index < 16; ++index) {
            const float far = static_cast<float>(index) / 15;
            rings.push_back({.at = {-1.6f + 3.2f * far, 0.4f + 0.6f * far, -0.4f - 2.2f * far}, .size = 0.12f + 0.5f * (1 - far), .colour = {1.6f, 1.2f, 0.5f, 1}, .turn = static_cast<float>(index), .id = index});
        }
        const std::array<particle::Batch, 2> batches{particle::Batch{.particles = rings, .blend = particle::Blend::add, .soft = 0.05f, .sprite = &pictures.ring, .id = 50},
                                                     particle::Batch{.particles = made.puffs, .blend = particle::Blend::over, .soft = 0.4f, .sprite = &pictures.puff, .id = 51}};
        const auto found = compared(rig, room, batches, "pictured particles over a room");
        if (!found) return;
        expect(found->changed > 2000) << found->changed << " pixels changed";
        expect(static_cast<double>(found->off) < 0.01 * static_cast<double>(found->changed)) << found->off << " of " << found->changed;
        expect(found->mean < 0.01);
    }});
    // grains from under a pixel to a few wide — laid on by area, going over into the spot — are laid on the device as the reference lays them: the same pixels, the same light
    suite.push_back({"particle.grains", [](Rig& rig) {
        const Room room;
        const Pictures pictures;
        std::uint64_t seed = 11;
        const auto unit = [&] {
            seed = seed * 6364136223846793005ull + 1442695040888963407ull;
            return static_cast<float>(seed >> 40) / static_cast<float>(1ull << 24);
        };
        // About 40 pixels a unit where they are: a fifth of a pixel across to seven.
        std::vector<particle::Particle> grains, rings;
        for (std::uint32_t index = 0; index < 600; ++index)
            grains.push_back({.at = {unit() * 4 - 2, 0.1f + unit() * 1.5f, unit() * 2 - 1.5f}, .size = 0.005f + unit() * unit() * 0.17f, .colour = {1.6f, 1.0f, 0.4f + unit(), 1}, .id = index});
        for (std::uint32_t index = 0; index < 80; ++index)
            rings.push_back({.at = {unit() * 4 - 2, 0.1f + unit() * 1.5f, unit() * 2 - 1.5f}, .size = 0.02f + unit() * 0.14f, .colour = {0.4f, 1.2f, 1.6f, 1}, .turn = unit() * 6, .id = index});
        const std::array<particle::Batch, 2> batches{particle::Batch{.particles = grains, .blend = particle::Blend::add, .soft = 0.05f, .id = 60},
                                                     particle::Batch{.particles = rings, .blend = particle::Blend::add, .soft = 0.05f, .sprite = &pictures.ring, .id = 61}};
        const auto found = compared(rig, room, batches, "grains over a room");
        if (!found) return;
        expect(found->changed > 1000) << found->changed << " pixels changed";
        expect(static_cast<double>(found->off) < 0.01 * static_cast<double>(found->changed)) << found->off << " of " << found->changed;
        expect(found->mean < 0.01);
        // All told, as much light as the reference's.
        const auto drawn = on_device(rig.device, room, batches), bare = on_device(rig.device, room, {});
        if (!drawn || !bare) return;
        const std::uint32_t bits = rig.device.caps().subpixel_bits;
        const std::vector<math::Vec3> reference = on_cpu(room, batches, bits), reference_bare = on_cpu(room, {}, bits);
        double given = 0, meant = 0;
        for (std::size_t pixel = 0; pixel < drawn->size(); ++pixel)
            given += static_cast<double>(math::length((*drawn)[pixel] - (*bare)[pixel])), meant += static_cast<double>(math::length(reference[pixel] - reference_bare[pixel]));
        expect(std::abs(given - meant) < 0.01 * meant) << given << " of " << meant;
    }});
    // particles that go — known at three moments of a shutter, the eye going too — are laid along their way at an instant as the reference lays them: grains and spots, pictures that turn, smoke laid over; at one moment of it each stands where it is then
    suite.push_back({"particle.going", [](Rig& rig) {
        const Room room;
        const Pictures pictures;
        std::uint64_t seed = 23;
        const auto unit = [&] {
            seed = seed * 6364136223846793005ull + 1442695040888963407ull;
            return static_cast<float>(seed >> 40) / static_cast<float>(1ull << 24);
        };
        // Known where the stretch begins, in its middle and where it ends: thrown, falling, growing or going out.
        struct Known {
            std::vector<particle::Particle> first, middle, last;
            void add(particle::Particle one, math::Vec3 speed, float falls, float grows, float fades, float turns) {
                const auto at = [&](float time) {
                    particle::Particle out = one;
                    out.at = one.at + speed * time + math::Vec3{0, -falls * time * time, 0}, out.size = one.size * (1 + grows * time), out.turn = one.turn + turns * time;
                    out.colour = {one.colour.x * (1 - fades * time), one.colour.y * (1 - fades * time), one.colour.z * (1 - fades * time), one.colour.w};
                    return out;
                };
                first.push_back(at(0)), middle.push_back(at(0.5f)), last.push_back(at(1));
            }
            [[nodiscard]] particle::Batch batch(particle::Batch how) const { return how.particles = middle, how.first = first, how.last = last, how; }
        };
        Known grains, rings, smoke;
        for (std::uint32_t index = 0; index < 400; ++index)
            grains.add({.at = {unit() * 4 - 2, 0.3f + unit() * 1.5f, unit() * 2 - 1.5f}, .size = 0.005f + unit() * unit() * 0.17f, .colour = {1.6f, 1.0f, 0.4f + unit(), 1}, .id = index},
                       {unit() * 2 - 1, unit() - 0.5f, unit() - 0.5f}, 0.3f * unit(), 0.3f, 0.5f * unit(), 0);
        for (std::uint32_t index = 0; index < 40; ++index)
            rings.add({.at = {unit() * 4 - 2, 0.3f + unit() * 1.5f, unit() * 2 - 1.5f}, .size = 0.04f + unit() * 0.3f, .colour = {0.4f, 1.2f, 1.6f, 1}, .turn = unit() * 6, .id = index},
                      {unit() * 2 - 1, unit() - 0.5f, unit() - 0.5f}, 0, 0.2f, 0, 1 + unit());
        for (std::uint32_t index = 0; index < 12; ++index)
            smoke.add({.at = {unit() * 3 - 1.5f, 0.4f + unit(), -1.5f + unit()}, .size = 0.3f + unit() * 0.4f, .colour = {0.6f, 0.62f, 0.66f, 0.4f}, .turn = unit() * 6, .id = index}, {0.3f * unit(), 0.3f, 0}, 0, 0.3f, 0, 0.4f);
        scene::View before = room.view;
        before.view = math::look_at({-0.03f, 1, 4.02f}, {0, 0.6f, -2}, {0, 1, 0});
        const auto held = [&](std::span<const particle::Batch> batches, std::string_view what, const particle::Moment& moment) {
            const auto found = compared(rig, room, batches, what, moment);
            if (!found) return;
            expect(found->changed > 1000) << found->changed << " pixels changed";
            expect(static_cast<double>(found->off) < 0.01 * static_cast<double>(found->changed)) << what << ": " << found->off << " of " << found->changed;
            expect(found->mean < 0.01);
        };
        const std::array<particle::Batch, 2> light{grains.batch({.blend = particle::Blend::add, .soft = 0.05f, .id = 70, .version = 1}), rings.batch({.blend = particle::Blend::add, .soft = 0.05f, .sprite = &pictures.ring, .id = 71, .version = 1})};
        held(light, "particles that go, the eye too", {.at = 0.4f, .before = 0.3f, .seen_before = before});
        held(light, "particles that go far in one instant", {.at = 0.9f, .before = 0.55f});
        held(light, "particles that go, at one moment of it", {.at = 0.7f, .before = 0.7f});
        const std::array<particle::Batch, 1> over{smoke.batch({.blend = particle::Blend::over, .soft = 0.4f, .id = 72})};
        held(over, "smoke that goes", {.at = 0.6f, .before = 0.45f});
        // Put a picture's half aside in no time: at the one place, then at the other.
        Known put = grains;
        for (particle::Particle& one : put.first) one.at.x -= 2;
        put.last = put.middle;
        const std::array<particle::Batch, 1> aside{put.batch({.blend = particle::Blend::add, .soft = 0.05f, .id = 73})};
        held(aside, "particles put aside at once, before", {.at = 0.2f, .before = 0.1f});
        held(aside, "particles put aside at once, after", {.at = 0.35f, .before = 0.2f});
    }});
    // particles far off are hidden by what is nearer than they are and by nothing farther: the room a hundred times as
    // large, its surfaces some hundreds away
    suite.push_back({"particle.far", [](Rig& rig) {
        const Room room(100);
        Particles made;
        for (std::vector<particle::Particle>* some : {&made.sparks, &made.puffs})
            for (particle::Particle& one : *some) one.at = one.at * 100, one.size *= 100;
        const std::array<particle::Batch, 2> batches{particle::Batch{.particles = made.sparks, .blend = particle::Blend::add, .soft = 5, .id = 80},
                                                     particle::Batch{.particles = made.puffs, .blend = particle::Blend::over, .soft = 40, .id = 81}};
        const auto found = compared(rig, room, batches, "particles over a room a hundred times as large");
        if (!found) return;
        expect(found->changed > 2000) << found->changed << " pixels changed";
        expect(static_cast<double>(found->off) < 0.01 * static_cast<double>(found->changed)) << found->off << " of " << found->changed;
        expect(found->mean < 0.01);
    }});
    // what a batch's version says is there already is not given again, and what is another is
    suite.push_back({"particle.kept", [](Rig& rig) {
        auto pass = Pass::make(rig.device);
        const auto target = [&](const char* label) { return rig.device.create(rhi::TextureDesc{rhi::Format::rgba16_float, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, label}); };
        const auto light = target("particle.kept.light"), surface = target("particle.kept.surface");
        if (!expect(pass && light && surface)) return;
        const Room room;
        std::vector<particle::Particle> first(100), middle(100), last(100);
        for (std::uint32_t index = 0; index < 100; ++index) first[index].at = {-1, 1, -static_cast<float>(index) * 0.01f}, middle[index].at = {0, 1, 0}, last[index].at = {1, 1, 0};
        particle::Batch batch{.particles = middle, .first = first, .last = last, .version = 4};
        const auto given = [&](float at) {
            rhi::CommandList list;
            const auto recorded = pass->record(list, std::array<particle::Batch, 1>{batch}, room.view, *light, *surface, width, height, particle::Moment{.at = at, .before = at - 0.1f});
            expect(recorded.has_value() && rig.device.submit(list).has_value());
            pass->submitted();
            return pass->last().given;
        };
        // A list recorded and never submitted.
        const auto dropped = [&](float at) {
            rhi::CommandList list;
            expect(pass->record(list, std::array<particle::Batch, 1>{batch}, room.view, *light, *surface, width, height, particle::Moment{.at = at, .before = at - 0.1f}).has_value());
            return pass->last().given;
        };
        expect(given(0.1f) == 100) << "the first time";
        expect(given(0.5f) == 0 && given(0.9f) == 0) << "the instants after it";
        batch.version = 6;
        expect(dropped(0.1f) == 100 && given(0.1f) == 100) << "what a dropped list was to give is given again";
        batch.version = 4;
        expect(given(0.1f) == 100 && given(0.5f) == 0);
        batch.version = 5;
        expect(given(0.1f) == 100) << "another version, other particles";
        std::vector<particle::Particle> elsewhere = middle;
        for (particle::Particle& one : elsewhere) one.at.y += 0.5f;
        expect(given(0.1f) == 0) << "nothing of the batch is another yet";
        batch.particles = elsewhere;
        expect(given(0.1f) == 100) << "the same number of another source's: other particles";
        batch.id = 7;
        expect(given(0.1f) == 100) << "another emitter's";
        batch.version = 0;
        expect(given(0.1f) == 100 && given(0.1f) == 100) << "none: new each time";
        // A picture the same: a dropped list did not put it there, and two records on one list leave it what both name.
        const Pictures pictures;
        batch.sprite = &pictures.ring;
        static_cast<void>(dropped(0.1f));
        rhi::CommandList twice;
        for (int again = 0; again < 2; ++again)
            expect(pass->record(twice, std::array<particle::Batch, 1>{batch}, room.view, *light, *surface, width, height).has_value() && pass->last().uploaded == 1);
        expect(rig.device.submit(twice).has_value()) << "nothing it names was let go of";
        pass->submitted();
        static_cast<void>(given(0.1f));
        expect(pass->last().uploaded == 0) << "there now";
        static_cast<void>(rig.device.wait_idle());
        rig.device.destroy(*light), rig.device.destroy(*surface);
    }});
    return suite;
}

}  // namespace

rhi::ShaderFormats shader_formats() { return Pass::shader_formats(); }

std::vector<std::string> cases() {
    std::vector<std::string> out;
    for (const Listed& one : suite_of()) out.push_back(one.id);
    return out;
}

void declare(rhi::Device& device, mlibs::cts::Against who, std::source_location at) {
    if (who.subject.empty()) who.subject = device.caps().device;
    Rig rig{device};
    Cases all = suite_of();
    mlibs::cts::against(
        std::move(who),
        [&rig, &all, at] {
            for (Listed& one : all)
                mlibs::cts::declare({.id = std::move(one.id), .contract = "mrender.particle.gpu@1", .level = mlibs::cts::Level::tolerance, .needs = {},
                                     .body = [&rig, body = std::move(one.body)](mlibs::cts::Check& check) {
                                         current = &check;
                                         body(rig);
                                         current = nullptr;
                                     }},
                                    at);
        },
        at);
}

}  // namespace mrender::particle::gpu::cts
