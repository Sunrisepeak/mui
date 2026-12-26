// The title a window has for the desktop, on an X server of the test's own (OMUI_TEST_X_DISPLAY=:N, the one $DISPLAY names):
// said by the host itself, so a program whose X library has no data for its locale is listed by its name too.
import std;
import mlibs.text.harfbuzz;
import mcpplibs.os;
import omui.host.sdl3;
import omui.devtools.x11;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace os = mcpplibs::os;
namespace x11 = omui::devtools::x11;

static UTest cases{"devtools.window_title", [] {
    "a window is listed by its title, in any script (OMUI_TEST_X_DISPLAY)"_test = [] {
        const auto server = os::env::get("OMUI_TEST_X_DISPLAY");
        if (!server || !server->starts_with(':') || os::env::get("DISPLAY") != server) skip("no X server of the test's own (OMUI_TEST_X_DISPLAY and DISPLAY=:N)");
        mlibs::text::FontCollection fonts{mlibs::text::harfbuzz::shaper()};
        (void)fonts.add_defaults();
        omui::agent::install();
        omui::DesktopOptions options;
        options.title = "a title — 标题";
        options.size = {320, 200};
        options.video_driver = "x11";
        options.render_driver = "software";
        options.fonts = &fonts;
        options.app = "window-title";
        options.agent = false;
        options.accessibility = false;
        omui::Desktop desktop(options);
        auto opened = desktop.open();
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error().text());
        (void)desktop.step(false);
        int number = 0;
        std::from_chars(server->data() + 1, server->data() + server->size(), number);
        auto display = x11::Display::open(number);
        expect(fatal(display.has_value())) << (display ? "" : display.error());
        const auto self = os::process::self();
        expect(fatal(self.has_value()));
        const auto windows = display->windows_of(self->id);
        expect(fatal(windows.has_value() && windows->size() == 1u));
        const auto title = display->title_of(windows->front());
        expect(fatal(title.has_value())) << (title ? "" : title.error());
        expect(eq(*title, options.title));
    };
}};
