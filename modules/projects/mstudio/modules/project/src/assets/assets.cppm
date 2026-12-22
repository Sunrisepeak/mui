// mstudio.project.assets — a project's assets and their browser, as a domain of the workbench.
export module mstudio.project.assets;

import std;
export import mstudio.project;

export namespace mstudio {

// The project's assets: the subject `asset` and its browser. After the documents, which the editors open first.
[[nodiscard]] Domain project_assets();

}  // namespace mstudio
