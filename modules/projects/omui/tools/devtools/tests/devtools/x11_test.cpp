// omui.devtools.x11 on an X server of the test's own (OMUI_TEST_X_DISPLAY=:N): the monitor's count of refreshes, none
// lost by a client that reads late.
import std;
import mcpplibs.os;
import mcpplibs.mtest;
import omui.devtools.x11;

using namespace mcpplibs::mtest;
namespace x11 = omui::devtools::x11;

static UTest cases{"devtools.x11", [] {
    "every refresh is told once, in order, to a client that reads half a second late too (OMUI_TEST_X_DISPLAY)"_test = [] {
        const auto server = mcpplibs::os::env::get("OMUI_TEST_X_DISPLAY");
        if (!server || !server->starts_with(':')) skip("no X server of the test's own (OMUI_TEST_X_DISPLAY=:N)");
        int number = 0;
        std::from_chars(server->data() + 1, server->data() + server->size(), number);
        auto display = x11::Display::open(number);
        expect(fatal(display.has_value())) << (display ? "" : display.error());
        const auto told = display->refreshes(display->root());
        expect(fatal(told.has_value())) << (told ? "" : told.error());
        std::uint64_t last = 0;
        for (int each = 0; each < 200; ++each) {
            if (each == 20) std::this_thread::sleep_for(std::chrono::milliseconds{500});
            const auto event = display->next(std::chrono::seconds{2});
            expect(fatal(event.has_value() && event->has_value())) << "a refresh within two seconds";
            expect(fatal((*event)->kind == x11::Event::Kind::refreshed));
            if (last != 0) expect(fatal(eq((*event)->refresh, last + 1)));
            last = (*event)->refresh;
        }
    };
}};
