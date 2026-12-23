// mrender.particle — particles drawn: the CPU reference (the foundation plan's §5.1, M6.4; D-184).
//
//     const std::array<particle::Batch, 2> batches{
//         particle::Batch{.particles = sparks, .blend = particle::Blend::add, .soft = 0.05f, .id = 40},
//         particle::Batch{.particles = smoke, .blend = particle::Blend::over, .soft = 0.3f, .sprite = &puff, .id = 41}};
//     mesh_pass.draw(world, seen, view, assets, frame);   // the meshes first: their light and depth
//     particle::draw(batches, view, frame);               // then these, over the light, faded at the surfaces
//     glow.show(frame.light, …);                           // then shown
//
// A particle is a square facing the eye, `size` across, turned about the way to the eye by `turn`; its shape is
// a round spot soft at its edge, or a picture's (`Batch::sprite`: its light times the particle's colour, its
// cover how much is there). A batch's particles are added to the light (`add`: sparks, fire, glints — their
// order does not change what is seen) or laid over it by how much they hide (`over`: smoke, dust — the farthest
// first, then nearer; at one distance, in the batch's order). Where a particle comes within `soft` of what is
// behind it along the eye's ray (the frame's depth) it fades to nothing, so a puff meeting a wall has no hard line. Nothing is
// written but `light` and `clear`: particles are not a surface — they leave the depth, the normal, the velocity
// and who drew a pixel to the meshes.
//
// Particles that go are known at three moments of a stretch of time — a shutter's —: where it begins, in its middle and where
// it ends (`Batch::first`, `particles`, `last`). An instant of it (`Moment`) has each along the curve through the three, laid
// along its way since the instant before: what is fast is a line of light, however few the instants are, and what the eye
// itself does is in it. So a frame of many instants asks a carrier for three moments, not for one an instant.
//
// Determinism: + − × ÷ and sqrt in a fixed order, no contraction; a pixel takes a particle where its middle is
// inside the particle's square; the same bits on every machine.
export module mrender.particle;

import std;
export import mrender.mesh;

