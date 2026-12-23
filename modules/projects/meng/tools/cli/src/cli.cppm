// meng — the toolchain whole (convergence plan §4.5, D-203): every project's toolkit behind one tool kernel (T0).
// `run` is the command line: the program is it and nothing else, and a test asks it the same way.
export module meng.cli;

import std;
export import meng.agent;
import meng.video.tool;

export namespace meng::cli {

// A command line (its words, the program's name first): records to `out`, what went wrong to `errors`; the exit
// code. `mcp` serves the toolkits on `in` and `out` until `in` ends.
int run(std::span<const std::string> argv, std::istream& in, std::ostream& out, std::ostream& errors);

// The sources a film is drawn from (films.cpp), by name: hanim's `animation` and omui's `view` — a view's frames drawn
// on a headless host's clock —, with what their modules import. A program adds its own to them and makes its films'
// subject (meng.video.tool's `Video`).
[[nodiscard]] meng::video::tool::Sources video_sources();
// Films as a subject: meng.video's toolkit with those sources, for a program that makes them beside its own
// (`mstudio render`).
[[nodiscard]] std::unique_ptr<meng::agent::Subject> films();

}  // namespace meng::cli

namespace meng::cli {

// An animation document's frames (animation.cpp): hanim's, drawn on several threads a few ahead of the encoder.
[[nodiscard]] meng::video::tool::Source animation_source();

}  // namespace meng::cli
