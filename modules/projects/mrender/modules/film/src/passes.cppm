// mrender.film:passes — what a film is exposed and developed with, a step each: the reference's on the CPU, or a device's.
// The steps' order is the film's own (film.cpp), written once over these.
module mrender.film:passes;

import std;
import :picture;

namespace mrender::film {

// How many lamps a plane is lit by: plane.slang's.
constexpr std::size_t most_lamps = 64;

class Passes {
public:
    virtual ~Passes() = default;
    // A picture of `width` × `height`, nothing kept of the last.
    virtual Done begin(int width, int height) = 0;
    // The instant's light: the backdrop, what stands in the world, the air between.
    virtual Done world(const Instant& instant) = 0;
    // Over that light, each: the world's points, a lamp's light in the air, a plane.
    virtual Done points(const Instant& instant) = 0;
    virtual void halo(const Halo& halo) = 0;
    virtual Done plane(const Plane& plane, std::span<const Lamp> lamps) = 0;
    // The instant's light added to what is kept, `weight` of it; `first`: nothing is kept of this picture yet, and it
    // begins the sum.
    virtual Done keep(float weight, bool first) = 0;
    // What is kept — `summed`; else the instant itself — shown as a display shows it; a device's onto `onto` where it
    // is given.
    virtual Done develop(const Develop& how, bool summed, mlibs::rhi::Texture onto) = 0;
    virtual Done copy(raster::Surface& picture) = 0;
    [[nodiscard]] virtual mlibs::rhi::Texture texture() const noexcept { return {}; }
    [[nodiscard]] virtual const mesh::Targets* targets() const noexcept { return nullptr; }
    [[nodiscard]] const Told& last() const noexcept { return last_; }

protected:
    Told last_;
};

// What each place of a world's meshes holds beside what it held the instant before: nothing, the same mesh, the same
// triangles with their corners elsewhere, or another mesh.
enum class Place : std::uint8_t { empty, same, moved, another };
class Places {
public:
    // One for each place, and for each there was before and is no more (empty).
    [[nodiscard]] std::span<const Place> look(const World& world);
    // What was in each is not taken to be there any more: the next look finds each mesh another.
    void forget() noexcept {
        for (Held& held : held_) held = {};
    }

private:
    struct Held {
        const mlibs::geom::ClusteredMesh* mesh = nullptr;
        std::uint64_t                     version = 0;
        std::size_t                       corners = 0;
        std::vector<std::uint32_t>        indices;
    };
    std::vector<Held>  held_;
    std::vector<Place> now_;
};

// A tree of the triangles of each mesh that something in the world casts with, kept for as long as its place holds that
// mesh; one whose corners moved is refitted to them — and, its boxes no longer near its triangles after so many times, made
// again.
class Trees {
public:
    void follow(std::span<const Place> places);  // each instant, whether its trees are asked for or not
    [[nodiscard]] std::span<const mlibs::geom::Bvh* const> of(const World& world);

private:
    static constexpr std::uint32_t most_refits = 64;
    struct Kept {
        std::unique_ptr<mlibs::geom::Bvh> tree;
        bool                              fits = false;  // the mesh as it is now
        std::uint32_t                     refits = 0;
    };
    std::vector<Kept>                    kept_;
    std::vector<const mlibs::geom::Bvh*> trees_;
};

[[nodiscard]] std::unique_ptr<Passes> reference();
[[nodiscard]] std::expected<std::unique_ptr<Passes>, std::string> on_device(mlibs::rhi::Device& device, const Settings& settings);

// What the air shows of a halo's lamp at its middle: what has gone through air is paler than its lamp.
[[nodiscard]] inline Vec3 in_air(const Halo& halo) noexcept {
    const float pale = 0.2126f * halo.colour.x + 0.7152f * halo.colour.y + 0.0722f * halo.colour.z;
    return (halo.colour * 0.75f + Vec3{pale, pale, pale} * 0.25f) * halo.share;
}

}  // namespace mrender::film
