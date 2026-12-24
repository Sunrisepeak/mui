// An agent's input on a window at rest is carried through by its own request: the host keeps frames going while it is
// owed, then sleeps again. Counted in frames, not in time (a loaded machine only takes longer).
import std;
import omui.host.sdl3;
import mlibs.testing;
import mcpplibs.mtest;

using namespace omui;
using namespace mlibs::testing;
using namespace mcpplibs::mtest;

namespace {

struct Asked {
    std::vector<Value> reply;
    int                turns = 0;  // the loop's, while the request was out
};

// The request put on a connection of its own while the loop sleeps wherever it may. An answer the loop never gives
// ends at the client's patience, and the wake then ends the test instead of hanging it.
Asked ask(Desktop& host, const std::filesystem::path& directory, std::string_view name, std::string_view request) {
    Asked out;
    std::atomic<bool> done{false};
    std::jthread client_thread([&] {
        if (auto client = agent::Client::connect(name, directory)) out.reply = client->call(parse_json(request).value(), std::chrono::seconds(10));
        done = true;
        host.wake();  // the loop may be asleep again, its answer sent: it looks up to see it is done
    });
    while (!done) {
        (void)host.step(true);
        ++out.turns;
    }
    return out;
}

std::unique_ptr<Desktop> resting(const std::filesystem::path& directory, std::string name) {
    DesktopOptions options;
    options.app = name;
    options.size = {240, 160};
    options.agent_directory = directory;
    options.video_driver = "offscreen";
    options.render_driver = "software";
    options.vsync = false;
    options.accessibility = false;
    options.renderer = DesktopOptions::Renderer::cpu;
    agent::install();
    auto host = std::make_unique<Desktop>(options);
    const auto opened = host->open();
    expect(opened.has_value()) << (opened ? "" : opened.error().text());
    if (!opened) return nullptr;
    auto access = std::make_shared<AgentAccess>();
    access->set_policy({.mode = AgentMode::development});
    host->runtime().set_agent_access(access);
    host->mount("main", column({}, {box({.id = "ok", .width = 100, .height = 30, .label = "OK"})}));
    for (int i = 0; i < 3; ++i) (void)host->step(false);
    return host;
}

std::int64_t frames_of(const std::vector<Value>& reply) {
    for (const Value& record : reply)
        if (const Value* data = record.get("data"); data && data->get("frames")) return data->get("frames")->as_int();
    return -1;
}

std::string told(const std::vector<Value>& reply) {
    std::string out;
    for (const Value& record : reply) out += record.json() + "\n";
    return out;
}

constexpr std::string_view input = R"({"op":"input","actor":"agent:desktop","events":[{"type":"move","x":2,"y":2},{"type":"wait","frames":10}]})";

}  // namespace

static UTest cases{"host.sdl3.agent_input", [] {
    "input of several frames is answered by a window at rest, which then sleeps"_test = [] {
        const auto directory = scratch_dir("sdl-agent-input");
        auto host = resting(directory, "resting-desktop");
        if (!host) return;
        const Asked asked = ask(*host, directory, "resting-desktop", input);
        expect(frames_of(asked.reply) == 11) << told(asked.reply);
        expect(asked.turns >= 11 && asked.turns <= 40) << asked.turns;
        // At rest again: the next turn waits for the next thing to do, a second from now.
        (void)host->step(false);
        (void)host->runtime().after(seconds(1), [] {});
        const auto start = std::chrono::steady_clock::now();
        (void)host->step(true);
        expect(std::chrono::steady_clock::now() - start > std::chrono::milliseconds(800)) << "the loop slept";
    };

    "a minimized window answers it too"_test = [] {
        const auto directory = scratch_dir("sdl-agent-input-hidden");
        auto host = resting(directory, "hidden-desktop");
        if (!host) return;
        host->main().interface_window().set_state(WindowState::minimized);
        for (int i = 0; i < 3; ++i) (void)host->step(false);
        const Asked asked = ask(*host, directory, "hidden-desktop", input);
        expect(frames_of(asked.reply) == 11) << told(asked.reply);
        expect(asked.turns <= 40) << asked.turns;
    };

    "a wait for what never comes is answered when its time is up, the loop asleep meanwhile"_test = [] {
        const auto directory = scratch_dir("sdl-agent-wait");
        auto host = resting(directory, "waited-desktop");
        if (!host) return;
        const auto start = std::chrono::steady_clock::now();
        const Asked asked = ask(*host, directory, "waited-desktop", R"({"op":"wait","q":{"id":"main/nothing"},"timeout":1.5})");
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        std::println("  answered {:.3f} s after asking (timeout 1.5 s), in {} turns of the loop", took, asked.turns);
        expect(told(asked.reply).contains("did not hold in time")) << told(asked.reply);
        expect(took >= 1.5 && took < 4.0) << took;
        expect(asked.turns <= 6) << asked.turns;  // the request's, its time's, the end's: none in between
    };

    "a wait a second connection's input brings about is answered at once"_test = [] {
        const auto directory = scratch_dir("sdl-agent-brought");
        auto host = resting(directory, "brought-desktop");
        if (!host) return;
        Signal<std::string> state{"Waiting"};
        host->mount("main", column({}, {box({.id = "ok", .width = 100, .height = 30, .label = "OK",
                                             .on = {{"press", [state](const Value&) mutable { state.set("Done"); }}}}),
                                        text({.id = "state", .text = state})}));
        for (int i = 0; i < 3; ++i) (void)host->step(false);
        std::vector<Value> waited;
        std::atomic<int> done{0};
        std::chrono::steady_clock::time_point pressed{}, answered{};
        std::jthread waiting([&] {
            if (auto client = agent::Client::connect("brought-desktop", directory))
                waited = client->call(parse_json(R"({"op":"wait","q":{"name":"Done"},"timeout":20})").value(), std::chrono::seconds(30));
            answered = std::chrono::steady_clock::now();
            ++done;
            host->wake();
        });
        std::jthread pressing([&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(300));  // the wait is watched by now
            auto client = agent::Client::connect("brought-desktop", directory);
            pressed = std::chrono::steady_clock::now();
            if (client) (void)client->call(parse_json(R"({"op":"input","actor":"agent:desktop","events":[{"type":"click","node":"main/ok"}]})").value(),
                                           std::chrono::seconds(10));
            ++done;
            host->wake();
        });
        int turns = 0;
        while (done < 2) (void)host->step(true), ++turns;
        const double took = std::chrono::duration<double>(answered - pressed).count();
        std::println("  answered {:.3f} s after the press, in {} turns of the loop", took, turns);
        expect(told(waited).contains("\"satisfied\":true")) << told(waited);
        expect(took < 5.0) << took;  // at once: far from its 20 s
        expect(turns <= 16) << turns;
    };
}};
