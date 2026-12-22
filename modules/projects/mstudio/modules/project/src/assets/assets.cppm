// mstudio.project.assets — a project's assets and their browser, as a domain of the workbench.
export module mstudio.project.assets;

import std;
export import mstudio.project;
export import mstudio.assets;

export namespace mstudio {

// The project's assets: the subject `asset` and its browser. After the documents, which the editors open first. The
// importers a program adds to those the assets have (`films()`, mstudio.project.films) are its to give.
[[nodiscard]] Domain project_assets(std::vector<assets::Importer> importers = {});

}  // namespace mstudio
