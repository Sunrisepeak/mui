// omui.host.sdl3.gpu — the first frame: from the host made to its first frame shown, by the CPU, by the window the
// machine chooses and by the GPU insisted on; said, and held (RC3.6). What is held is time, so the case holds the machine
// (`resource{"machine"}`): no other test runs beside it. Beside the package's other programs, each drawing on a software
// device with every core, it timed theirs (N15 on Windows: every part of the start twice as long as alone).
import std;
import mlibs.text.harfbuzz;
import mcpplibs.os;
import omui.host.sdl3;
import omui.ui.base;  // a button in the first frame
import omui.host.sdl3.gpu;  // the GPU path, installed as an application's SDK installs it
import mlibs.trace;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace omui;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection collection = [] {
        mlibs::text::FontCollection made{mlibs::text::harfbuzz::shaper()};
        (void)made.add_defaults();
        return made;
    }();
    return collection;
}

DesktopOptions offscreen(std::string app) {
    host::sdl3::gpu::install();  // every host of these tests may draw on a device
    DesktopOptions options;
    options.title = "openmui test";
    options.size = {240, 160};
    options.video_driver = "offscreen";
    options.render_driver = "software";
    options.vsync = false;
    options.fonts = &fonts();
    options.app = std::move(app);
    options.agent = false;
    options.accessibility = false;
    options.renderer = DesktopOptions::Renderer::cpu;
    options.follow_system = false;  // the options' look, whatever the machine's person prefers
    return options;
}

}  // namespace

UTest cases{"host.sdl3.gpu.first-frame", resource{"machine"}, [] {

    "the first frame: from the host made to its first frame shown, by the CPU, by the GPU window the machine chooses (the CPU's frame first, UI9) and by the GPU insisted on — said, and held (RC3.6)"_test = [] {
        using R = DesktopOptions::Renderer;
        // The GPU cases open the platform's own window where CI names one (Windows', macOS' cocoa); the CPU's is
        // offscreen. Where that window keeps a framebuffer of its own (Windows'), the CPU is measured on it too, so
        // that the window the machine chooses, the CPU's until its device takes over (UI9), has its like (red 191).
        // It runs first of the three on that window: it carries the process's first start of the platform's video
        // (run 50459853572: 33 of its 59 ms; the chosen window after it 37 ms), as an application's start does.
        const auto native = mcpplibs::os::env::get("OMUI_GPU_VIDEO_DRIVER");
        const bool windowed = native && *native != "offscreen" && !mcpplibs::os::is_macos;
        struct Run {
            R    renderer;
            bool on_window;  // on the GPU cases' window
        };
        std::vector<Run> runs{{R::cpu, false}};
        if (windowed) runs.push_back({R::cpu, true});
        runs.push_back({R::automatic, true});
        runs.push_back({R::gpu, true});
        for (const auto [renderer, on_window] : runs) {
            const bool on_gpu = renderer == R::gpu;
            const bool cpu_on_window = renderer == R::cpu && on_window;
            DesktopOptions o = offscreen(renderer == R::cpu ? (on_window ? "sdl3-first-cpu-window" : "sdl3-first-cpu")
                                         : on_gpu           ? "sdl3-first-gpu"
                                                            : "sdl3-first-automatic");
            if (renderer != R::cpu) {
                o.renderer = renderer;
                if (auto lib = mcpplibs::os::env::get("OMUI_VULKAN_LIBRARY")) o.vulkan_library = *lib;
            }
            if (renderer == R::automatic || cpu_on_window) o.render_driver.clear();  // the window's own framebuffer, as an application's
            if (on_window && native) o.video_driver = *native;
            // Where the start's time goes (the host's spans: SDL, the fonts, the runtime, the window, the frame, the
            // device begun): printed with the figure, so a row that runs long says which part did.
            mlibs::trace::start();
            const auto asked = std::chrono::steady_clock::now();
            Desktop d(o);
            auto opened = d.open();
            if (!opened) {
                (void)mlibs::trace::stop();
                if (on_gpu && mcpplibs::os::env::get("OMUI_REQUIRE_GPU") != "1") {
                    std::println("  no GPU for the window here ({})", opened.error());
                    continue;
                }
                expect(false) << opened.error().text();
                continue;
            }
            d.mount("main", column({.padding = 20}, {text({.id = "hello", .text = "Hello"}), button({.id = "go", .text = "Go"})}));
            while (d.frames_shown() == 0 && std::chrono::steady_clock::now() - asked < std::chrono::seconds(20)) (void)d.step(false);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - asked).count();
            std::println("  first frame shown by the {} {:.1f} ms after the host was made",
                         renderer == R::cpu ? (on_window ? "CPU on the GPU cases' window" : "CPU") : on_gpu ? "GPU" : d.gpu() ? "GPU (chosen)" : "CPU (chosen)", ms);
            std::print("{}", mlibs::trace::stop().table());
            expect(d.frames_shown() > 0) << "shown at all";
            // Held where CI runs it (shared runners, an unoptimised build, a software device): a regression of the start,
            // not the figure the platform table gives (measured on the machine, RC3.6). The bounds from CI's own figures
            // (run 44061517307): the CPU 8.0 ms Linux x64, 11.4 arm, 14.1 Windows, 206 macOS; the GPU 378, 489, 2265 (WARP),
            // 1548 ms. About 7× the CPU's worst (macOS' window server apart, 5×), the GPU's 1.3× Windows' WARP. The
            // window the machine chooses is the CPU's until its device takes over (UI9), so held to the CPU's — where a
            // window keeps a framebuffer of its own (macOS' does not: there it waits for the device, as insisted). The CPU
            // on Windows' own window is held as the CPU offscreen is: the window's cost is the start's, not a margin.
            const double bound = on_gpu || (renderer == R::automatic && mcpplibs::os::is_macos) ? 3000.0 : (mcpplibs::os::is_macos ? 1000.0 : 100.0);
            expect(lt(ms, bound)) << std::format("the first frame took {:.0f} ms (at most {:.0f})", ms, bound);
        }
    };
}};
