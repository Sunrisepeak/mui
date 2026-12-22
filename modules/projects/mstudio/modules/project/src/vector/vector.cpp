module mstudio.project.vector;

import std;
import meng.agent;
import mcpplibs.os;
import mstudio.vector;

namespace mstudio {

namespace {

struct VectorPlugin final : Plugin {
    vector::Paths paths;
    std::vector<meng::agent::Subject*> subjects() override { return {&paths}; }
};

}  // namespace

Domain vector_operations() {
    Manifest manifest = domain_manifest("mstudio.vector");
    manifest.role = Role::service;
    manifest.design = {};
    manifest.effects = {"read"};
    return {.manifest = std::move(manifest), .make = [](const std::filesystem::path&) -> std::unique_ptr<Plugin> { return std::make_unique<VectorPlugin>(); }, .draws = {}};
}

}  // namespace mstudio
