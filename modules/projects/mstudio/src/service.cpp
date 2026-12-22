// mstudio:service (service.cppm): a plugin's program started, spoken to over its standard streams, bounded, and
// started again after it ends.
module mstudio;

import std;
import openas;
import meng.agent;
import mlibs.json;
import mlibs.log;
import mlibs.statechart;
import mcpplibs.os;

namespace mstudio {

namespace {

namespace chart = mlibs::statechart;
namespace process = mcpplibs::os::process;
using Clock = std::chrono::steady_clock;

// Its life. An end is counted before it is told (`left`: how many more within the window it is started again after), so
// the machine alone decides what follows it.
struct Life {
    chart::Builder builder;
    chart::InputId run = builder.boolean("run"), first = builder.boolean("first"), left = builder.number("left");
    chart::EventId met = builder.event("met"), ended = builder.event("ended"), again = builder.event("again");
    chart::StateId stopped = builder.state("stopped"), starting = builder.state("starting"), ready = builder.state("ready"), waiting = builder.state("waiting"),
                   given_up = builder.state("given_up");
    chart::Chart made = [this] {
        using chart::Condition;
        builder.transition({.from = stopped, .to = starting, .when = Condition::is(run)});
        builder.transition({.from = starting, .to = ready, .on = met});
        for (const chart::StateId from : {starting, ready}) {
            builder.transition({.from = from, .to = given_up, .on = ended, .when = Condition::compare(left, chart::Compare::less_equal, 0)});
            builder.transition({.from = from, .to = waiting, .on = ended});
        }
        // At once after the first end, a second after the ones that follow it.
        builder.transition({.from = waiting, .to = starting, .when = Condition::is(first), .after = chart::flicks(0.05)});
        builder.transition({.from = waiting, .to = starting, .after = chart::flicks(1)});
        builder.transition({.from = given_up, .to = starting, .on = again});
        for (const chart::StateId from : {starting, ready, waiting, given_up}) builder.transition({.from = from, .to = stopped, .when = !Condition::is(run)});
        auto built = builder.build();
        return std::move(*built);
    }();
};
const Life& life() {
    static const Life made;
    return made;
}

std::string_view limited_name(process::limited how) noexcept {
    switch (how) {
        case process::limited::held: return "held";
        case process::limited::supervised: return "supervised";
        case process::limited::none: return "none";
    }
    return "none";
}

std::string size_text(std::uint64_t bytes) { return bytes >= (1u << 20) ? std::format("{} MiB", bytes >> 20) : std::format("{} KiB", bytes >> 10); }

}  // namespace

std::string_view service_state_name(ServiceState state) noexcept {
    switch (state) {
        case ServiceState::stopped: return "stopped";
        case ServiceState::starting: return "starting";
        case ServiceState::ready: return "ready";
        case ServiceState::waiting: return "waiting";
        case ServiceState::given_up: return "given up";
    }
    return "stopped";
}

ServiceBounds service_bounds() noexcept {
    return {.memory = limited_name(process::how_limited(process::limit_kind::memory)), .processor = limited_name(process::how_limited(process::limit_kind::processor)),
            .network = process::can_hold_off_network() ? "held" : "none"};
}

struct Service::Impl {
    ServiceLaunch launch;
    ServiceLimits limits;
    Told told;
    chart::Run run{life().made};
    Clock::time_point began = Clock::now(), started{};
    ServiceState shown = ServiceState::stopped;
    std::optional<process::process> program;
    std::string out, err, last_error, why, cause;  // `cause`: why this side ended it, before its status says so
    std::deque<Clock::time_point> window;          // its ends within the window
    std::size_t ends = 0;
    std::uint64_t number = 0;

    struct Asked {
        std::string line, operation;
        meng::agent::Reply reply;
        std::optional<Clock::time_point> sent;  // none: it waits for the program to start
    };
    std::map<std::uint64_t, Asked> asked;
    std::uint64_t hello = 0;  // the request that tells it is there

    [[nodiscard]] double now() const { return std::chrono::duration<double>(Clock::now() - began).count(); }
    [[nodiscard]] ServiceState state() const {
        const Life& states = life();
        if (run.active(states.starting)) return ServiceState::starting;
        if (run.active(states.ready)) return ServiceState::ready;
        if (run.active(states.waiting)) return ServiceState::waiting;
        if (run.active(states.given_up)) return ServiceState::given_up;
        return ServiceState::stopped;
    }
    // The state's own work, once each time it is entered; and those who follow it told.
    void enter() {
        while (state() != shown) {
            shown = state();
            if (shown == ServiceState::starting) spawn();
            if (shown == ServiceState::ready) flush();
            if (shown == ServiceState::stopped || shown == ServiceState::given_up) refuse_all();
            mlibs::log::log(shown == ServiceState::given_up ? mlibs::log::Level::warning : mlibs::log::Level::info, category(),
                            why.empty() || shown == ServiceState::ready ? std::string(service_state_name(shown)) : std::format("{}: {}", service_state_name(shown), why), std::source_location::current());
            if (told) told(shown, why);
        }
    }
    [[nodiscard]] std::string category() const { return std::format("studio.plugin.{}", launch.name); }

