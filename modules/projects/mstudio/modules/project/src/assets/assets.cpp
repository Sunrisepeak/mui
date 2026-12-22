module mstudio.project.assets;

import std;
import meng.agent;
import mcpplibs.os;
import mstudio.assets;

namespace mstudio {

namespace {

struct AssetsPlugin final : Plugin {
    assets::Assets held;
    explicit AssetsPlugin(const std::filesystem::path& directory) : held(directory) {}
    std::vector<meng::agent::Subject*> subjects() override { return {&held}; }
};

}  // namespace

Domain project_assets() {
    return {.manifest = domain_manifest("mstudio.assets"), .make = [](const std::filesystem::path& project) -> std::unique_ptr<Plugin> { return std::make_unique<AssetsPlugin>(project); }, .draws = {}};
}

}  // namespace mstudio
