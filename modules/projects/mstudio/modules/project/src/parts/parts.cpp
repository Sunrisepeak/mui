module mstudio.project.parts;

import std;
import meng.agent;
import mstudio.part;

namespace mstudio {

namespace {

struct PartsDomain final : Plugin {
    part::Parts designed;
    explicit PartsDomain(const std::filesystem::path& directory) : designed(directory) {}
    std::vector<meng::agent::Subject*> subjects() override { return {&designed}; }
};

}  // namespace

Domain parts() {
    return {.manifest = domain_manifest("mstudio.part"), .make = [](const std::filesystem::path& project) -> std::unique_ptr<Plugin> { return std::make_unique<PartsDomain>(project); }, .draws = {}};
}

}  // namespace mstudio
