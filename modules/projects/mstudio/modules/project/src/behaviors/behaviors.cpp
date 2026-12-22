module mstudio.project.behaviors;

import std;
import meng.agent;
import mcpplibs.os;
import omui.ui.canvas.design;

namespace mstudio {

namespace {

struct BehaviorsDomain final : Plugin {
    omui::world::design::Behaviors behaviors;
    explicit BehaviorsDomain(const std::filesystem::path& directory) : behaviors(directory) {}
    std::vector<meng::agent::Subject*> subjects() override { return {&behaviors}; }
};

}  // namespace

Domain behaviors() {
    return {.manifest = domain_manifest("omui.behaviors"), .make = [](const std::filesystem::path& project) -> std::unique_ptr<Plugin> { return std::make_unique<BehaviorsDomain>(project); }, .draws = {}};
}

}  // namespace mstudio
