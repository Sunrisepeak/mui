// mrender.film:picture — what is there at an instant of a picture made of light, as who has it says it: a world and its
// view, points in it, light in the air, planes over all. Nothing here draws.
export module mrender.film:picture;

import std;
import mlibs.geom;
import mlibs.math;
export import mlibs.rhi;
export import mrender.mesh;
export import mrender.particle;
export import mrender.raster;
export import mrender.vector;

export namespace mrender::film {

using mlibs::math::Vec2;
using mlibs::math::Vec3;

// Done; or why not.
using Done = std::expected<void, std::string>;

// A world as it stands at an instant and the view it is seen by: what `mrender::mesh::Pass` draws. A light is kept from a
// surface, and a smooth surface shows the others, through every instance that `casts` (the trees are the film's to grow and
// keep).
struct World {
    const scene::Scene*                                scene = nullptr;  // none: nothing stands there
    scene::View                                        view;
    std::span<const mlibs::geom::ClusteredMesh* const> meshes;
    // Which mesh each place holds: another number, another mesh there or the same one moved since the last instant. None
    // given: a place holds the same mesh for as long as it is the same one's address.
    std::span<const std::uint64_t>                     versions;
    std::span<const mesh::Material>                    materials;
    std::span<const mesh::Texture* const>              textures;
};

// Light in the air about a lamp, where the picture has it: a ball of lit air seen through, much more of it toward its
// middle. What has gone through air is paler than its lamp.
struct Halo {
    Vec2  at;            // its middle, pixels from the picture's top left
    float reach = 0;     // pixels
    Vec3  colour;        // the lamp's light
    float share = 1;     // how much of it the air shows
};
// The halo of a lamp in the world, `reach` of the world's units about `at`; none: it is behind the eye.
[[nodiscard]] std::optional<Halo> halo_of(const scene::View& view, Vec3 at, float reach, Vec3 colour, float share, int width, int height) noexcept;

// A lamp on the plane: what is drawn near it is seen by an even white light and by the lamp's, more in its colour the
// nearer.
struct Lamp {
    Vec2  at;            // pixels
    float reach = 0;     // pixels
    Vec3  colour;
};

// A display list laid over the light as light: drawn over nothing first, then laid by how much of a pixel it covers — an
// edge is mixed as light mixes, not as the display's numbers do.
struct Plane {
    const DisplayList* list = nullptr;
    Resources          resources;
    float              scale = 1;  // pixels a unit
    float              gives = 0;  // it gives off light: so much of its colour beyond what it shows, which spreads as light does
};

// (Until `mesh::Fog` and `mesh::Options` say it: the air between, and the backdrop's edges.)
struct Air {
    std::optional<Vec3> edges;
    float               clear = 0, fade = 0;
    float               nearest = 0.05f, farthest = 200;
};
// What there is at an instant. Everything it names stays its owner's, and is read while `Film::expose` runs.
struct Instant {
    Air                              air;
    mesh::Options                    options;  // the backdrop, the light from everywhere, the air between, how finely it is looked at
    World                            world;
    std::span<const particle::Batch> points;   // in the world: what stands before them hides them
    std::span<const Halo>            halos;    // over the world and its points
    std::span<const Plane>           planes;   // over all, in order
    std::span<const Lamp>            lamps;    // the planes'
};

// How what was exposed is shown (until `mesh::Develop` says it).
struct Develop {
    mesh::Bloom   bloom;
    bool          wide = false;
    float         vignette = 0;
    mesh::Grade   grade;
    float         grain = 0;
    std::uint64_t frame = 0;
    mesh::Tone    tone;
};
// How a device keeps a light from a surface and shows a smooth one the others: by rays through the scene as the reference
// does (`mrender.mesh.gpu`), or by what each light sees, drawn first — for a frame in a few milliseconds, and for a device
// whose shaders read no buffers (WebGL2) — and then no reflections.
struct Settings {
    bool          rays = true;
    std::uint32_t sun_map = 2048;     // the sun's picture, pixels a side, over `sun_distance` about the eye
    float         sun_distance = 40;
    std::uint32_t lamp_map = 512;     // a side of each of a lamp's six
    std::uint32_t lamps = 4;          // the first so many lamps have one; the others shine through things
};
// What a picture took.
struct Told {
    std::uint32_t         instants = 0;
    mesh::Stats           world;             // the last instant's, the reference's
    particle::Drawn       points;            // the last instant's, the reference's
    std::uint32_t         bright = 0;        // pixels brighter than the display, as developed (the reference's)
};

}  // namespace mrender::film
