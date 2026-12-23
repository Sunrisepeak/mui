// mrender.film: a picture made of light on the reference — what is exposed once is the mesh pass's own picture, instants
// add up as light by their weights, a plane is laid as light, and a thing that moved casts its shadow from where it is.
import std;
import mrender.film;
import mlibs.geom;
import mlibs.math;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;

namespace film = mrender::film;
namespace mesh = mrender::mesh;
namespace scene = mrender::scene;
namespace particle = mrender::particle;
namespace math = mlibs::math;
namespace geom = mlibs::geom;
using mrender::raster::Rgba8;
using mrender::raster::Surface;

namespace {

constexpr int width = 160, height = 120;

// A floor under a ball, lit from above, seen from in front.
struct Room {
    std::vector<geom::ClusteredMesh>        made;
    std::vector<const geom::ClusteredMesh*> meshes;
    std::vector<std::uint64_t>              versions{0, 0};
    std::vector<mesh::Material>             materials{{.base = {0.7f, 0.7f, 0.7f}}, {.base = {0.8f, 0.2f, 0.1f}}};
    scene::Scene                            world;
    scene::View                             view{.view = math::look_at({0, 2, 6}, {0, 0.5f, 0}, {0, 1, 0}), .projection = math::perspective(0.8f, static_cast<float>(width) / height, 0.1f, 100.0f)};

    Room() {
        made.push_back(*geom::clustered(geom::sheet(20, 20, 1, 1)));
        made.push_back(*geom::clustered(geom::sphere(0.5f, 32, 16)));
        for (const geom::ClusteredMesh& one : made) meshes.push_back(&one);
        expect(world.add({.id = 1, .mesh = 0, .material = 0, .bounds = geom::bounds(made[0].mesh)}).has_value());
        expect(world.add({.id = 2, .mesh = 1, .material = 1, .world = math::translation({0, 1, 0}), .bounds = geom::bounds(made[1].mesh)}).has_value());
        expect(world.add(scene::Light{.id = 1, .colour = {1, 1, 1}, .intensity = 1, .toward = {0, -1, 0}}).has_value());
    }
    [[nodiscard]] film::Instant instant(mesh::Options options = {}) const { return {.options = options, .world = {.scene = &world, .view = view, .meshes = meshes, .versions = versions, .materials = materials}}; }
};
Surface developed(film::Film& film, std::span<const std::pair<film::Instant, float>> instants, const film::Develop& how = {}) {
    Surface out;
    expect(film.begin(width, height).has_value());
    for (const auto& [instant, weight] : instants) expect(film.expose(instant, weight).has_value());
    expect(film.develop(how).has_value());
    expect(film.copy(out).has_value());
    return out;
}
Surface developed(film::Film& film, const film::Instant& instant, const film::Develop& how = {}) { return developed(film, std::array{std::pair{instant, 1.0f}}, how); }
int level(const Surface& picture, int x, int y) { return picture.at(x, y).g; }

}  // namespace