export namespace mrender::particle {

using mlibs::math::Vec3;
using mlibs::math::Vec4;

struct Particle {
    Vec3          at{0, 0, 0};    // its middle, in the world
    float         size = 0.1f;    // across, in the world's units
    Vec4          colour{1, 1, 1, 1};  // its light (linear, not held to 1: a spark brighter than white glows); w: how much it hides (`over`)
    float         turn = 0;       // radians about the way to the eye
    std::uint32_t id = 0;         // its carrier's number for it, said back by `pick`
};
enum class Blend : std::uint8_t { add, over };
struct Batch {
    std::span<const Particle> particles;     // where they go: as they are in the middle of the stretch
    std::span<const Particle> first, last;   // the same particles, one for one, where the stretch begins and where it ends; none: they stand
    Blend                     blend = Blend::add;
    float                     soft = 0.1f;  // world units: nearer than this to what is behind it, it fades (0: cut where it goes in)
    const mesh::Texture*      sprite = nullptr;  // its shape and light; none: a round spot
    scene::Id                 id = 0;        // the batch's: an emitter's, said back by `pick`
    // Another number, other particles: a device keeps those it was given while the number is the same (0: they are new each time).
    std::uint64_t             version = 0;
};
// An instant of the stretch the batches are known over: `at` of it (0 … 1), the instant before it at `before`, as the eye had it
// then (`seen_before`; none: as now).
struct Moment {
    float                      at = 0.5f, before = 0.5f;
    std::optional<scene::View> seen_before;
};
// A particle at `at` of the stretch it is known over: its place on the curve through the three it is known at — straight from
// one to the next where it sets out or stops at once —, its width, light and turn evenly from one to the next. One that went
// farther than `put` (the world's units) from one to the next, and less than a quarter of that in the other half, did not go:
// it was put there, halfway between them, and is at the one or at the other.
[[nodiscard]] Particle at_of(const Particle& first, const Particle& middle, const Particle& last, float at, float put = std::numeric_limits<float>::max()) noexcept;
// A grain as the picture's pixels take it. One under `spot_from` pixels from its middle to its square's edge (2.5 across)
// is not looked at by the pixels' middles — a small one would fall between them, and come and go as it moves — but laid
// on by area: a square about its middle, as bright all told as its shape is and at least a pixel across, each pixel taking
// the share of it that it covers, the same light wherever it falls on the grid. From there to `spot_whole` (3 across) it
// goes over into the shape looked at by the pixels' middles, which from there on is the whole of it.
inline constexpr float spot_from = 1.25f, spot_whole = 1.5f;
struct Grain {
    float x = 0, y = 0;  // its middle on the picture, in pixels
    float radius = 0;    // from its middle to its square's edge, in pixels
    float half = 0;      // the laid square's half side, in pixels
    float cover = 0;     // how much a pixel the laid square covers whole takes
    float spot = 1;      // how much of the grain is its shape looked at by the pixels' middles; the rest is laid
};
// A particle that goes while an instant lasts is laid along its way as so many of it, each no farther from the next than a
// pixel — or, of a wide one, `laid_apart` of its width, which is still whole —, and as much less light. One that has gone
// `put_there` of the picture's width in an instant did not go: it was put there, and is seen where it is.
inline constexpr float laid_apart = 0.4f, put_there = 0.125f;
// `put_there` of the picture's width, in the world's units `off` before the eye (none before it: as far as there is).
[[nodiscard]] float put_from(float off, const mlibs::math::Mat4& projection, int width, int height) noexcept;
struct Laid {
    std::uint32_t count = 1;
    Vec3          way;  // from the first of them to where one more would be, in the eye's space; they lie evenly along it, its middle the particle's place
};
// Of a particle `size` across that is at `now` and was at `then`, both in the eye's space (each as the eye was).
[[nodiscard]] Laid laid_along(Vec3 now, Vec3 then, float size, const mlibs::math::Mat4& projection, int width, int height) noexcept;
// Of a particle `half` wide each way whose middle is at `middle` in the eye's space, its shape covering `cover` of its
// square (`whole_of`'s), on a picture `width` × `height` seen through `projection`.
[[nodiscard]] Grain grain_of(Vec3 middle, float half, float cover, const mlibs::math::Mat4& projection, int width, int height) noexcept;
// A batch's shape over its whole square: the light of what is there, and how much of the square is covered.
[[nodiscard]] mesh::Texture::Seen whole_of(const Batch& batch) noexcept;
struct Drawn {
    std::uint32_t particles = 0;  // looked at
    std::uint32_t outside = 0;    // of them, those behind the eye or wholly off the frame
    std::uint64_t pixels = 0;     // pixels a particle reached
};
// The batches drawn over `frame`'s light (`frame` as a mesh pass left it: its depth is what they fade at; a
// frame with no depth is as empty as far as they see). `view` is the frame's; `moment`: a shutter's instant (none: they stand
// as their batches have them).
Drawn draw(std::span<const Batch> batches, const scene::View& view, mesh::Targets& frame, const std::optional<Moment>& moment = {});

// What `draw` works in, kept by who draws frame after frame: with it a warm frame allocates nothing. One draw at a time.
class Room {
public:
    Room();
    ~Room();
    Room(Room&& other) noexcept;
    Room& operator=(Room&& other) noexcept;

private:
    friend Drawn draw(std::span<const Batch> batches, const scene::View& view, mesh::Targets& frame, const std::optional<Moment>& moment, Room& room);
    struct Held;
    std::unique_ptr<Held> held_;
};
Drawn draw(std::span<const Batch> batches, const scene::View& view, mesh::Targets& frame, const std::optional<Moment>& moment, Room& room);

// Which particle is at a pixel of a view (`x`, `y` in pixels; a pixel's middle at +0.5), found without a frame:
// the nearest whose square holds the point and whose shape is there (more than half its cover). What an agent
// asks of a spark it sees.
struct Picked {
    scene::Id     batch = 0;
    std::uint32_t particle = 0;  // its id
    float         distance = 0;  // from the eye, along the ray
};
[[nodiscard]] std::optional<Picked> pick(std::span<const Batch> batches, const scene::View& view, float x, float y, int width, int height);

}  // namespace mrender::particle
