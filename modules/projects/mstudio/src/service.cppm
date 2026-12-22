// mstudio:service — a plugin that is a program of its own (`tier: "service"`, the plan 2026-12-21's PL1): a design
// service or operations served from outside the workbench, in whatever language, spoken to by the agent kernel's
// protocol — a request a line on its standard input, its answer's records a line each on its standard output. A program
// built on the kernel serves as it is (`meng::agent::serve`); one that is not reads a line of JSON and writes one.
//
// The workbench is held apart from it. A crash ends its requests with an error that says so, not the workbench; it is
// started again, and given up after `exits` ends within `within`. What it may use is bounded, a request it does not
// answer in time ends it, and it reaches no network unless its manifest says so. Its life is a state machine
// (mlibs.statechart): stopped → starting → ready, back through `waiting` after an end, to `given up`.
export module mstudio:service;

import std;
import meng.agent;

export namespace mstudio {

// What starts it.
struct ServiceLaunch {
    std::string name;                    // the plugin's: what its log and its errors call it
    std::filesystem::path program;       // its program, or a name found on PATH
    std::vector<std::string> arguments;
    std::filesystem::path directory;     // where it runs: the project's
    std::vector<std::pair<std::string, std::string>> environment;  // beside the few variables every program needs
    bool network = false;                // it may reach the network
};

struct ServiceLimits {
    std::chrono::milliseconds start{5000};    // until it answers the first time
    std::chrono::milliseconds answer{30000};  // the longest a request may wait: it is ended as not responding
    std::uint64_t memory_bytes = 512u << 20;  // held on it and everything it starts
    std::chrono::milliseconds processor{0};   // the processor time one run of it may use (0: not bounded)
    int exits = 3;                            // so many ends …
    std::chrono::milliseconds within{60000};  // … within this: given up, until a person starts it again
};

enum class ServiceState : std::uint8_t { stopped, starting, ready, waiting, given_up };
[[nodiscard]] std::string_view service_state_name(ServiceState state) noexcept;

// How this system holds a bound on a program it starts: `held` by the system, `supervised` (watched, and ended past
// it), or `none` (not here).
struct ServiceBounds {
    std::string_view memory, processor, network;
};
[[nodiscard]] ServiceBounds service_bounds() noexcept;

class Service final : public meng::agent::Session {
public:
    // `told`: its state changed ("starting", "ready", "waiting", "given up", "stopped"), `why` its last end.
    using Told = std::function<void(ServiceState state, std::string_view why)>;
    Service(ServiceLaunch launch, ServiceLimits limits, Told told = {});
    ~Service() override;
    Service(const Service&) = delete;
    Service& operator=(const Service&) = delete;

    // Started, or started again after it was given up. Stopped: asked to end, then ended; what it was asked is refused.
    void start();
    void stop();
    [[nodiscard]] ServiceState state() const noexcept;
    // Why it last ended ("it went past its memory (512 MiB)", "it did not answer `tables.set` within 30 s", "exit 3: …"
    // with the last line it wrote to its error stream); empty: it has not.
    [[nodiscard]] const std::string& why() const noexcept;
    // How often it ended since it was started by hand; what it uses now.
    [[nodiscard]] std::size_t ends() const noexcept;
    [[nodiscard]] std::uint64_t process() const noexcept;  // its process's id (0: none)
    // Requests on their way.
    [[nodiscard]] std::size_t asked() const noexcept;

    // One request (a JSON object, without `re`): its records given to `reply` as they come, at a `poll`. While it
    // starts, a request waits for it; stopped or given up, it is refused, saying why.
    void request(std::string_view line, const meng::agent::Reply& reply) override;
    // Its output read, its life moved on. It never waits.
    void poll() override;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace mstudio
