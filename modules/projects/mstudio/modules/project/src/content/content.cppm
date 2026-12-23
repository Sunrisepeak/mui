// mstudio.project.content — a project's code, films, banks and music as domains of the workbench (D-425): the subjects
// `code`, `film` and `sound` over one reading of its content.
export module mstudio.project.content;

import std;
export import mstudio.project;
export import meng.video.tool;
import meng.agent.documents.code;
import mlibs.xdef.tool;

export namespace mstudio {

// `films`: what draws a film's shots, by name. `modules`: what a project's code imports by name beside "hanim",
// "meng/audio" and "meng/video", which are carried here. `shared`: what the program's domains share of a project — its
// code, and `animation`'s drawing of its shots, which a film's moment borrows (none: its own, every shot drawn by
// `films`).
[[nodiscard]] Domain content(meng::video::tool::Sources films = {}, std::vector<mlibs::ts::NamedModule> modules = {}, std::shared_ptr<Shared> shared = {});

}  // namespace mstudio
