// AppSpec::teardown: what an application's setup made that holds on to the
// runtime (a player and its timers) lets go before the runtime goes — the
// runtime still there when it does — however the run ends.
import std;
import omui;
import mcpplibs.mtest;

using namespace omui;
using namespace mcpplibs::mtest;

static UTest cases{"sdk.teardown", [] {
    "a headless run calls teardown with its runtime still there"_test = [] {
        RunOptions options;
        options.headless = true;
        options.frames = 1;
        options.level = 0;
        AppSpec app;
        std::uint64_t timer = 0;
        bool torn = false;
        app.setup = [&](Runtime& rt) { timer = rt.after(seconds(10), [] {}); };
        app.teardown = [&](Runtime& rt) {
            rt.cancel(timer);  // the runtime's own call: it is still there
            torn = true;
        };
        expect(eq(run(std::move(app), options), 0));
        expect(torn);
    };

    "what the application opens is read before its setup and its view; where it is not there, the run ends with 1 and nothing is torn down"_test = [] {
        RunOptions options;
        options.headless = true;
        options.frames = 1;
        options.level = 0;
        std::vector<std::string> order;
        const auto app = [&](bool there) {
            AppSpec spec;
            spec.opens = [&order, there]() -> std::expected<void, std::string> {
                order.push_back("opens");
                if (!there) return std::unexpected(std::string("no such project"));
                return {};
            };
            spec.setup = [&](Runtime&) { order.push_back("setup"); };
            spec.view = [&] {
                order.push_back("view");
                return text({.text = "there"});
            };
            spec.teardown = [&](Runtime&) { order.push_back("teardown"); };
            return spec;
        };
        expect(eq(run(app(true), options), 0));
        expect(order == std::vector<std::string>{"opens", "setup", "view", "teardown"});
        order.clear();
        expect(eq(run(app(false), options), 1));
        expect(order == std::vector<std::string>{"opens"});
    };
}};
