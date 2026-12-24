// mstudio.project.views — the interfaces a project writes as data, the domain `omui.views`: its view documents, the
// subject `view` (omui.viewdoc.design), drawn by the workbench's own renderer at any zoom.
export module mstudio.project.views;

import std;
export import mstudio.project;

export namespace mstudio {

[[nodiscard]] Domain views();

}  // namespace mstudio
