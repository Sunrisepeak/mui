// A tool's command line: command_line's, with each command's sheet for agents written from the tree. A unit of
// its own, so that an application calling command_line links none of it (B3).
module omui;

import std;
import mcpplibs.cmdline;
import mcpplibs.cmdline.agent_skills;

namespace omui {

std::expected<CommandLine, int> tool_command_line(mcpplibs::cmdline::App line, int argc, char** argv) {
    RunOptions::declare(line);
    mcpplibs::cmdline::agent_skills::install_from_tree(line);  // the tree whole: the tool's switches and RunOptions'
    auto parsed = line.parse(argc, argv);
    if (!parsed) {
        if (!parsed.error().is_error()) return std::unexpected(0);  // --help, --version: said
        std::println(std::cerr, "{}", parsed.error().message);
        return std::unexpected(2);
    }
    if (const auto answered = line.answer_flags(*parsed)) return std::unexpected(*answered);  // --agent-skill-doc: said
    auto options = RunOptions::from(*parsed);
    if (!options) {
        std::println(std::cerr, "{}", options.error());
        return std::unexpected(2);
    }
    return CommandLine{std::move(*parsed), std::move(*options)};
}

}  // namespace omui
