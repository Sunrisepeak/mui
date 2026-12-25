// The plugin host's cost (the design 2026-12-20 §13.7, the plan's S7): a script plugin's operation asked through a
// kernel session — decided, timed into the plugin's usage, run in its QuickJS context and answered — each call
// measured by itself. Its budget is the bound on the case; the memory its runtime holds is reported beside it.
import std;
import mcpplibs.os;
import mcpplibs.mtest;
import mcpplibs.mtest.bench;
import meng.agent;
import mstudio;

using namespace mcpplibs::mtest;

namespace {
const std::filesystem::path plugins = std::filesystem::path(__FILE__).parent_path() / "data" / "plugins";
}  // namespace

static Bench plugin_call{"studio/plugin-call",
             skip_if{mcpplibs::os::env::get("OMUI_BENCH").value_or("").empty(), "a time is of a release build on a machine nothing else uses: OMUI_BENCH=1"},
             at_most{"call.p95", 0.002}, [] {
    mstudio::PluginHost host;
    (void)host.discover(plugins);
    expect(fatal(host.enable("notes").has_value()));
    (void)host.asked("notes.add");
    expect(fatal(!host.subjects().empty()));
    meng::agent::SubjectSession session(host.subjects());
    bool done = true;
    bench::each("call", [&](bench::lap&) {
        session.request(R"({"op":"notes.add","at":"sky/sun","text":"warmer"})", [&](std::string_view record) {
            if (record.contains(R"("kind":"result")")) done = done && record.contains(R"("exitCode":0)");
        });
    });
    expect(done) << "every call ended done";
    const mstudio::PluginUsage& usage = host.find("notes")->usage;
    metric("memory", static_cast<double>(usage.memory), "By");
    metric("calls", static_cast<double>(usage.calls), "1");
}};
