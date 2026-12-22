// hanim.studio:character — a character in a document's world: a glTF node's file, its skeleton and clips, doing what the
// document says of it at any moment (hanim.skeleton's `Performer`), its meshes bent and what hangs on its joints
// carried. The unit the world's scene, the pictures and the design share; not exported.
module hanim.studio:character;

import std;
import mlibs.math;
import mlibs.geom;
import hanim.document;
import hanim.skeleton;
import hanim.skeleton.gltf;
import mrender.asset;

namespace hanim::studio {

using namespace hanim::document;

class Character {
public:
    // Of a file read, kept here; `where`: the node's pointer in its document, for what is wrong.
    [[nodiscard]] static std::expected<Character, Problems> make(const CharacterSpec& spec, mrender::asset::Imported imported, const std::string& where);

    // What it looks at (its looks, in order) and then reaches for: whose places `pose` is given.
    [[nodiscard]] std::span<const CharacterSpec::Goal> goals() const noexcept { return goals_; }
    // Its pose at a time, the goals' places in the file's space.
    void pose(double time, std::span<const mlibs::math::Vec3> places) { performer_->pose(time, places); }
    // Its meshes bent to the pose, for the renderer that draws from corners; a device bends by `matrices`.
    void bend() { bent_.bend(performer_->skin()); }

    [[nodiscard]] const mrender::asset::Imported& file() const noexcept { return *file_; }
    [[nodiscard]] const skeleton::Performer& performer() const noexcept { return *performer_; }
    [[nodiscard]] skeleton::gltf::Bent& bent() noexcept { return bent_; }
    // A box in the file's space that holds the bent meshes at this pose.
    [[nodiscard]] mlibs::geom::Box3 bounds() const noexcept { return bent_.box(performer_->model()); }
    // The file's instances its skin bends, and those that hang on a joint, each with its place in the file's space at this pose.
    [[nodiscard]] std::span<const std::uint32_t> skinned() const noexcept { return skinned_; }
    struct Carried {
        std::uint32_t    instance = 0, joint = 0;
        mlibs::math::Mat4 from_joint;  // the instance in the joint's space
    };
    [[nodiscard]] std::span<const Carried> carried() const noexcept { return carried_; }

private:
    std::unique_ptr<mrender::asset::Imported> file_;  // where the bent meshes find theirs at rest
    std::optional<skeleton::Performer>        performer_;
    skeleton::gltf::Bent                      bent_;
    std::vector<CharacterSpec::Goal>          goals_;
    std::vector<std::uint32_t>                skinned_;
    std::vector<Carried>                      carried_;
};

}  // namespace hanim::studio
