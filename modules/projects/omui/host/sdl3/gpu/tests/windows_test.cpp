// Several windows on devices (OM1): each window has a device of its own and draws on it; on a real display
// (OMUI_REAL_WINDOW_AT=x,y, with OMUI_GPU_VIDEO_DRIVER the system's) two and three windows that all animate are paced
// together: each window presents at the display's rate whatever the others do, and its frame interval's p99 stays within a
// refresh and a half (no refresh missed in 99 of 100). On the machine's GPU (lavapipe in CI; required
// with OMUI_REQUIRE_GPU=1), the real display's cases only when asked.
import std;
import mlibs.text.harfbuzz;
import mcpplibs.os;
import omui.host.sdl3;
import omui.host.sdl3.gpu;  // the GPU path, installed as an application's SDK installs it
import mlibs.testing;
import mlibs.trace;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

DesktopOptions options(std::string app) {
    agent::install();
    host::sdl3::gpu::install();
    DesktopOptions o;
    o.title = "openmui windows";
    o.size = {640, 480};
    o.video_driver = "offscreen";
    o.render_driver = "software";
    o.vsync = false;
    o.fonts = &fonts();
    o.app = std::move(app);
    o.agent = false;
    o.accessibility = false;
    o.renderer = DesktopOptions::Renderer::gpu;
    o.follow_system = false;
    o.device_when = DesktopOptions::DeviceWhen::first_frame;
    if (auto lib = mcpplibs::os::env::get("OMUI_VULKAN_LIBRARY")) o.vulkan_library = *lib;
    if (auto video = mcpplibs::os::env::get("OMUI_GPU_VIDEO_DRIVER")) o.video_driver = *video;
    return o;
}

View swatch(Signal<std::string> colour) {
    return column({.padding = 20}, {box({.id = "swatch", .width = 200, .height = 200,
                                         .background = Prop<Fill>(Source{std::nullopt, [colour] { return Value(colour.get()); }, {}})})});
}

struct Pace {
    std::size_t frames = 0;
    double      p50 = 0, p99 = 0, max = 0, fps = 0;  // milliseconds between a window's presented frames
};

// Steps the host for `seconds` with every window changing every turn, and says each window's frame intervals.
std::vector<Pace> pace(Desktop& d, std::vector<DesktopWindow*> windows, std::vector<Signal<std::string>> colours, double seconds, double warm = 0.5) {
    std::vector<std::size_t> shown(windows.size());
    std::vector<std::chrono::steady_clock::time_point> last(windows.size());
    std::vector<std::vector<double>> intervals(windows.size());
    std::vector<std::size_t> counted(windows.size());
    const auto begun = std::chrono::steady_clock::now();
    bool flip = false;
    while (std::chrono::duration<double>(std::chrono::steady_clock::now() - begun).count() < seconds + warm) {
        flip = !flip;
        for (auto& colour : colours) colour.set(flip ? "#2563eb" : "#e11d48");
        if (!d.step(true)) break;
        const auto now = std::chrono::steady_clock::now();
        const bool measuring = std::chrono::duration<double>(now - begun).count() > warm;
        for (std::size_t i = 0; i < windows.size(); ++i) {
            if (windows[i]->frames_shown() == shown[i]) continue;
            if (measuring && last[i].time_since_epoch().count() != 0 && shown[i] > 0)
                intervals[i].push_back(std::chrono::duration<double, std::milli>(now - last[i]).count());
            shown[i] = windows[i]->frames_shown();
            last[i] = now;
        }
    }
    std::vector<Pace> out;
    for (auto& ms : intervals) {
        Pace p;
        p.frames = ms.size();
        if (!ms.empty()) {
            std::ranges::sort(ms);
            p.p50 = ms[ms.size() / 2];
            p.p99 = ms[std::min(ms.size() - 1, ms.size() * 99 / 100)];
            p.max = ms.back();
            p.fps = 1000.0 * static_cast<double>(ms.size()) / std::accumulate(ms.begin(), ms.end(), 0.0);
        }
        out.push_back(p);
    }
    return out;
}

}  // namespace

