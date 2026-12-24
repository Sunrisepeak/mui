module mrender.film.cts;

import std;
import mlibs.cts;
import mlibs.geom;
import mlibs.math;
import mlibs.rhi;
import mrender.film;

namespace mrender::film::cts {

namespace geom = mlibs::geom;
namespace math = mlibs::math;
namespace rhi = mlibs::rhi;
using mlibs::cts::Check;
using raster::Rgba8;
using raster::Surface;

namespace {

constexpr int width = 480, height = 270;

// A night stage: a smooth dark floor, a block and a ball on it, a lamp that is a ball beside them, a weak moon.
struct Stage {
    std::vector<geom::ClusteredMesh>        made;
    std::vector<const geom::ClusteredMesh*> meshes;
    std::vector<std::uint64_t>              versions;
    std::vector<mesh::Material>             materials{{.base = {0.16f, 0.17f, 0.2f}, .roughness = 0.2f}, {.base = {0.5f, 0.5f, 0.55f}, .roughness = 0.7f}, {.base = {0.8f, 0.35f, 0.2f}, .roughness = 0.4f}, {.base = {1, 0.6f, 0.2f}, .emissive = {4, 2.4f, 0.8f}}};
    scene::Scene                            world;
    scene::View                             view{.view = math::look_at({0.4f, 1.3f, 4.2f}, {0, 0.7f, 0}, {0, 1, 0}), .projection = math::perspective(0.8f, static_cast<float>(width) / height, 0.05f, 200.0f)};

