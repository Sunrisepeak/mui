// mstudio.project.vector — the vector operations, as a service of the workbench.
export module mstudio.project.vector;

import std;
export import mstudio.project;

export namespace mstudio {

// The vector operations: the subject `vector`, which the vector tools (the plugin `vector.tools`) compute outlines with.
[[nodiscard]] Domain vector_operations();

}  // namespace mstudio
