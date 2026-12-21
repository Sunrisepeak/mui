// hanim's side of js/rive-switch.mjs: Rive's light switch (its runtime's own example, tests/unit_tests/assets/
// light_switch.riv: a boolean `On`, the states `Off` and `On` each holding the light at one place, 200 ms
// crossfades between them) as a hanim machine, 1000 of them. Every switch is turned over every 30th frame after the
// first (switch i at the frames where frame + i is a multiple of 30), each machine advanced a 60 Hz frame and the light's place read
// (the sources' places weighed). 300 frames to warm up, 3000 measured; the same report as Rive's side, with the
// places' digest (the same on every platform), whether a second run gives it again, whether seeking a machine to
// an earlier frame gives that frame's place, and the first switch's course for the side by side (`--course N`).
import std;
import mcpplibs.cmdline;
import hanim.core;
import hanim.machine;
import mlibs.hash;

namespace machine = hanim::machine;

namespace {

// The light's place in each state (Rive's `Off` and `On` key the light's x to these).
constexpr std::array<double, 2> places{100.0, 300.0};

constexpr std::string_view light_switch = R"({"$format": "machine@1", "machine": {
  "doc": "Rive's light switch: On turns it on, its absence off, each a 200 ms crossfade",
  "sources": ["off", "on"],
  "inputs": [{"name": "On", "type": "boolean", "initial": true}],
  "states": [{"name": "off", "play": {"source": "off"}}, {"name": "on", "play": {"source": "on"}}],
  "initial": "on",
  "transitions": [
    {"from": "off", "to": "on", "when": {"input": "On", "is": true}, "fade": 0.2, "ease": "linear"},
    {"from": "on", "to": "off", "when": {"not": {"input": "On", "is": true}}, "fade": 0.2, "ease": "linear"}
  ]
}})";

double place_of(const machine::Machine& one) {
    double out = 0;
    for (const machine::Source& source : one.sources()) out += source.weight * places[source.source];
    return out;
}

struct Run {
    std::vector<double> times;   // milliseconds a measured frame
    mlibs::hash::Fnv1a digest;  // over the places' bits: the same places give the same number on every platform
    double checksum = 0;
    std::vector<double> course;  // the first switch's place each frame
    std::vector<machine::Machine> switches;
};

std::expected<Run, std::string> play(const machine::File& file, std::size_t count, int warm_up, int measured, int course) {
    const auto on = file.description->chart.input("On");
    if (!on) return std::unexpected(std::string("the switch has no input `On`"));
    Run out;
    out.switches.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        auto made = machine::Machine::start(file.description);
        if (!made) return std::unexpected(made.error().text());
        out.switches.push_back(std::move(*made));
    }
    std::vector<bool> lit(count, true);
    out.times.reserve(static_cast<std::size_t>(measured));
    out.course.reserve(static_cast<std::size_t>(std::max(course, 0)));
    for (int frame = 0; frame < warm_up + measured; ++frame) {
        const auto start = std::chrono::steady_clock::now();
        for (std::size_t index = 0; index < count; ++index) {
            machine::Machine& one = out.switches[index];
            if (frame > 0 && (static_cast<std::size_t>(frame) + index) % 30 == 0) {
                lit[index] = !lit[index];
                if (!one.set(*on, lit[index] ? 1.0 : 0.0)) return std::unexpected(std::string("a switch refused its input"));
            }
            one.advance(hanim::seconds(1.0 / 60));
            const double place = place_of(one);
            out.checksum += place;
            out.digest.f64(place);
        }
        const auto spent = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (frame >= warm_up) out.times.push_back(spent);
        if (frame < course) out.course.push_back(place_of(out.switches.front()));
    }
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    const auto line = mcpplibs::cmdline::App("omui-bench-machine")
        .description("hanim's side of the Rive comparison: 1000 light switches, each a state machine, a frame at a time")
        .option(mcpplibs::cmdline::Option("json").help("the report as JSON"))
        .option(mcpplibs::cmdline::Option("course").takes_value().value_name("N").help("the first switch's place over the first N frames"))
        .option(mcpplibs::cmdline::Option("wasm").takes_value().value_name("FILE").help("this program's WebAssembly, whose size is reported"));
    auto parsed = line.parse(argc, argv);
    if (!parsed) return parsed.error().is_error() ? 2 : 0;
    const bool json = parsed->is_flag_set("json");
    const int course = parsed->value("course") ? std::stoi(std::string(*parsed->value("course"))) : 0;
    auto file = machine::read(light_switch, "light_switch.machine.xdef.json");
    if (!file) {
        std::println(std::cerr, "{}", file.error().text());
        return 1;
    }
    constexpr std::size_t count = 1000;
    constexpr int warm_up = 300, measured = 3000;
    auto first = play(*file, count, warm_up, measured, course);
    if (!first) {
        std::println(std::cerr, "{}", first.error());
        return 1;
    }
    // Determinism: a second run's places, bit for bit; a machine sought back to an earlier frame gives that frame.
    const auto again = play(*file, count, 0, warm_up + measured, 0);
    const bool repeated = again && again->digest.value() == first->digest.value();
    bool sought = true;
    {
        auto replay = play(*file, 1, 0, 90, 90);  // the first switch alone, its course kept
        if (!replay) return 1;
        machine::Machine& one = replay->switches.front();
        for (const int frame : {12, 47, 31, 3, 75}) {
            if (!one.seek(hanim::seconds((frame + 1) / 60.0))) sought = false;
            else sought = sought && place_of(one) == replay->course[static_cast<std::size_t>(frame)];
        }
    }
    std::vector<double> times = first->times;
    double mean = 0;
    for (const double time : times) mean += time;
    mean /= static_cast<double>(times.size());
    std::ranges::sort(times);
    const auto at = [&](double fraction) { return times[static_cast<std::size_t>(fraction * static_cast<double>(times.size() - 1))]; };
    std::uintmax_t bytes = 0;
    if (const auto wasm = parsed->value("wasm")) {
        std::error_code error;
        bytes = std::filesystem::file_size(std::string(*wasm), error);
    }
    if (json) {
        std::string shown;
        for (const double place : first->course) shown += std::format("{}{:.6f}", shown.empty() ? "" : ",", place);
        std::println(R"({{"benchmark":"machine/switch-1000","engine":"hanim machine","frames":{},"mean_ms":{:.4f},"p50_ms":{:.4f},"p95_ms":{:.4f},"max_ms":{:.4f},"checksum":{:.3f},"digest":"{:016x}","repeated":{},"sought":{},"runtime_bytes":{},"course":[{}]}})",
                     measured, mean, at(0.5), at(0.95), times.back(), first->checksum, first->digest.value(), repeated, sought, bytes, shown);
    } else
        std::println("hanim switch-1000: {} frames, mean {:.4f} ms, p50 {:.4f} ms, p95 {:.4f} ms, max {:.4f} ms; digest {:016x}, repeated {}, sought {}", measured, mean,
                     at(0.5), at(0.95), times.back(), first->digest.value(), repeated, sought);
    return repeated && sought ? 0 : 1;
}