    Stage() {
        made.push_back(*geom::clustered(geom::sheet(30, 30, 1, 1)));
        made.push_back(*geom::clustered(geom::box({0.5f, 0.8f, 0.4f})));
        made.push_back(*geom::clustered(geom::sphere(0.45f, 48, 24)));
        made.push_back(*geom::clustered(geom::sphere(0.12f, 24, 12)));
        versions.assign(made.size(), 0);
        for (const geom::ClusteredMesh& one : made) meshes.push_back(&one);
        const auto stands = [&](scene::Id id, std::uint32_t mesh, math::Vec3 at, bool casts = true) {
            static_cast<void>(world.add({.id = id, .mesh = mesh, .material = mesh, .world = math::translation(at), .bounds = geom::bounds(made[mesh].mesh), .casts = casts}));
        };
        stands(1, 0, {0, 0, 0}), stands(2, 1, {-0.9f, 0.8f, -0.6f}), stands(3, 2, {0.7f, 0.45f, -0.2f}), stands(4, 3, lamp_at, false);
        static_cast<void>(world.add(scene::Light{.id = 1, .colour = {0.6f, 0.7f, 1}, .intensity = 0.25f, .toward = {-0.4f, -1, -0.5f}}));
        static_cast<void>(world.add(scene::Light{.id = 2, .kind = scene::LightKind::point, .colour = {1, 0.6f, 0.2f}, .intensity = 2.2f, .at = lamp_at, .range = 7, .radius = 0.12f, .radiance = {4, 2.4f, 0.8f}}));
    }
    static constexpr math::Vec3 lamp_at{0, 1.1f, 0.7f};
    // A sheet of `across` x `up` standing at `at`, facing the eye, of `material`.
    void stand_up(scene::Id id, float across, float up, math::Vec3 at, const mesh::Material& material) {
        made.push_back(*geom::clustered(geom::sheet(across, up, 2, 2)));
        versions.push_back(0), materials.push_back(material);
        meshes.clear();
        for (const geom::ClusteredMesh& one : made) meshes.push_back(&one);
        const auto place = static_cast<std::uint32_t>(made.size() - 1);
        static_cast<void>(world.add({.id = id, .mesh = place, .material = static_cast<std::uint32_t>(materials.size() - 1),
                                     .world = math::translation(at) * math::rotation(math::Quat::about({1, 0, 0}, 1.5707964f)), .bounds = geom::bounds(made[place].mesh)}));
    }
    [[nodiscard]] Instant instant(mesh::Options options) const {
        return {.options = options, .world = {.scene = &world, .view = view, .meshes = meshes, .versions = versions, .materials = materials}};
    }
};
mesh::Options night(math::Vec2 aside = {}, std::uint32_t samples = 4) {
    return {.background = {0.01f, 0.012f, 0.03f}, .ambient = {0.02f, 0.02f, 0.03f}, .shadows = true, .jitter = aside, .samples = samples, .reflection_rays = 4};
}

struct Apart {
    double most = 0, mean = 0, past = 0;  // levels of 255: the largest, the mean, and the share of pixels more than 6 apart
    double blocks = 0;                    // the largest difference of two means of 8 × 8 pixels: what is not grain
};
Apart apart(const Surface& one, const Surface& other) {
    Apart out;
    if (one.width() != other.width() || one.height() != other.height()) return {.most = 255, .mean = 255, .past = 1, .blocks = 255};
    std::uint64_t past = 0;
    double sum = 0;
    std::vector<std::array<double, 3>> blocks(static_cast<std::size_t>(one.width() / 8) * static_cast<std::size_t>(one.height() / 8));
    for (int y = 0; y < one.height(); ++y)
        for (int x = 0; x < one.width(); ++x) {
            const Rgba8 a = one.at(x, y), b = other.at(x, y);
            const std::array<int, 3> by{a.r - b.r, a.g - b.g, a.b - b.b};
            const int most = std::max({std::abs(by[0]), std::abs(by[1]), std::abs(by[2])});
            out.most = std::max<double>(out.most, most), sum += most, past += most > 6;
            if (x / 8 < one.width() / 8 && y / 8 < one.height() / 8)
                for (std::size_t part = 0; part < 3; ++part) blocks[static_cast<std::size_t>(y / 8) * static_cast<std::size_t>(one.width() / 8) + static_cast<std::size_t>(x / 8)][part] += by[part] / 64.0;
        }
    for (const auto& block : blocks) out.blocks = std::max({out.blocks, std::abs(block[0]), std::abs(block[1]), std::abs(block[2])});
    const auto pixels = static_cast<double>(one.pixels().size());
    out.mean = sum / pixels, out.past = static_cast<double>(past) / pixels;
    return out;
}

using Exposed = std::vector<std::pair<Instant, float>>;
std::optional<Surface> pictured(Check& check, Film& film, Exposed instants, const Develop& how, std::uint32_t subpixel_bits = 0) {
    Surface out;
    const auto done = [&]() -> Done {
        if (auto begun = film.begin(width, height); !begun) return begun;
        for (auto& [instant, weight] : instants) {
            instant.options.subpixel_bits = subpixel_bits;
            if (auto exposed = film.expose(instant, weight); !exposed) return exposed;
        }
        return film.develop(how).and_then([&] { return film.copy(out); });
    }();
    check.that(done.has_value(), done ? "" : done.error());
    return done ? std::optional(std::move(out)) : std::nullopt;
}

struct Rig {
    rhi::Device& device;
};
// The device as one that is WebGL2's kind: it says it has no compute, and makes nothing that reads buffers in a shader.
class Bufferless final : public rhi::SharedDevice {
public:
    explicit Bufferless(rhi::Device& device) : rhi::SharedDevice(device), caps_(device.caps()) { caps_.compute = false; }
    const rhi::Caps& caps() const noexcept override { return caps_; }

protected:
    rhi::Result<rhi::Buffer> make(const rhi::BufferDesc& d) override {
        if (rhi::has(d.usage, rhi::BufferUsage::storage_read)) return rhi::fail(rhi::Errc::unsupported, "no storage buffers");
        return rhi::SharedDevice::make(d);
    }
    rhi::Result<rhi::GraphicsPipeline> make(const rhi::GraphicsPipelineDesc& d) override {
        if (d.vertex->storage_buffers || d.fragment->storage_buffers) return rhi::fail(rhi::Errc::unsupported, "no storage buffers");
        return rhi::SharedDevice::make(d);
    }

private:
    rhi::Caps caps_;
};
// A device that cannot make what is called `refuse`, the next time it is asked to.
class Short final : public rhi::SharedDevice {
public:
    explicit Short(rhi::Device& device) : rhi::SharedDevice(device) {}
    std::string_view refuse;

protected:
    rhi::Result<rhi::Buffer> make(const rhi::BufferDesc& d) override {
        if (refused(d.label)) return rhi::fail(rhi::Errc::out_of_memory, "none left");
        return rhi::SharedDevice::make(d);
    }
    rhi::Result<rhi::Texture> make(const rhi::TextureDesc& d) override {
        if (refused(d.label)) return rhi::fail(rhi::Errc::out_of_memory, "none left");
        return rhi::SharedDevice::make(d);
    }

private:
    bool refused(std::string_view label) noexcept {
        if (refuse.empty() || label != refuse) return false;
        refuse = {};
        return true;
    }
};
// The same instants by the device and by the reference (its corners kept to the device's fineness: a long edge near a look's
// place is all on one side of it), `most` of the pixels more than 6 levels apart at the most, and no block of 8 × 8 more
// than `block` levels.
void alike(Check& check, Rig& rig, std::string_view what, const Exposed& instants, const Develop& how, double most, double block) {
    auto on = Film::on(rig.device);
    check.that(on.has_value(), on ? "" : on.error());
    if (!on) return;
    Film reference;
    const auto drawn = pictured(check, *on, instants, how), truth = pictured(check, reference, instants, how, rig.device.caps().subpixel_bits);
    if (!drawn || !truth) return;
    const Apart by = apart(*drawn, *truth);
    check.that(by.past <= most, std::format("{}: {:.3f} % of the pixels are more than 6 levels from the reference's (at most {:.3f} %)", what, by.past * 100, most * 100));
    check.that(by.blocks <= block, std::format("{}: a block of 8 x 8 pixels is {:.2f} levels from the reference's (at most {})", what, by.blocks, block));
    check.that(on->texture() && rig.device.describe(on->texture())->width == static_cast<std::uint32_t>(width), "the picture is a texture of its size on the device");
}

struct Listed {
    std::string                      id;
    std::function<void(Check&, Rig&)> body;
};
std::vector<Listed> suite_of() {
    std::vector<Listed> out;
    const auto one = [&](std::string id, std::function<void(Check&, Rig&)> body) { out.push_back({std::move(id), std::move(body)}); };

    one("film.world", [](Check& check, Rig& rig) {
        const Stage stage;
        alike(check, rig, "a world, its shadows and reflections", {{stage.instant(night()), 1.0f}}, {}, 0.01, 3);
    });
    one("film.points", [](Check& check, Rig& rig) {
        const Stage stage;
        std::vector<particle::Particle> dust;
        std::uint64_t seed = 11;
        const auto unit = [&] {
            seed = seed * 6364136223846793005ull + 1442695040888963407ull;
            return static_cast<float>(seed >> 40) / static_cast<float>(1ull << 24);
        };
        for (std::uint32_t index = 0; index < 4000; ++index) dust.push_back({.at = {unit() * 6 - 3, unit() * 2, unit() * 4 - 3}, .size = 0.006f + 0.02f * unit(), .colour = {0.5f, 0.6f, 1.2f, 1}, .id = index});
        const std::array<particle::Batch, 1> batches{{{.particles = dust, .blend = particle::Blend::add, .soft = 0, .id = 9}}};
        Instant instant = stage.instant(night());
        instant.points = batches;
        alike(check, rig, "points over the world, hidden by it", {{instant, 1.0f}}, {}, 0.01, 3);
    });
    one("film.seen-through", [](Check& check, Rig& rig) {
        // Panes seen through, one behind the other: each hides of the pixel what it hides, as on the reference. One look a
        // pixel: a device's layers are one look (mrender.mesh.gpu's `Layers`).
        Stage stage;
        stage.stand_up(5, 1.6f, 1.0f, {-0.5f, 0.7f, 0.9f}, {.base = {0.25f, 0.6f, 0.9f}, .roughness = 0.4f, .opacity = 0.4f, .two_sided = true, .see_through = true});
        stage.stand_up(6, 1.2f, 0.8f, {0.4f, 0.8f, 1.5f}, {.base = {0.9f, 0.4f, 0.2f}, .roughness = 0.5f, .opacity = 0.6f, .two_sided = true, .see_through = true});
        alike(check, rig, "a world with two panes seen through", {{stage.instant(night({}, 1)), 1.0f}}, {}, 0.01, 3);
    });
    one("film.points-seen-past", [](Check& check, Rig& rig) {
        // Points behind a pane that is seen through and behind a fence cut out of its sheet: seen past both, hidden by
        // the fence's pickets alone. One look a pixel, as a device's layers are, and no rays: a device's ray meets a surface
        // cut out by its picture as if it were whole.
        std::vector<std::uint8_t> pickets(64 * 4 * 4, 0);
        for (std::size_t y = 0; y < 4; ++y)
            for (std::size_t x = 0; x < 64; ++x)
                for (std::size_t part = 0; part < 4; ++part) pickets[(y * 64 + x) * 4 + part] = (x / 4) % 2 ? 0 : part == 3 ? 255 : 180;
        const mesh::Texture fence = *mesh::Texture::made(pickets, 64, 4);
        const std::array<const mesh::Texture*, 1> textures{&fence};
        Stage stage;
        stage.stand_up(5, 1.4f, 1.0f, {-0.7f, 0.8f, 1.2f}, {.base = {0.25f, 0.6f, 0.9f}, .roughness = 0.4f, .opacity = 0.3f, .two_sided = true, .see_through = true});
        stage.stand_up(6, 1.4f, 1.0f, {0.9f, 0.8f, 1.2f}, {.roughness = 0.8f, .texture = 0, .cutout = 0.5f, .two_sided = true});
        std::vector<particle::Particle> sparks;
        for (std::uint32_t index = 0; index < 600; ++index)
            sparks.push_back({.at = {-1.4f + 0.093f * static_cast<float>(index % 30), 0.35f + 0.047f * static_cast<float>(index / 30), 0.4f}, .size = 0.05f, .colour = {1.6f, 1.2f, 0.4f, 1}, .id = index});
        const std::array<particle::Batch, 1> batches{{{.particles = sparks, .blend = particle::Blend::add, .soft = 0, .id = 9}}};
        mesh::Options plain = night({}, 1);
        plain.shadows = false, plain.reflection_rays = 0;
        Instant instant = stage.instant(plain);
        instant.points = batches, instant.world.textures = textures;
        alike(check, rig, "points past a pane and a fence", {{instant, 1.0f}}, {}, 0.01, 3);
    });
    one("film.air-and-plane", [](Check& check, Rig& rig) {
        const Stage stage;
        const std::array<Halo, 2> halos{*halo_of(stage.view, Stage::lamp_at, 0.8f, {2, 1.2f, 0.4f}, 0.5f, width, height), Halo{.at = {400, 60}, .reach = 45, .colour = {0.2f, 0.5f, 2}, .share = 0.7f}};
        DisplayList words, line;
        words.fill_round_rect({30, 30, 150, 40}, geom::CornerRadii::all(8), Paint::solid(Color{0.9f, 0.9f, 0.95f, 1}));
        words.fill_round_rect({60, 50, 160, 50}, geom::CornerRadii::all(12), Paint::solid(Color{0.3f, 0.5f, 0.9f, 0.5f}));
        line.fill_rect({30, 200, 420, 4}, Color{1, 0.6f, 0.3f, 1});
        const std::array<Plane, 2> planes{Plane{.list = &words}, Plane{.list = &line, .gives = 2}};
        const std::array<Lamp, 1> lamps{Lamp{.at = {120, 60}, .reach = 90, .colour = {2, 0.8f, 0.2f}}};
        Instant instant = stage.instant(night());
        instant.halos = halos, instant.planes = planes, instant.lamps = lamps;
        alike(check, rig, "light in the air, two planes and a lamp on them", {{instant, 1.0f}}, {.bloom = {.threshold = 1, .radius = 9, .strength = 0.6f}, .tone = {.neutral = true}}, 0.01, 3);
    });
    one("film.lamps", [](Check& check, Rig& rig) {
        // A page under a hundred lamps: the same sixty-four light it on the device and on the reference.
        DisplayList page;
        page.fill_rect({0, 0, width, height}, Color{0.5f, 0.5f, 0.5f, 1});
        const std::array<Plane, 1> planes{Plane{.list = &page}};
        std::vector<Lamp> lamps;
        for (int index = 0; index < 100; ++index)
            lamps.push_back({.at = {static_cast<float>(24 + 48 * (index % 10)), static_cast<float>(14 + 27 * (index / 10))}, .reach = 20 + static_cast<float>(index * 7 % 23), .colour = {1.5f, 0.2f + 0.01f * static_cast<float>(index), 0.4f}});
        alike(check, rig, "a page under a hundred lamps", {{Instant{.options = {.background = {0, 0, 0}}, .planes = planes, .lamps = lamps}, 1.0f}}, {}, 0.01, 3);
    });
    one("film.what-the-reference-counts-alone", [](Check& check, Rig& rig) {
        auto on = Film::on(rig.device);
        check.that(on.has_value(), on ? "" : on.error());
        if (!on) return;
        const Stage stage;
        mesh::Options open = night();
        open.occlusion_rays = 8;
        const Done exposed = on->begin(width, height).and_then([&] { return on->expose(stage.instant(open)); });
        check.that(!exposed && exposed.error().contains("occlusion_rays"), "how open a place is, asked of a device: refused, not left out");
    });
    one("film.instants", [](Check& check, Rig& rig) {
        std::array<Stage, 8> stages;
        Exposed instants;
        for (std::uint32_t index = 0; index < stages.size(); ++index) {
            static_cast<void>(stages[index].world.move(3, math::translation({0.4f + 0.09f * static_cast<float>(index), 0.45f, -0.2f})));
            instants.emplace_back(stages[index].instant(night(mesh::jitter_of(index), 1)), 1.0f / 8);
        }
        // One film's instants name the meshes one after another: the stages' are the same, so the first's serve all.
        for (auto& [instant, weight] : instants) instant.world.meshes = stages[0].meshes, instant.world.versions = stages[0].versions;
        alike(check, rig, "eight instants of a ball that goes", instants, {.tone = {.neutral = true}}, 0.01, 3);
    });
    one("film.kept", [](Check& check, Rig& rig) {
        // A film goes on: the same picture again, a mesh moved in its place, another put there, a picture with less.
        auto on = Film::on(rig.device);
        check.that(on.has_value(), on ? "" : on.error());
        if (!on) return;
        Stage stage;
        const auto once = [&](Film& film) { return pictured(check, film, {{stage.instant(night()), 1.0f}}, {}); };
        const auto fresh = [&]() -> std::optional<Surface> {
            auto film = Film::on(rig.device);
            return film ? once(*film) : std::nullopt;
        };
        const auto first = once(*on), again = once(*on);
        check.that(first && again && first->hash() == again->hash(), "the same instant again is the same bytes");
        for (math::Vec3& corner : stage.made[2].mesh.positions) corner.y *= 1.3f;
        ++stage.versions[2];
        const auto moved = once(*on), moved_fresh = fresh();
        check.that(moved && moved_fresh && apart(*moved, *moved_fresh).most <= 1 && first && moved->hash() != first->hash(), "a mesh moved in its place is drawn, and shadowed, where it is");
        stage.made[2] = *geom::clustered(geom::box({0.3f, 0.3f, 0.3f}));
        ++stage.versions[2];
        const auto another = once(*on), another_fresh = fresh();
        check.that(another && another_fresh && apart(*another, *another_fresh).most <= 1, "another mesh in a place is that one");
        const std::array<const geom::ClusteredMesh*, 1> floor{stage.meshes[0]};
        scene::Scene alone;
        static_cast<void>(alone.add(*stage.world.find(1)));
        const auto less = pictured(check, *on, {{Instant{.options = night(), .world = {.scene = &alone, .view = stage.view, .meshes = floor, .materials = stage.materials}}, 1.0f}}, {});
        check.that(less.has_value(), "a world of fewer meshes is drawn");
        // Developed, a film holds nothing exposed: what is exposed next is the next picture, begun again or not.
        const Stage lit;
        const auto begun = on->begin(width, height)
                               .and_then([&] { return on->expose(lit.instant(night()), 0.5f); })
                               .and_then([&] { return on->expose(lit.instant(night()), 0.5f); })
                               .and_then([&] { return on->develop(); })
                               .and_then([&] { return on->expose(Instant{.options = {.background = {0, 0, 0}}}); })
                               .and_then([&] { return on->develop(); });
        Surface dark;
        check.that(begun && on->copy(dark).has_value() && dark.at(width / 2, height / 2).g == 0, begun ? "nothing of the picture before stays in the next" : begun.error());
    });
    one("film.after-a-failure", [](Check& check, Rig& rig) {
        // What the device could not make is made the next time, not taken for made: the picture's targets, a mesh, what
        // the mesh pass looks on, a picture a material names.
        Short device(rig.device);
        const auto painted = [](Rgba8 colour) {
            std::vector<std::uint8_t> texels;
            for (int texel = 0; texel < 16; ++texel) texels.insert(texels.end(), {colour.r, colour.g, colour.b, 255});
            return *mesh::Texture::made(texels, 4, 4);
        };
        const mesh::Texture red = painted({255, 40, 40, 255}), green = painted({40, 255, 40, 255});
        const std::array<const mesh::Texture*, 1> first{&red}, second{&green};
        Stage stage;
        stage.materials[2].texture = 0;
        const auto with = [&](std::span<const mesh::Texture* const> textures) {
            Instant instant = stage.instant(night());
            instant.world.textures = textures;
            return Exposed{{instant, 1.0f}};
        };
        auto fresh = Film::on(rig.device);
        check.that(fresh.has_value(), fresh ? "" : fresh.error());
        if (!fresh) return;
        const auto truth = pictured(check, *fresh, with(first), {});
        for (const std::string_view label : {"mrender.film.depth", "mrender.mesh.corners", "mrender.mesh.looks.depth", "mrender.mesh.picture"}) {
            auto on = Film::on(device);
            check.that(on.has_value(), on ? "" : on.error());
            if (!on) return;
            // A picture another than what is asked for next, where it is a picture that fails: the film has one before it.
            const bool pictures = label == "mrender.mesh.picture";
            if (pictures) static_cast<void>(pictured(check, *on, with(first), {}));
            device.refuse = label;
            Surface out;
            static_cast<void>(on->begin(width, height)
                                  .and_then([&] { return on->expose(with(pictures ? std::span<const mesh::Texture* const>(second) : first).front().first); })
                                  .and_then([&] { return on->develop(); })
                                  .and_then([&] { return on->copy(out); }));
            check.that(device.refuse.empty(), std::format("{} was asked for", label));
            const auto again = pictured(check, *on, with(first), {});
            check.that(again && truth && apart(*again, *truth).most <= 1, std::format("after {} could not be made, the picture is whole", label));
        }
    });
    one("film.without-compute", [](Check& check, Rig& rig) {
        // Asked for rays on a device whose shaders read no buffers, a film takes each light's maps.
        Bufferless without(rig.device);
        const Stage stage;
        auto asked = Film::on(without);
        auto maps = Film::on(rig.device, {.rays = false});
        auto rays = Film::on(rig.device);
        check.that(asked && maps && rays, asked ? "three films" : asked.error());
        if (!asked || !maps || !rays) return;
        const Exposed once{{stage.instant(night()), 1.0f}};
        const auto shown = pictured(check, *asked, once, {}), by_maps = pictured(check, *maps, once, {}), by_rays = pictured(check, *rays, once, {});
        check.that(shown && by_maps && shown->hash() == by_maps->hash(), "without compute, the picture by each light's maps");
        check.that(by_rays && by_maps && by_rays->hash() != by_maps->hash(), "with it, the picture by rays, which is another");
    });
    one("film.onto", [](Check& check, Rig& rig) {
        // Developed onto a texture of the caller's: the same bytes as onto the film's own.
        auto on = Film::on(rig.device);
        const auto target = rig.device.create(rhi::TextureDesc{rhi::Format::rgba8_unorm, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "film.onto"});
        check.that(on && target, "a film and a texture on the device");
        if (!on || !target) return;
        const Stage stage;
        const auto own = pictured(check, *on, {{stage.instant(night()), 1.0f}}, {});
        const auto done = on->begin(width, height).and_then([&] { return on->expose(stage.instant(night())); }).and_then([&] { return on->develop({}, *target); });
        check.that(done && on->texture() == *target, done ? "the picture is where it was asked" : done.error());
        Surface read;
        check.that(on->copy(read).has_value() && own && read.hash() == own->hash(), "the same bytes as the film's own");
        static_cast<void>(rig.device.wait_idle());
        rig.device.destroy(*target);
    });
    return out;
}

}  // namespace

rhi::ShaderFormats shader_formats() { return Film::shader_formats(); }

std::vector<std::string> cases() {
    std::vector<std::string> out;
    for (const Listed& one : suite_of()) out.push_back(one.id);
    return out;
}

void declare(rhi::Device& device, mlibs::cts::Against who, std::source_location at) {
    if (who.subject.empty()) who.subject = device.caps().device;
    Rig rig{device};
    std::vector<Listed> all = suite_of();
    mlibs::cts::against(
        std::move(who),
        [&rig, &all, at] {
            for (Listed& one : all)
                mlibs::cts::declare({.id = std::move(one.id), .contract = "mrender.film@1", .level = mlibs::cts::Level::tolerance, .needs = {},
                                     .body = [&rig, body = std::move(one.body)](Check& check) { body(check, rig); }},
                                    at);
        },
        at);
}

}  // namespace mrender::film::cts
