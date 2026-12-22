// mstudio:program in a page, which runs no program of its own: a plugin that is one says so and is not started.
module mstudio;

import std;
import :program;

namespace mstudio {

struct Program::State {};

Program::Program(std::unique_ptr<State> state) : state_(std::move(state)) {}
Program::Program(Program&&) noexcept = default;
Program& Program::operator=(Program&&) noexcept = default;
Program::~Program() = default;

ServiceBounds Program::bounds() noexcept { return {.memory = "none", .processor = "none", .network = "none"}; }
std::expected<Program, std::string> Program::start(const ServiceLaunch&, const ServiceLimits&) {
    return std::unexpected(std::string("a page starts no program: open the project in a window (`mstudio open`), and follow it from here"));
}
void Program::write(std::string_view) {}
std::string Program::output() { return {}; }
std::string Program::errors() { return {}; }
std::optional<Program::End> Program::ended() { return std::nullopt; }
void Program::kill() {}
void Program::stop() {}
std::uint64_t Program::id() const noexcept { return 0; }

}  // namespace mstudio
