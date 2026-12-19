module mstudio.devtools.program;

import std;
import mcpplibs.cmdline;
import mlibs.devtools.program;
import mstudio.devtools.eval;

namespace mstudio::devtools::program {

std::vector<mlibs::devtools::program::Command> commands() {
    std::vector<mlibs::devtools::program::Command> out;
    out.push_back({.app = mstudio::devtools::eval::command().action(
                       [](const mcpplibs::cmdline::ParsedArgs& given) { return mstudio::devtools::eval::run(given, mlibs::devtools::program::root()); })});
    return out;
}

}  // namespace mstudio::devtools::program