UTest cases{"mrender.film", [] {
    "what is exposed once, whole, is the mesh pass's own picture, and the same bytes again"_test = [] {
        const Room room;
        film::Film film;
        const Surface shown = developed(film, room.instant({.shadows = false}));
        scene::Extracted seen;
        scene::extract(room.world, room.view, seen);
        mesh::Targets frame;
        frame.resize(width, height);
        mesh::Pass pass;
        pass.draw(room.world, seen, room.view, {.meshes = room.meshes, .materials = room.materials}, frame, {.shadows = false});
        expect(std::ranges::equal(shown.bytes(), frame.colour));
        expect(developed(film, room.instant({.shadows = false})).hash() == shown.hash());
        expect(film.last().instants == 1u && !film.texture());
        expect(film.targets() != nullptr && mesh::at(*film.targets(), width / 2, height / 2).has_value());
    };

    "nothing exposed, or a picture of no pixels, is refused with what to do"_test = [] {
        film::Film film;
        Surface out;
        expect(!film.begin(0, 10).has_value());
        expect(film.begin(8, 8).has_value());
        const auto shown = film.develop();
        expect(!shown.has_value() && shown.error().contains("expose"));
        expect(!film.copy(out).has_value());
    };

    "what is exposed after developing is the next picture: nothing of the one before stays"_test = [] {
        film::Film film;
        const film::Instant dark{.options = {.background = {0, 0, 0}}}, lit{.options = {.background = {1, 1, 1}}};
        Surface out;
        expect(!film.expose(dark).has_value()) << "no picture was begun";
        expect(film.begin(8, 8).has_value());
        // Two instants, so their sum was kept; then, without `begin`, one.
        expect(film.expose(lit, 0.5f).has_value() && film.expose(lit, 0.5f).has_value() && film.develop().has_value());
        expect(film.expose(dark).has_value() && film.develop().has_value() && film.copy(out).has_value());
        expect(level(out, 3, 3) == 0) << level(out, 3, 3);
        // A picture begun has nothing developed, of whatever size the last one was.
        expect(film.begin(64, 64).has_value());
        expect(!film.copy(out).has_value());
    };

    "instants add up as light, by their weights: half of a white picture is what a display shows of half its light"_test = [] {
        film::Film film;
        const film::Instant dark{.options = {.background = {0, 0, 0}}}, lit{.options = {.background = {1, 1, 1}}};
        const Surface half = developed(film, std::array{std::pair{dark, 0.5f}, std::pair{lit, 0.5f}});
        expect(level(half, 3, 3) == 188) << level(half, 3, 3);  // sRGB of 0.5; the mean of the bytes is 128
        const Surface quarter = developed(film, std::array{std::pair{dark, 0.75f}, std::pair{lit, 0.25f}});
        expect(level(quarter, 3, 3) == 137) << level(quarter, 3, 3);
        expect(film.last().instants == 2u);
    };

    "a plane is laid as light: an edge that covers half a pixel mixes light, not the display's numbers; one that gives off light is brighter"_test = [] {
        film::Film film;
        mrender::DisplayList list;
        list.fill_rect({0, 0, 20.5f, 40}, mrender::Color{1, 1, 1, 1});
        const std::array<film::Plane, 1> plain{{{.list = &list}}}, glowing{{{.list = &list, .gives = 1}}};
        film::Instant instant{.options = {.background = {0, 0, 0}}, .planes = plain};
        const Surface shown = developed(film, instant);
        expect(level(shown, 10, 10) == 255 && level(shown, 30, 10) == 0);
        expect(level(shown, 20, 10) >= 186 && level(shown, 20, 10) <= 190) << level(shown, 20, 10);
        // Twice its light, shown at half: what was white is white, and spreads.
        const film::Develop spread{.bloom = {.threshold = 1, .radius = 4, .strength = 0.5f}};
        const Surface still = developed(film, instant, spread);
        instant.planes = glowing;
        const Surface bright = developed(film, instant, spread);
        std::println("beside the edge: {} as it is, {} giving off light", level(still, 24, 20), level(bright, 24, 20));
        expect(level(still, 24, 20) == 0 && level(bright, 24, 20) > 20);
    };

    "a lamp that reaches nowhere lights nothing, the pixel it is on neither"_test = [] {
        film::Film film;
        mrender::DisplayList list;
        list.fill_rect({0, 0, width, height}, mrender::Color{0.5f, 0.5f, 0.5f, 1});
        const std::array<film::Plane, 1> page{{{.list = &list}}};
        const std::array<film::Lamp, 1> none{{{.at = {10.5f, 10.5f}, .reach = 0, .colour = {1, 1, 1}}}};
        const Surface lit = developed(film, film::Instant{.options = {.background = {0, 0, 0}}, .planes = page, .lamps = none});
        const Surface unlit = developed(film, film::Instant{.options = {.background = {0, 0, 0}}, .planes = page});
        expect(lit.hash() == unlit.hash()) << level(lit, 10, 10) << level(unlit, 10, 10);
    };

    "a plane is lit by the lamps that give it most, where there are more than it takes"_test = [] {
        film::Film film;
        mrender::DisplayList list;
        list.fill_rect({0, 0, width, height}, mrender::Color{0.5f, 0.5f, 0.5f, 1});
        const std::array<film::Plane, 1> page{{{.list = &list}}};
        std::vector<film::Lamp> bright, all;
        for (int index = 0; index < 70; ++index) {
            const film::Lamp lamp{.at = {static_cast<float>(2 * index), 60}, .reach = 20, .colour = index % 12 == 5 ? math::Vec3{0.01f, 0.01f, 0.01f} : math::Vec3{1, 0.5f, 0.2f}};
            all.push_back(lamp);
            if (index % 12 != 5) bright.push_back(lamp);
        }
        expect(eq(bright.size(), std::size_t{64}));
        const auto lit = [&](std::span<const film::Lamp> lamps) { return developed(film, film::Instant{.options = {.background = {0, 0, 0}}, .planes = page, .lamps = lamps}); };
        expect(lit(all).hash() == lit(bright).hash());
        expect(lit(all).hash() != lit(std::span(bright).first(40)).hash());
    };

    "a lamp's light in the air is brightest at its middle, gone at its reach, and in front of the world"_test = [] {
        const Room room;
        film::Film film;
        const std::optional<film::Halo> halo = film::halo_of(room.view, {0, 1, 0}, 1.5f, {1, 0.4f, 0.1f}, 1, width, height);
        expect(halo.has_value());
        const std::array<film::Halo, 1> halos{*halo};
        film::Instant instant = room.instant({.background = {0, 0, 0}, .shadows = false});
        const Surface without = developed(film, instant);
        instant.halos = halos;
        const Surface with = developed(film, instant);
        const int x = static_cast<int>(halo->at.x), y = static_cast<int>(halo->at.y);
        expect(with.at(x, y).r > without.at(x, y).r + 20);
        const int past = std::min(width - 1, x + static_cast<int>(halo->reach) + 2);
        expect(with.at(past, y) == without.at(past, y));
        expect(!film::halo_of(room.view, {0, 2, 20}, 1, {1, 1, 1}, 1, width, height).has_value());  // behind the eye
    };

    "points are light over the world and hidden by what stands before them"_test = [] {
        const Room room;
        film::Film film;
        const std::array<particle::Particle, 2> sparks{particle::Particle{.at = {0, 1, 1.5f}, .size = 0.2f, .colour = {4, 4, 4, 1}}, particle::Particle{.at = {0, 1, -1.5f}, .size = 0.2f, .colour = {4, 4, 4, 1}}};
        const std::array<particle::Batch, 1> before{{{.particles = std::span(sparks).first(1), .soft = 0}}}, behind{{{.particles = std::span(sparks).last(1), .soft = 0}}};
        film::Instant instant = room.instant({.background = {0, 0, 0}, .shadows = false});
        const Surface without = developed(film, instant);
        instant.points = before;
        const Surface front = developed(film, instant);
        instant.points = behind;
        const Surface back = developed(film, instant);
        std::uint32_t brighter = 0, changed = 0;
        for (std::size_t pixel = 0; pixel < without.pixels().size(); ++pixel) {
            brighter += front.pixels()[pixel].g > without.pixels()[pixel].g + 40;
            changed += back.pixels()[pixel] != without.pixels()[pixel];
        }
        std::println("a spark before the ball lights {} pixels, the one behind it {}", brighter, changed);
        expect(brighter > 4u && changed == 0u);
    };

    "what moved casts its shadow from where it is: a mesh's tree is grown again when its place holds another, and only then"_test = [] {
        Room room;
        scene::Instance ball = *room.world.find(2);
        ball.bounds = {{-0.5f, -0.5f, -0.5f}, {2, 0.5f, 0.5f}};  // where its mesh is now and will be
        expect(room.world.set(ball).has_value());
        film::Film film;
        const mesh::Options lit{.background = {0, 0, 0}, .shadows = true};
        const Surface first = developed(film, room.instant(lit));
        // The ball's mesh itself moved aside, its instance where it was: the shadow is the tree's.
        for (math::Vec3& corner : room.made[1].mesh.positions) corner.x += 1.5f;
        const Surface stale = developed(film, room.instant(lit));
        ++room.versions[1];
        const Surface moved = developed(film, room.instant(lit));
        film::Film fresh;
        expect(moved.hash() == developed(fresh, room.instant(lit)).hash());
        expect(moved.hash() != stale.hash() && moved.hash() != first.hash());
    };

    "a grain is the frame's own, and the same frame's is the same"_test = [] {
        film::Film film;
        const film::Instant grey{.options = {.background = {0.2f, 0.2f, 0.2f}}};
        const Surface one = developed(film, grey, {.grain = 0.2f, .frame = 1}), other = developed(film, grey, {.grain = 0.2f, .frame = 2});
        expect(one.hash() != other.hash() && developed(film, grey, {.grain = 0.2f, .frame = 1}).hash() == one.hash());
    };
}};
