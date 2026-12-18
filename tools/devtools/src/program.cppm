// mlibs.devtools.program — a repository's tool made of parts (design 2026-12-17 §5.1, D-312): mlibs.devtools' own
// commands (the lint, govern, ci and its lanes, api, docs, closure, llvm, consumer, gpu, lead, incremental, rename)
// and the commands each part adds, one command line. `mcpp run` runs no program of a dependency, so every repository
// has a thin program of its own on this: mlibs-devtools here, `<repository>-devtools` in each repository, the system's tool
// for the whole tree before the cut-over.
export module mlibs.devtools.program;

import std;
import mcpplibs.cmdline;

export namespace mlibs::devtools::program {

// A command a part adds, its action bound (cmdline runs the nearest action on a line's path, with that command's
// parse): at the top level, or one of a group several parts add to ("check", "bench"), which the program makes once,
// described by the first command that names the group with a description.
struct Command {
    mcpplibs::cmdline::App app;
    std::string group;              // "" at the top level
    std::string group_description;  // the group's, said once
};

// The workspace the line names (--root DIR; else the current directory), for the actions.
[[nodiscard]] const std::filesystem::path& root();

// mlibs.devtools' own commands.
[[nodiscard]] std::vector<Command> generic();

// The program: its commands, parsed from the line and run (the status of the action; 2 for a line that does not
// parse). `name` is what messages tell a person to run.
int main(int argc, char** argv, std::string_view name, std::string_view description, std::vector<Command> commands);

}  // namespace mlibs::devtools::program
