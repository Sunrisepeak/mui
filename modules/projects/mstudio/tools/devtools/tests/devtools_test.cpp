// mstudio-devtools: its command line is the repositories' common commands (mlibs.devtools); what this repository's CI
// runs — the lint, CI's lanes, govern, the surfaces and the pages — is among them.
import std;
import mcpplibs.mtest;
import mlibs.devtools.program;
import mstudio.devtools.program;

using namespace mcpplibs::mtest;

static UTest cases{"mstudio.devtools", [] {
    "the program's commands: the lint, CI's lanes, govern, the exported surfaces and the pages"_test = [] {
        const auto commands = mlibs::devtools::program::generic();
        for (const std::string_view name : {"lint", "ci", "govern", "api", "docs"})
            expect(std::ranges::any_of(commands, [&](const auto& command) { return command.app.name() == name; })) << name;
    };
    "its own commands: the evaluations"_test = [] {
        const auto commands = mstudio::devtools::program::commands();
        for (const std::string_view name : {"eval"})
            expect(std::ranges::any_of(commands, [&](const auto& command) { return command.app.name() == name && command.group == ""; })) << name;
    };
}};
