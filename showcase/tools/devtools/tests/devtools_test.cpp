// showcase-devtools: its command line is the repositories' common commands (mlibs.devtools); what this repository's CI
// runs — the lint, CI's lanes, govern, the surfaces and the pages — is among them.
import std;
import mcpplibs.mtest;
import mlibs.devtools.program;
import showcase.devtools.program;

using namespace mcpplibs::mtest;

static UTest cases{"showcase.devtools", [] {
    "the program's commands: the lint, CI's lanes, govern, the exported surfaces and the pages"_test = [] {
        const auto commands = mlibs::devtools::program::generic();
        for (const std::string_view name : {"lint", "ci", "govern", "api", "docs"})
            expect(std::ranges::any_of(commands, [&](const auto& command) { return command.app.name() == name; })) << name;
    };
    "its own commands: the benchmarks, each in the bench group"_test = [] {
        const auto commands = showcase::devtools::program::commands();
        for (const std::string_view name : {"competitors", "apps", "windows", "sites", "material3", "materials"})
            expect(std::ranges::any_of(commands, [&](const auto& command) { return command.app.name() == name && command.group == "bench"; })) << name;
    };
}};
