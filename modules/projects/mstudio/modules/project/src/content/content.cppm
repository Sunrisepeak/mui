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
// "meng/audio" and "meng/video", which are carried here. `projects`: the program's projects, where another domain reads
// and writes the same code (`animation`; none: its own).
[[nodiscard]] Domain content(meng::video::tool::Sources films = {}, std::vector<mlibs::ts::NamedModule> modules = {},
                             std::shared_ptr<meng::agent::documents::code::Projects> projects = {});

}  // namespace mstudio
