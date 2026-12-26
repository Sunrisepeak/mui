module mstudio.devtools.program;

import std;
import mcpplibs.cmdline;
import mlibs.devtools.program;
import mstudio.devtools.eval;
import mstudio.devtools.states;

namespace mstudio::devtools::program {

std::vector<mlibs::devtools::program::Command> commands() {
    std::vector<mlibs::devtools::program::Command> out;
    out.push_back({.app = mstudio::devtools::eval::command().action(
                       [](const mcpplibs::cmdline::ParsedArgs& given) { return mstudio::devtools::eval::run(given, mlibs::devtools::program::root()); })});
    namespace states = mstudio::devtools::states;
    out.push_back({.app = states::command().action(
                       [](const mcpplibs::cmdline::ParsedArgs& given) { return states::run(given, mlibs::devtools::program::root()); }),
                   .group = "check"});
    out.push_back({.app = states::window_command().action([](const mcpplibs::cmdline::ParsedArgs& given) { return states::window(given); }), .group = "check"});
    return out;
}

}  // namespace mstudio::devtools::program