    void spawn() {
        out.clear(), err.clear(), last_error.clear(), cause.clear();
        started = Clock::now();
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
        if (!made) return end(std::format("it could not be started: {}", made.error().message()));
        program.emplace(std::move(*made));
        // Its first answer says it is there.
        hello = ++number;
        write(std::format(R"({{"re":{},"op":"subjects"}})", hello));
    }
    // A line sent; a program that reads no more has ended, or is ending: its status says why.
    void write(std::string line) {
        line += '\n';
        if (program) (void)program->write(line);
    }
    void send(std::uint64_t re, Asked& one) {
        one.sent = Clock::now();
        write(one.line.empty() ? std::string() : std::format(R"({{"re":{},{})", re, std::string_view(one.line).substr(1)));
    }
    void flush() {
        for (auto& [re, one] : asked)
            if (!one.sent) send(re, one);
    }

    // It ended: its requests refused, the end counted, and what follows the machine's to say.
    void end(std::string reason) {
        why = std::move(reason);
        program.reset();
        ++ends;
        window.push_back(Clock::now());
        while (Clock::now() - window.front() > limits.within) window.pop_front();
        const Life& states = life();
        run.advance(chart::flicks(now()));
        const std::array writes{chart::Write{states.first, window.size() == 1 ? 1.0 : 0.0}, chart::Write{states.left, static_cast<double>(limits.exits) - static_cast<double>(window.size())}};
        run.apply(writes, states.ended);
        // What it was asked and had not answered; what waited for it to start waits on.
        for (auto one = asked.begin(); one != asked.end();) {
            if (!one->second.sent) {
                ++one;
                continue;
            }
            const Asked gone = std::move(one->second);
            one = asked.erase(one);
            refuse(gone, std::format("`{}` ended while it did `{}`: {}{}", launch.name, gone.operation, why,
                                     state() == ServiceState::given_up ? std::string() : std::string("; it is started again, send the request again")));
        }
    }
    void refuse(const Asked& one, const std::string& text) const {
        using meng::agent::json_text;
        const bool gone = state() == ServiceState::given_up || state() == ServiceState::stopped;
        const std::string next = gone ? std::format(R"([{{"why":"start it again","request":{{"op":"workbench.plugin.enable","name":{}}}}}])", json_text(launch.name))
                                      : std::format(R"([{{"why":"what it is and how it last ended","request":{{"op":"workbench.plugin.describe","name":{}}}}}])", json_text(launch.name));
        one.reply(std::format(R"({{"kind":"error","code":{},"text":{},"next":{}}})", json_text(openas::error_code::failed), json_text(text), next));
        one.reply(std::format(R"({{"kind":"result","exitCode":{}}})", openas::exit_code::failed));
    }
    void refuse_all() {
        for (const auto& [re, one] : std::exchange(asked, {}))
            refuse(one, state() == ServiceState::given_up ? std::format("`{}` ended {} times within {} s and is not started again by itself; last: {}", launch.name, window.size(), limits.within.count() / 1000, why)
                                                           : std::format("`{}` is stopped", launch.name));
    }

