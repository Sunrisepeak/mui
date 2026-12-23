// mrender.film:passes — what a film is exposed and developed with, a step each: the reference's on the CPU, or a device's.
// The steps' order is the film's own (film.cpp), written once over these.
module mrender.film:passes;

import std;
import :picture;

namespace mrender::film {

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
    // The instant's light added to what is kept, `weight` of it.
    virtual Done keep(float weight) = 0;
    // What is kept — the instant itself, where nothing was — shown as a display shows it.
    virtual Done develop(const Develop& how) = 0;
    virtual Done copy(raster::Surface& picture) = 0;
    [[nodiscard]] virtual mlibs::rhi::Texture texture() const noexcept { return {}; }
    [[nodiscard]] virtual const mesh::Targets* targets() const noexcept { return nullptr; }
    [[nodiscard]] const Told& last() const noexcept { return last_; }

protected:
    Told last_;
};

// A tree of the triangles of each mesh that something in the world casts with, kept for as long as its place holds that
// mesh.
class Trees {
public:
    [[nodiscard]] std::span<const mlibs::geom::Bvh* const> of(const World& world);

private:
    struct Kept {
        const mlibs::geom::ClusteredMesh* mesh = nullptr;
        std::uint64_t                     version = 0;
        std::unique_ptr<mlibs::geom::Bvh> tree;
    };
    std::vector<Kept>                    kept_;
    std::vector<const mlibs::geom::Bvh*> trees_;
};

[[nodiscard]] std::unique_ptr<Passes> reference();

}  // namespace mrender::film
