// mrender.mesh:shapes — the shapes of a scene, each with the mesh one view of it needs.
//
//     mesh::Shapes shapes;
//     shapes.cut(standing, scene, view, height);      // each instance of `scene` given its mesh for this view
//     scene::extract(scene, view, seen);
//     pass.draw(scene, seen, view, {.meshes = shapes.meshes(), .materials = materials}, frame);
//
// A mesh has one fineness; a shape (`mlibs.geom`'s `Shape`) has the one each view asks of it. This is what stands between
// the two, once for everything that draws shapes: it tells each shape where the eye is, keeps the meshes it gives, and
// says which place of `Assets::meshes` each has. What is drawn is a function of the shapes and the view alone; what is
// kept from the view before only saves making it again.
export module mrender.mesh:shapes;

import std;
import mlibs.geom;
import mlibs.math;
import mrender.scene;

export namespace mrender::mesh {

// A shape and where it stands, in the space the view looks at: turned and sized about its own middle. A world larger than
// floats hold is given less a place near what is looked at, which the caller takes away in doubles.
struct Standing {
    mrender::scene::Id                        id = 0;  // its instance
    std::shared_ptr<const mlibs::geom::Shape> shape;
    mlibs::math::Vec3d                        at;
    mlibs::math::Quat                         turn;
    mlibs::math::Vec3d                        size{1, 1, 1};
};

class Shapes {
public:
    // Each of `standing` cut for `view`, whose picture is `height` pixels high, and its instance in `scene` given its
    // mesh's place, box and world — where they are another than it has: cut again for the same view, nothing is changed
    // and nothing allocated. The places count from `first`: before it stand the meshes the caller has himself.
    void cut(std::span<const Standing> standing, mrender::scene::Scene& scene, const mrender::scene::View& view, int height, std::uint32_t first = 0);

    // The meshes, in their places from `first` on.
    [[nodiscard]] std::span<const mlibs::geom::ClusteredMesh* const> meshes() const noexcept { return meshes_; }
    // The same, kept: a device that holds what stood in a place loads it again only where another now stands there. A
    // place nothing is drawn from now is empty.
    [[nodiscard]] std::span<const std::shared_ptr<const mlibs::geom::Drawn>> places() const noexcept { return places_; }
    // Which mesh each place holds, as a number: another number, another mesh (or none now). Never the same twice.
    [[nodiscard]] std::span<const std::uint64_t> versions() const noexcept { return versions_; }

    // An instance's mesh as it was last cut; none: it was not among what stood.
    [[nodiscard]] std::shared_ptr<const mlibs::geom::Drawn> drawn(mrender::scene::Id id) const noexcept;
    // Which part of an instance's shape a ray meets first, as it is drawn now (`Shape::part_name` says what it is called).
    // For a click: it looks at each of the mesh's triangles.
    [[nodiscard]] std::optional<std::uint32_t> part(const mrender::scene::Scene& scene, mrender::scene::Id id, const mlibs::geom::Ray& ray) const;

private:
    struct Kept {
        std::shared_ptr<const mlibs::geom::Shape> shape;
        std::shared_ptr<const mlibs::geom::Drawn> drawn;
        std::uint64_t                             cut = 0;  // the last time it stood
    };
    std::unordered_map<mrender::scene::Id, Kept>             kept_;
    std::vector<std::shared_ptr<const mlibs::geom::Drawn>>   places_;
    std::vector<const mlibs::geom::ClusteredMesh*>           meshes_;
    std::vector<std::uint64_t>                               versions_;
    std::uint64_t                                            placed_ = 0;  // how many times a place has been given another
    std::vector<std::pair<const mlibs::geom::Drawn*, std::uint32_t>> place_of_;  // of this cut's, for as long as it takes
    mlibs::geom::Asked                                       asked_;
    std::uint64_t                                            cuts_ = 0;
};

}  // namespace mrender::mesh
