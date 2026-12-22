// mstudio.project.worlds — meng's worlds and a project's material lab, as domains of the workbench.
export module mstudio.project.worlds;

import std;
export import mstudio.project;

export namespace mstudio {

// A project's worlds (`*.world.xdef.{json,ts}`): designed and played, the subject `world`.
[[nodiscard]] Domain worlds();
// Its material lab, when it has one (`matter/`): in the same workspace as the worlds.
[[nodiscard]] Domain material_lab();

}  // namespace mstudio
