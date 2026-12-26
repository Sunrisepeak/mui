// mstudio:program on a system: a process of its own, by mcpplibs.os.
module mstudio;

import std;
import mcpplibs.os;
import :program;

namespace mstudio {

namespace process = mcpplibs::os::process;

namespace {

std::string_view held_how(process::limited how) noexcept {
    switch (how) {
        case process::limited::held: return "held";
        case process::limited::supervised: return "supervised";
        case process::limited::none: return "none";
    }
    return "none";
}
template <class Chunk>
std::string arrived(const Chunk& some) {
    return some && *some ? std::string(**some) : std::string();
}

}  // namespace

struct Program::State {
    process::process running;
};

Program::Program(std::unique_ptr<State> state) : state_(std::move(state)) {}
Program::Program(Program&&) noexcept = default;
Program& Program::operator=(Program&&) noexcept = default;
Program::~Program() = default;

ServiceBounds Program::bounds() noexcept {
    return {.memory = held_how(process::how_limited(process::limit_kind::memory)), .processor = held_how(process::how_limited(process::limit_kind::processor)),
            .network = process::can_hold_off_network() ? "held" : "none"};
}

std::expected<Program, std::string> Program::start(const ServiceLaunch& launch, const ServiceLimits& limits) {
    process::spawn_options options;
    options.program = launch.program;
    options.args = launch.arguments;
    options.cwd = launch.directory;
    // What every program needs to run, and what it is given; not what this process happens to hold.
    options.clear_env = true;
    for (const std::string_view name : {"PATH", "HOME", "LANG", "LC_ALL", "TZ", "TMPDIR", "TEMP", "TMP", "SystemRoot", "SYSTEMROOT", "USERPROFILE", "APPDATA", "LOCALAPPDATA", "PATHEXT", "LD_LIBRARY_PATH", "DYLD_LIBRARY_PATH"})
        if (auto value = mcpplibs::os::env::get(std::string(name))) options.env.emplace_back(name, *value);
    for (const auto& [name, value] : launch.environment) options.env.emplace_back(name, value);
    options.in = process::stdio::pipe;
    options.own_unit = true;
    options.bound_lifetime = true;
    if (process::how_limited(process::limit_kind::memory) != process::limited::none && limits.memory_bytes) options.limit.memory = limits.memory_bytes;
    if (process::how_limited(process::limit_kind::processor) != process::limited::none && limits.processor.count()) options.limit.processor = limits.processor;
    options.no_network = !launch.network && process::can_hold_off_network();
    auto made = process::process::spawn(options);
    if (!made) return std::unexpected(made.error().message());
    return Program(std::make_unique<State>(std::move(*made)));
}

void Program::write(std::string_view bytes) { (void)state_->running.write(bytes); }
std::string Program::output() { return arrived(state_->running.read_output_for(std::chrono::milliseconds(0))); }
std::string Program::errors() { return arrived(state_->running.read_error_for(std::chrono::milliseconds(0))); }
std::optional<Program::End> Program::ended() {
    const auto status = state_->running.try_wait();
    if (!status || !*status) return std::nullopt;
    const process::exit_status how = **status;
    return End{.past = how.limit == process::limit_kind::memory      ? End::Bound::memory
                       : how.limit == process::limit_kind::processor ? End::Bound::processor
                                                                     : End::Bound::none,
               .by_environment = how.by_environment,
               .code = how.code};
}
void Program::kill() { state_->running.kill(); }
void Program::stop() {
    state_->running.close_input();
    if (const auto ended = state_->running.wait_for(std::chrono::milliseconds(200)); !ended || !*ended) kill();
}
std::uint64_t Program::id() const noexcept { return state_->running.id(); }

}  // namespace mstudio
