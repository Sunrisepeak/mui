// mstudio.project.films — films among a project's assets: read and drawn by the engine's media kernel (meng.video),
// which the assets themselves do not know (D-410).
//
//     project_assets({films()})
export module mstudio.project.films;

import std;
export import mstudio.assets;

export namespace mstudio {

// A WebM file (VP9, with Opus sound or none) as an asset of the kind `video`, kept as it came: its size, its length, its
// frames and their rate, its sound's channels in its facts; its picture at a moment.
[[nodiscard]] assets::Importer films();

}  // namespace mstudio
