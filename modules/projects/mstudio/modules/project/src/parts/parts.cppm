// mstudio.project.parts — the parts, as a domain of the workbench.
export module mstudio.project.parts;

import std;
export import mstudio.project;

export namespace mstudio {

// A project's parts (its `part@1` files): the subject `part`, which the part designer (the plugin `part.designer`), the
// generic editors and agents design.
[[nodiscard]] Domain parts();

}  // namespace mstudio