static UTest cases{"host.sdl3.gpu.windows", [] {

    "each window has a device of its own and draws on it"_test = [] {
        Desktop d(options("gpu-windows"));
        auto opened = d.open();
        if (!opened) {
            if (mcpplibs::os::env::get("OMUI_REQUIRE_GPU") == "1") expect(false) << opened.error().text();
            else std::println("  no GPU for the window here ({})", opened.error());
            return;
        }
        Signal<std::string> first{"#2563eb"}, other{"#e11d48"};
        d.mount("main", swatch(first));
        WindowOptions w;
        w.name = "other";
        w.size = {320, 240};
        auto made = d.open_window(w);
        expect(made.has_value()) << (made ? "" : made.error().text());
        if (!made) return;
        (*made)->mount("main", swatch(other));
        for (int i = 0; i < 6; ++i) (void)d.step(false);
        expect(d.main().gpu() && (*made)->gpu()) << "both drawn by the GPU, each on its device";
        const auto a = d.main().window_pixels();
        const auto b = (*made)->window_pixels();
        expect(a.has_value() && b.has_value());
        if (!a || !b) return;
        const auto at = [](const mrender::raster::Surface& s, float scale) { return s.at(static_cast<int>(30 * scale), static_cast<int>(30 * scale)); };
        const auto blue = at(*a, d.main().scale());
        const auto red = at(*b, (*made)->scale());
        expect(blue.b > 200 && blue.r < 80) << std::format("the first's swatch {} {} {}", blue.r, blue.g, blue.b);
        expect(red.r > 200 && red.b < 120) << std::format("the second's swatch {} {} {}", red.r, red.g, red.b);
    };

    // On a person's display, when asked (OMUI_REAL_WINDOW_AT=x,y: where on the screen the first window opens, in X11's
    // pixels; screen 2, HDMI-0 at 120 Hz: 0,1185 here).
    "on a real display (OMUI_REAL_WINDOW_AT): one, two and three windows that all animate hold the display's rate"_test = [] {
        namespace os = mcpplibs::os;
        const auto at = os::env::get("OMUI_REAL_WINDOW_AT");
        if (!at || at->empty()) skip("no real display asked for (OMUI_REAL_WINDOW_AT=x,y)");
        std::array<int, 2> place{};
        const auto comma = at->find(',');
        if (comma == std::string::npos || std::from_chars(at->data(), at->data() + comma, place[0]).ec != std::errc{} ||
            std::from_chars(at->data() + comma + 1, at->data() + at->size(), place[1]).ec != std::errc{})
            skip(std::format("OMUI_REAL_WINDOW_AT is x,y, not {}", *at));
        if (os::env::get("OMUI_PACE_LOG")) mlibs::log::set_log_level(mlibs::log::Level::debug);  // why a window's device did not take over, if it did not
        const double seconds = [] {
            const auto text = os::env::get("OMUI_PACE_SECONDS");
            return text ? std::stod(*text) : 3.0;
        }();
        const double hz = [] {
            const auto text = os::env::get("OMUI_PACE_HZ");  // the display's refresh (screen 2 is 120 Hz)
            return text ? std::stod(*text) : 120.0;
        }();
        for (const int count : {1, 2, 3}) {
            DesktopOptions o = options(std::format("gpu-windows-real-{}", count));
            o.video_driver = os::env::get("OMUI_GPU_VIDEO_DRIVER").value_or("");
            o.render_driver.clear();
            o.renderer = os::env::get("OMUI_PACE_RENDERER") == "gpu" ? DesktopOptions::Renderer::gpu : DesktopOptions::Renderer::automatic;  // the machine's GPU, not a software device
            o.vsync = true;
            o.position = place;
            o.title = "openmui windows (real display)";
            Desktop d(o);
            auto opened = d.open();
            expect(fatal(opened.has_value())) << (opened ? "" : opened.error().text());
            std::vector<Signal<std::string>> colours{Signal<std::string>{"#2563eb"}};
            d.mount("main", swatch(colours[0]));
            std::vector<DesktopWindow*> windows{&d.main()};
            for (int i = 1; i < count; ++i) {
                WindowOptions w;
                w.name = std::format("w{}", i);
                w.size = {640, 480};
                w.position = std::array<int, 2>{place[0] + 700 * i, place[1]};
                auto made = d.open_window(w);
                expect(fatal(made.has_value())) << (made ? "" : made.error().text());
                colours.push_back(Signal<std::string>{"#2563eb"});
                (*made)->mount("main", swatch(colours.back()));
                windows.push_back(*made);
            }
            std::vector<FrameDemandLease> asked;
            for (DesktopWindow* window : windows) asked.push_back(window->runtime().demand_frames({.min_hz = 120, .max_hz = 120, .preferred_hz = 120, .reason = "pace"}));
            // The devices made and taken over (a second after each is ready where something keeps moving), the first frames shown.
            const auto warming = std::chrono::steady_clock::now();
            while (std::chrono::steady_clock::now() - warming < std::chrono::seconds(12) &&
                   !std::ranges::all_of(windows, [](DesktopWindow* window) { return window->gpu(); })) {
                for (auto& colour : colours) colour.set(colour.peek() == "#2563eb" ? "#e11d48" : "#2563eb");
                (void)d.step(true);
            }
            for (DesktopWindow* window : windows)
                if (!window->gpu()) std::println("  window {} is still drawn by the CPU after {:.1f} s", window->id(), std::chrono::duration<double>(std::chrono::steady_clock::now() - warming).count());
            const auto paces = pace(d, windows, colours, seconds);
            std::string line;
            for (std::size_t i = 0; i < paces.size(); ++i) {
                const Pace& p = paces[i];
                line += std::format("{}[{} frames, {:.1f} fps: p50 {:.2f} p99 {:.2f} max {:.2f} ms]", i ? " " : "", p.frames, p.fps, p.p50, p.p99, p.max);
                // What a display that shows 120 frames a second can be held to: every window delivers its rate (D-187's 120)
                // and 99 frames in 100 come at the next refresh or the one after at the latest — an interval cannot be
                // below the refresh's own 8.33 ms, so the p99 of the *interval* is held to one refresh and a half, and a
                // frame's own cost to the 8.3 ms of D-187 stays the benchmarks' (tests/bench).
                expect(p.fps >= 0.99 * hz) << std::format("{} windows: window {} presents {:.1f} frames a second on a {:.0f} Hz display", count, i, p.fps, hz);
                expect(p.p99 <= 1.5 * 1000.0 / hz) << std::format("{} windows: window {}'s frame interval p99 {:.2f} ms (at most {:.2f}, a refresh and a half)", count, i, p.p99, 1.5 * 1000.0 / hz);
            }
            std::println("  {} window{} on the real display, {} drawn by the GPU: {}", count, count == 1 ? "" : "s", d.main().gpu() ? "all" : "not", line);
        }
    };

}};
