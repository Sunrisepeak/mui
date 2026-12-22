module mstudio.project.worlds;

import std;
import meng.agent;
import mcpplibs.os;
import mstudio.assets;
import meng.runtime.world;
import meng.matter.lab;

namespace mstudio {

namespace {

// The subject `world`: a project's world documents designed (outline, properties, the 3D designer, the timeline with its
// consequences) and played from them (seats, pace).
struct WorldDomain final : Plugin {
    assets::Assets looks;  // the project's store: what its entities look like, loaded when a world is played
    meng::runtime::World world;
    explicit WorldDomain(const std::filesystem::path& directory) : looks(directory), world(directory) { world.resolve_with(&looks, "desktop"); }
    std::vector<meng::agent::Subject*> subjects() override { return {&world}; }
};

// The subjects `lab` (designed: its materials, laws and channels), `field`, `matter` and `frame`. A project without a
// lab has none of them.
struct LabDomain final : Plugin {
    std::unique_ptr<meng::matter::lab::Lab> lab;
    explicit LabDomain(const std::filesystem::path& directory) {
        std::error_code ignored;
        if (!std::filesystem::is_regular_file(directory / "matter" / "scene.json", ignored)) return;
        if (auto opened = meng::matter::lab::Lab::open(directory / "matter")) lab = std::move(*opened);
    }
    std::vector<meng::agent::Subject*> subjects() override { return lab ? lab->subjects() : std::vector<meng::agent::Subject*>{}; }
};

}  // namespace

Domain worlds() {
    return {.manifest = domain_manifest("meng.world"), .make = [](const std::filesystem::path& project) -> std::unique_ptr<Plugin> { return std::make_unique<WorldDomain>(project); }, .draws = {}};
}

Domain material_lab() {
    return {.manifest = domain_manifest("meng.matter.lab"), .make = [](const std::filesystem::path& project) -> std::unique_ptr<Plugin> { return std::make_unique<LabDomain>(project); }, .draws = {}};
}

}  // namespace mstudio