    void record(std::string line) {
        if (line.ends_with('\r')) line.pop_back();
        auto read = mlibs::json::Document::parse(line, "record");
        const auto root = read ? read->root() : mlibs::json::Node{};
        const auto re = read && root.is_object() ? root["re"].integer() : std::optional<std::int64_t>();
        if (!re) {  // no record: something it printed
            if (!line.empty()) mlibs::log::log(mlibs::log::Level::info, category(), std::format("printed: {}", line), std::source_location::current());
            return;
        }
        const auto number_of = static_cast<std::uint64_t>(*re);
        const bool result = root["kind"].text() == "result";
        if (number_of == hello) {
            if (result) run.advance(chart::flicks(now())), run.send(life().met), enter();
            return;
        }
        const auto found = asked.find(number_of);
        if (found == asked.end()) return;
        const meng::agent::Reply reply = found->second.reply;
        if (result) asked.erase(found);
        reply(line);
    }
    void read() {
        // The records that are there; each whole line one.
        while (program) {
            auto some = program->read_output_for(std::chrono::milliseconds(0));
            if (!some || !*some || (*some)->empty()) break;
            out += **some;
            for (std::size_t line = out.find('\n'); line != std::string::npos && program; line = out.find('\n')) {
                std::string whole = out.substr(0, line);
                out.erase(0, line + 1);
                record(std::move(whole));
            }
        }
        while (program) {
            auto some = program->read_error_for(std::chrono::milliseconds(0));
            if (!some || !*some || (*some)->empty()) break;
            err += **some;
            for (std::size_t line = err.find('\n'); line != std::string::npos; line = err.find('\n')) {
                std::string whole = err.substr(0, line);
                err.erase(0, line + 1);
                if (whole.find_first_not_of(" \t\r") == std::string::npos) continue;
                last_error = whole;
                mlibs::log::log(mlibs::log::Level::info, category(), whole, std::source_location::current());
            }
        }
    }
    void look() {
        if (!program) return;
        read();
        if (!program) return;
        const auto now_at = Clock::now();
        if (const auto status = program->try_wait(); status && *status) {
            read();  // what it wrote before it ended
            const process::exit_status how = **status;
            std::string reason = !cause.empty()                                              ? cause
                                 : how.limit == process::limit_kind::memory ? std::format("it went past the memory it may use ({})", size_text(limits.memory_bytes))
                                 : how.limit == process::limit_kind::processor ? std::format("it went past the processor time it may use ({} ms)", limits.processor.count())
                                 : how.by_environment                       ? std::format("the system ended it (condition {})", how.code)
                                                                            : std::format("it ended with {}", how.code);
            if (!last_error.empty()) reason += std::format(": {}", last_error);
            return end(std::move(reason));
        }
        if (!cause.empty()) return;  // told to end: its status comes
        if (state() == ServiceState::starting && now_at - started > limits.start) cause = std::format("it answered nothing within {} ms of its start", limits.start.count());
        for (const auto& [re, one] : asked)
            if (one.sent && now_at - *one.sent > limits.answer) {
                cause = std::format("it did not answer `{}` within {} s", one.operation, limits.answer.count() / 1000);
                break;
            }
        if (!cause.empty()) program->kill();
    }
};

Service::Service(ServiceLaunch launch, ServiceLimits limits, Told told) : impl_(std::make_unique<Impl>()) {
    impl_->launch = std::move(launch);
    impl_->limits = limits;
    impl_->told = std::move(told);
}
Service::~Service() {
    impl_->told = {};
    stop();
}

void Service::start() {
    Impl& impl = *impl_;
    const Life& states = life();
    impl.run.advance(chart::flicks(impl.now()));
    if (impl.state() == ServiceState::given_up) {
        impl.window.clear(), impl.ends = 0;
        impl.run.send(states.again);
    } else {
        impl.run.set(states.run, 1);
    }
    impl.enter();
}
void Service::stop() {
    Impl& impl = *impl_;
    impl.run.advance(chart::flicks(impl.now()));
    impl.run.set(life().run, 0);
    impl.enter();
    if (!impl.program) return;
    // Its input ended is how it is asked to end; what does not, is ended.
    impl.program->close_input();
    if (const auto ended = impl.program->wait_for(std::chrono::milliseconds(200)); !ended || !*ended) impl.program->kill();
    impl.program.reset();
}
ServiceState Service::state() const noexcept { return impl_->state(); }
const std::string& Service::why() const noexcept { return impl_->why; }
std::size_t Service::ends() const noexcept { return impl_->ends; }
std::uint64_t Service::process() const noexcept { return impl_->program ? impl_->program->id() : 0; }
std::size_t Service::asked() const noexcept { return impl_->asked.size(); }

void Service::request(std::string_view line, const meng::agent::Reply& reply) {
    Impl& impl = *impl_;
    const auto read = mlibs::json::Document::parse(line, "request");
    Impl::Asked one{.line = std::string(line), .operation = read && read->root().is_object() ? read->root()["op"].text().value_or("") : std::string(), .reply = reply, .sent = {}};
    if (one.operation.empty()) return impl.refuse(one, "a request is a JSON object with its `op`");
    if (impl.state() == ServiceState::given_up || impl.state() == ServiceState::stopped)
        return impl.refuse(one, impl.why.empty() ? std::format("`{}` is stopped", impl.launch.name) : std::format("`{}` does not run: {}", impl.launch.name, impl.why));
    const std::uint64_t re = ++impl.number;
    Impl::Asked& kept = impl.asked.emplace(re, std::move(one)).first->second;
    if (impl.state() == ServiceState::ready) impl.send(re, kept);
}

void Service::poll() {
    Impl& impl = *impl_;
    impl.look();
    impl.run.advance(chart::flicks(impl.now()));
    impl.enter();
}

}  // namespace mstudio
