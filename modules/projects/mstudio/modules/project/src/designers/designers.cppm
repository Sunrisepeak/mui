// mstudio.project.designers — the workbench's own designers, carried in the program: the script plugins of
// modules/plugins (the timeline, state machine, skeleton, formula, scene, vector and world designers), their files in
// the program (build.mcpp) and laid in a directory a plugin host reads them from.
//
//     auto carried = mstudio::designers(cache / "mstudio");
//     auto project = mstudio::Project::open({.directory = dir, .domains = …, .carried = *carried});
export module mstudio.project.designers;

import std;

export namespace mstudio {

// The designers laid in a directory under `cache` named by what they are — another version of the program lays its own
// beside it, one already whole is used as it is — and that directory: an `Opening::carried`. Error: what could not be
// written.
[[nodiscard]] std::expected<std::filesystem::path, std::string> designers(const std::filesystem::path& cache);

}  // namespace mstudio
