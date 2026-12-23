module mstudio.project.assets;

import std;
import meng.agent;
import mcpplibs.os;
import mstudio.assets;

namespace mstudio {

namespace {

struct AssetsPlugin final : Plugin {
    assets::Assets held;
    AssetsPlugin(const std::filesystem::path& directory, std::vector<assets::Importer> importers) : held(directory, std::move(importers)) {}
    std::vector<meng::agent::Subject*> subjects() override { return {&held}; }
};

}  // namespace

Domain project_assets(std::vector<assets::Importer> importers) {
    return {.manifest = domain_manifest("mstudio.assets"),
            .make = [importers = std::move(importers)](const std::filesystem::path& project) -> std::unique_ptr<Plugin> { return std::make_unique<AssetsPlugin>(project, importers); },
            .draws = {},
            .pictured = {"asset"}};
}

}  // namespace mstudio
