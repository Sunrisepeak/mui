// A window without the system's frame, with an application's bar, under a window manager (design §8.5): moved, resized at
// each edge and corner, maximized and restored by a double click and its button, its menu asked by a right click, tiled,
// left and regained the focus, minimized and closed, at one and two times scale. And a window made larger never shows an
// undrawn area (§8.9, TB8): its edge dragged, the system's frame's edge dragged, and its size changed in steps at 30, 60
// and 120 a second, the composed screen read beside it all the while.
// The drives use the pointer of an X server of the test's own (OMUI_TEST_X_DISPLAY: a nested one, Xephyr, with mutter as
// its window manager) — never a person's. The steps use no pointer and no keyboard: they also run on a person's display
// (OMUI_REAL_WINDOW_AT=x,y, where on it the window opens). A copy of this program does each (its DISPLAY set); pictures
// of its own window are written under target/pictures/.
import std;
import mlibs.text.harfbuzz;
import mcpplibs.os;
import mcpplibs.mwrap.sdl3;
import omui.host.sdl3;
import omui.host.sdl3.gpu;  // the GPU path, installed as an application's SDK installs it
import omui.ui.base;
import omui.ui.window;
import mlibs.image;
import mrender.raster;
import mlibs.trace;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace omui;
using namespace mcpplibs::mwrap::sdl3::macros;

namespace {

namespace library = mcpplibs::os::library;

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection collection = [] {
        mlibs::text::FontCollection made{mlibs::text::harfbuzz::shaper()};
        (void)made.add_defaults();
        return made;
    }();
    return collection;
}

// The test's own view of the X server: its pointer (XTEST), and what the window manager is told.
struct Server {
    void* display = nullptr;
    unsigned long root = 0;
    void* (*open_display)(const char*) = nullptr;
    unsigned long (*default_root)(void*) = nullptr;
    int (*flush)(void*) = nullptr;
    int (*sync)(void*, int) = nullptr;
    unsigned long (*intern)(void*, const char*, int) = nullptr;
    int (*select_input)(void*, unsigned long, long) = nullptr;
    int (*pending)(void*) = nullptr;
    int (*next_event)(void*, void*) = nullptr;
    int (*get_property)(void*, unsigned long, unsigned long, long, long, int, unsigned long, unsigned long*, int*, unsigned long*,
                        unsigned long*, unsigned char**) = nullptr;
    int (*release)(void*) = nullptr;
    unsigned long (*simple_window)(void*, unsigned long, int, int, unsigned, unsigned, unsigned, unsigned long, unsigned long) = nullptr;
    int (*map)(void*, unsigned long) = nullptr;
    int (*destroy)(void*, unsigned long) = nullptr;
    int (*translate)(void*, unsigned long, unsigned long, int, int, int*, int*, unsigned long*) = nullptr;
    int (*threads)() = nullptr;
    int (*geometry)(void*, unsigned long, unsigned long*, int*, int*, unsigned*, unsigned*, unsigned*, unsigned*) = nullptr;
    void* (*image)(void*, unsigned long, int, int, unsigned, unsigned, unsigned long, int) = nullptr;
    int (*resize)(void*, unsigned long, unsigned, unsigned) = nullptr;
    void* (*on_error)(int (*)(void*, void*)) = nullptr;
    int (*query_counter)(void*, unsigned long, void*) = nullptr;
    int (*fake_motion)(void*, int, int, int, unsigned long) = nullptr;
    int (*fake_button)(void*, unsigned, int, unsigned long) = nullptr;

    bool open() {
        const auto found = [](std::string_view name) {
            auto lib = library::open(std::filesystem::path(name));
            if (!lib) lib = library::open(std::filesystem::path("/usr/lib/x86_64-linux-gnu") / name);
            return lib;
        };
        static const auto x11 = found("libX11.so.6");
        static const auto xtst = found("libXtst.so.6");
        if (!x11 || !xtst) return false;
        const auto take = [](auto& into, const auto& lib, const char* name) { into = reinterpret_cast<std::remove_reference_t<decltype(into)>>(lib->symbol(name)); };
        take(open_display, x11, "XOpenDisplay");
        take(default_root, x11, "XDefaultRootWindow");
        take(flush, x11, "XFlush");
        take(sync, x11, "XSync");
        take(intern, x11, "XInternAtom");
        take(select_input, x11, "XSelectInput");
        take(pending, x11, "XPending");
        take(next_event, x11, "XNextEvent");
        take(get_property, x11, "XGetWindowProperty");
        take(release, x11, "XFree");
        take(simple_window, x11, "XCreateSimpleWindow");
        take(map, x11, "XMapWindow");
        take(destroy, x11, "XDestroyWindow");
        take(translate, x11, "XTranslateCoordinates");
        take(threads, x11, "XInitThreads");
        take(geometry, x11, "XGetGeometry");
        take(image, x11, "XGetImage");
        take(resize, x11, "XResizeWindow");
        take(on_error, x11, "XSetErrorHandler");
        static const auto xext = found("libXext.so.6");
        if (!xext) return false;
        take(query_counter, xext, "XSyncQueryCounter");
        take(fake_motion, xtst, "XTestFakeMotionEvent");
        take(fake_button, xtst, "XTestFakeButtonEvent");
        threads();
        display = open_display(nullptr);
        if (!display) return false;
        root = default_root(display);
        select_input(display, root, 1L << 19);  // SubstructureNotifyMask: the client messages sent to the root
        sync(display, 0);
        return true;
    }
    // The names of the client messages sent to the root since the last call.
    std::vector<std::string> heard() {
        std::vector<std::string> out;
        while (pending(display) > 0) {
            alignas(8) std::array<std::uint8_t, 192> event{};
            next_event(display, event.data());
            if (*reinterpret_cast<const int*>(event.data()) != 33) continue;  // ClientMessage
            // XClientMessageEvent: type, serial, send_event, display, window, message_type, format, data[5]
            const auto* fields = reinterpret_cast<const unsigned long*>(event.data());
            const unsigned long message = fields[5];
            for (const char* name : {"_NET_WM_MOVERESIZE", "_GTK_SHOW_WINDOW_MENU", "_NET_WM_STATE", "_NET_ACTIVE_WINDOW"})
                if (message == intern(display, name, 0)) out.emplace_back(name);
        }
        return out;
    }
    std::vector<unsigned long> property(unsigned long window, const char* name, unsigned long type) {
        unsigned long actual = 0, count = 0, left = 0;
        int format = 0;
        unsigned char* data = nullptr;
        std::vector<unsigned long> out;
        if (get_property(display, window, intern(display, name, 0), 0, 32, 0, type, &actual, &format, &count, &left, &data) != 0) return out;
        if (data && format == 32) out.assign(reinterpret_cast<unsigned long*>(data), reinterpret_cast<unsigned long*>(data) + count);
        if (data) release(data);
        return out;
    }
};

// What the drive found wrong.
struct Report {
    int wrong = 0;
    void check(bool ok, std::string_view what) {
        std::println("  {} {}", ok ? "ok  " : "WRONG", what);
        if (!ok) ++wrong;
    }
};

// An image of the screen as Xlib hands it (XImage, as far as it is read here).
struct XImageHead {
    int   width, height, xoffset, format;
    char* data;
    int   byte_order, bitmap_unit, bitmap_bit_order, bitmap_pad, depth, bytes_per_line, bits_per_pixel;
};

// The composed screen read beside a window on a thread of its own, through a connection of its own, while it changes size:
// a row near its bottom and a column near its right, across what the window is now. A run of pure black is an area of the
// window nothing has drawn (the tests' windows are light, and nothing of theirs is black).
class Watch {
public:
    Watch(unsigned long window, unsigned long first_width, unsigned long first_height)
        : window_(window), width_(static_cast<int>(first_width)), height_(static_cast<int>(first_height)) {
        ok_ = x_.open();
        if (!ok_) return;
        x_.on_error([](void*, void*) { return 0; });  // a strip that reaches beyond the screen is not read
        reader_ = std::jthread([this](std::stop_token stop) {
            while (!stop.stop_requested()) {
                look();
                std::this_thread::sleep_for(std::chrono::microseconds(500));
            }
        });
    }
    // Stops looking, and says what it saw.
    void finish(Report& report, std::string_view what) {
        if (reader_.joinable()) reader_.request_stop(), reader_.join();
        report.check(ok_ && looks_ > 20, std::format("{}: the screen was read {} times", what, looks_));
        report.check(undrawn_ == 0, std::format("{}: nothing undrawn in {} of them (undrawn in {}, the longest {:.0f} ms)", what, looks_, undrawn_,
                                                longest_ * 1000));
    }

private:
    // The longest run of pure black in a strip of the screen, pixels.
    int black(int left, int top, int width, int height) {
        constexpr int screen_width = 1 << 14;
        if (left < 0 || top < 0 || width <= 0 || height <= 0 || width > screen_width || height > screen_width) return 0;
        auto* image = static_cast<XImageHead*>(x_.image(x_.display, x_.root, left, top, static_cast<unsigned>(width), static_cast<unsigned>(height), ~0ul, 2));
        if (!image) return 0;
        int run = 0, longest = 0;
        for (int row = 0; row < image->height; ++row)
            for (int column = 0; column < image->width; ++column) {
                const char* pixel = image->data + static_cast<std::ptrdiff_t>(row) * image->bytes_per_line + static_cast<std::ptrdiff_t>(column) * (image->bits_per_pixel / 8);
                run = pixel[0] == 0 && pixel[1] == 0 && pixel[2] == 0 ? run + 1 : 0;
                longest = std::max(longest, run);
            }
        x_.release(image->data);
        x_.release(image);
        return longest;
    }
    void look() {
        unsigned long root = 0, child = 0;
        int x = 0, y = 0, left = 0, top = 0;
        unsigned width = 0, height = 0, border = 0, depth = 0;
        if (!x_.geometry(x_.display, window_, &root, &x, &y, &width, &height, &border, &depth)) return;
        x_.translate(x_.display, window_, x_.root, 0, 0, &left, &top, &child);
        const int w = static_cast<int>(width), h = static_cast<int>(height);
        // The row is where the window was tall from the first, the column where it was wide: beyond what is shown of a
        // window made larger but not yet shown so is the desktop, which is not the window's.
        const bool undrawn = black(left, top + std::min(h, height_) - 40, w, 1) >= 4 || black(left + std::min(w, width_) - 40, top, 1, h) >= 4;
        ++looks_;
        const auto now = std::chrono::steady_clock::now();
        if (!undrawn) since_.reset();
        else {
            ++undrawn_;
            if (!since_) since_ = now;
            longest_ = std::max(longest_, std::chrono::duration<double>(now - *since_).count());
        }
    }

    Server                                               x_;
    unsigned long                                        window_;
    int                                                  width_, height_;
    bool                                                 ok_ = false;
    std::size_t                                          looks_ = 0, undrawn_ = 0;
    double                                               longest_ = 0;
    std::optional<std::chrono::steady_clock::time_point> since_;
    std::jthread                                         reader_;
};

struct Drive {
    Desktop& desktop;
    Server& x;
    Report& report;
    SDL_Window* window = nullptr;

    void settle(int ms = 700) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        while (std::chrono::steady_clock::now() < until && desktop.is_open()) {
            desktop.step();
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
        }
    }
    // Steps until `done`, at most `ms`; whether it did. What the window manager says comes when it comes.
    bool until(const std::function<bool()>& done, int ms = 4000) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        while (!done() && std::chrono::steady_clock::now() < end && desktop.is_open()) settle(50);
        settle(300);
        return done();
    }
    std::array<int, 4> at() const {  // the window's place and size, screen pixels
        std::array<int, 4> r{};
        SDL_GetWindowPosition(window, &r[0], &r[1]);
        SDL_GetWindowSize(window, &r[2], &r[3]);
        return r;
    }
    float scale() const { return desktop.scale(); }
    // A point of the interface as a screen point.
    std::array<int, 2> screen(Point p) const {
        const auto r = at();
        return {r[0] + static_cast<int>(std::lround(p.x * scale())), r[1] + static_cast<int>(std::lround(p.y * scale()))};
    }
    Point centre(const char* path) const {
        const Rect b = desktop.runtime().bounds(desktop.runtime().find(path));
        return {b.x + b.width / 2, b.y + b.height / 2};
    }
    void move(std::array<int, 2> to) {
        x.fake_motion(x.display, -1, to[0], to[1], 0);
        x.flush(x.display);
        settle(40);
    }
    void button(bool down, unsigned number = 1) {
        x.fake_button(x.display, number, down ? 1 : 0, 0);
        x.flush(x.display);
        settle(90);
    }
    void click(std::array<int, 2> p, unsigned number = 1) {
        move(p);
        button(true, number);
        button(false, number);
        settle(400);
    }
    void double_click(std::array<int, 2> p) {
        move(p);
        button(true);
        button(false);
        button(true);
        button(false);
        settle(900);
    }
    void drag(std::array<int, 2> from, std::array<int, 2> to) {
        move(from);
        settle(600);  // past a double click
        button(true);
        for (int step = 1; step <= 10; ++step) move({from[0] + (to[0] - from[0]) * step / 10, from[1] + (to[1] - from[1]) * step / 10});
        settle(300);
        button(false);
        settle(800);
    }
    // A drag as a hand's: many small moves, one a refresh or so.
    void sweep(std::array<int, 2> from, std::array<int, 2> to, int steps = 60) {
        move(from);
        settle(600);
        button(true);
        for (int step = 1; step <= steps; ++step) {
            x.fake_motion(x.display, -1, from[0] + (to[0] - from[0]) * step / steps, from[1] + (to[1] - from[1]) * step / steps, 0);
            x.flush(x.display);
            settle(16);
        }
        settle(300);
        button(false);
        settle(800);
    }
    // What the window has set its resize counter to: the last size the manager asked a frame of and was answered for.
    std::uint64_t answered() const {
        const auto counter = x.property(xid(), "_NET_WM_SYNC_REQUEST_COUNTER", 6);
        struct { int hi = 0; unsigned lo = 0; } value;
        if (counter.empty() || !x.query_counter(x.display, counter.front(), &value)) return 0;
        return (static_cast<std::uint64_t>(static_cast<unsigned>(value.hi)) << 32) | value.lo;
    }
    // Whether the composed screen is pure black at a point of it.
    bool black_at(int left, int top) const {
        auto* image = static_cast<XImageHead*>(x.image(x.display, x.root, left, top, 1, 1, ~0ul, 2));
        if (!image) return false;
        const bool black = image->data[0] == 0 && image->data[1] == 0 && image->data[2] == 0;
        x.release(image->data);
        x.release(image);
        return black;
    }
    std::uint64_t xid() const { return static_cast<std::uint64_t>(SDL_GetNumberProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0)); }
    std::vector<unsigned long> extents() const { return x.property(xid(), "_GTK_FRAME_EXTENTS", 6); }

    void picture(const std::string& name) {
        settle(300);
        const auto pixels = desktop.window_pixels();
        if (!pixels) return report.check(false, std::format("a picture {}: {}", name, pixels.error().text()));
        const mlibs::image::View view{reinterpret_cast<const std::uint8_t*>(pixels->row(0)), pixels->width(), pixels->height(), pixels->width() * 4,
                                      mlibs::image::Alpha::premultiplied};
        const auto png = mlibs::image::encode_png(view);
        const std::filesystem::path file = std::filesystem::path("target/pictures") / (name + ".png");
        std::error_code error;
        std::filesystem::create_directories(file.parent_path(), error);
        if (png) std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(png->data()), static_cast<std::streamsize>(png->size()));
        std::println("  picture {}", std::filesystem::absolute(file).string());
    }
};

Element bar(std::shared_ptr<int> pressed) {
    return row({.id = "tools", .gap = 8.0f, .align = "center"},
               {box({.id = "keep_start", .width = derive([] { return window().room_start(); }), .shrink = 0.0f}), text({.id = "name", .text = "Notes — the bar"}),
                box({.id = "gap", .grow = 1.0f}), button({.id = "save", .text = "Save", .on_activated = [pressed] { ++*pressed; }}),
                box({.id = "keep_end", .width = derive([] { return window().room_end(); }), .shrink = 0.0f})});
}

struct Setting {
    std::string name;      // the pictures' prefix
    bool        dark = false;
    std::string controls;  // "": where the system puts them
    DesktopOptions::Renderer renderer = DesktopOptions::Renderer::cpu;
    DesktopOptions::Frame    frame = DesktopOptions::Frame::framework;
    bool                     corners = false;  // DesktopOptions::transparent_frame
};

DesktopOptions options(const Setting& setting) {
    host::sdl3::gpu::install();  // the device, for the windows that ask for it
    DesktopOptions o;
    o.title = "openmui framed";
    o.size = {640, 400};
    o.video_driver = "x11";
    o.fonts = &fonts();
    o.app = "sdl3-framed";
    o.agent = false;
    o.accessibility = false;
    o.follow_system = false;
    o.renderer = setting.renderer;
    o.frame = setting.frame;
    o.transparent_frame = setting.corners;
    o.close_dissolve = 0.2;
    if (setting.dark) o.theme = Theme::dark_theme();
    return o;
}

SDL_Window* the_window() {
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    SDL_Window* window = windows && count > 0 ? windows[0] : nullptr;
    SDL_free(windows);
    return window;
}

void mount(Desktop& desktop, const Setting& setting, std::shared_ptr<int> pressed) {
    WindowFrameOptions frame{.title = "openmui framed"};
    if (!setting.controls.empty()) frame.controls = WindowFrameControls::start;
    desktop.mount("main", window_frame(std::move(frame), bar(std::move(pressed)), {column({.padding = 16.0f}, {text({.id = "body", .text = "Milk, bread"})})}));
}

// One window, driven; `full`: the whole drive, else its pictures and a move.
int drive(const Setting& setting, bool full) {
    Report report;
    Server x;
    if (!x.open()) {
        std::println("  no X server, or no libX11/libXext/libXtst");
        return 1;
    }
    Desktop desktop(options(setting));
    if (auto opened = desktop.open(); !opened) {
        std::println("  no window: {}", opened.error().text());
        return 1;
    }
    auto pressed = std::make_shared<int>(0);
    mount(desktop, setting, pressed);
    Drive d{desktop, x, report};
    const omui::Window& own = desktop.main().interface_window();  // what its components read
    d.window = the_window();
    if (!d.window) {
        std::println("  no window handle");
        return 1;
    }
    d.settle(1500);
    const Runtime& rt = desktop.runtime();
    const float s = d.scale();
    const auto first = d.at();
    std::println("  window at {},{} {}x{} scale {}", first[0], first[1], first[2], first[3], s);
    report.check(own.active(), "the window has the focus");
    report.check(own.transparent() && !d.black_at(first[0] + 1, first[1] + 1) && !d.black_at(first[0] + first[2] / 2, first[1] + first[3] - 2),
                 "see-through: the desktop behind the shadow and the corners, not black");
    report.check(own.state() == WindowState::normal, "and is normal");
    const auto reach = static_cast<unsigned long>(std::lround(16 * s));
    report.check(d.extents() == std::vector<unsigned long>{reach, reach, reach, reach}, std::format("the frame begins {} px in (_GTK_FRAME_EXTENTS)", reach));
    d.picture(setting.name + "-normal");
    report.check(first[2] == static_cast<int>(std::lround((640 + 32) * s)) && first[3] == static_cast<int>(std::lround((400 + 32) * s)),
                 "640 x 400 logical and the shadow's reach, at the display's scale");

    // The host's own tools, at the end of the bar before the buttons.
    if (full) {
        auto told = std::make_shared<int>(0);
        desktop.main().interface_window().set_tools(
            [told] { return button({.id = "changes", .text = "+12 -3", .on_activated = [told] { ++*told; }}); });
        d.settle(600);
        report.check(rt.bounds(rt.find("main/tools")).x + rt.bounds(rt.find("main/tools")).width <= rt.bounds(rt.find("main/controls")).x + 0.5f,
                     "the host's tools before the window's buttons");
        d.click(d.screen(d.centre("main/tools/changes")));
        report.check(*told == 1, "and operated");
        d.picture(setting.name + "-tools");
        desktop.main().interface_window().set_tools({});
        d.settle(600);
    }

    // Move: an empty part of the bar dragged.
    const Point gap = d.centre("main/bar/tools/gap");
    (void)x.heard();
    const auto from = d.screen(gap);
    d.drag(from, {from[0] + 80, from[1] + 60});
    const auto moved = d.at();
    const auto said = x.heard();
    report.check(std::ranges::contains(said, "_NET_WM_MOVERESIZE"), "the move goes through the system");
    report.check(moved[0] == first[0] + 80 && moved[1] == first[1] + 60, std::format("moved by 80,60: now {},{}", moved[0], moved[1]));
    if (!full) {
        d.picture(setting.name + "-moved");
        return report.wrong ? 1 : 0;
    }

    // Inactive: another window takes the focus, then it comes back.
    const unsigned long other = x.simple_window(x.display, x.root, 1100, 40, 200, 120, 0, 0, 0xffffff);
    x.map(x.display, other);
    x.flush(x.display);
    d.settle(900);
    int other_x = 0, other_y = 0;
    unsigned long child_of = 0;
    x.translate(x.display, other, x.root, 100, 60, &other_x, &other_y, &child_of);  // where the manager put it
    d.click({other_x, other_y});
    const auto active_window = x.property(x.root, "_NET_ACTIVE_WINDOW", 33);
    report.check(d.until([&] { return !own.active(); }),
                 std::format("focus lost: inactive (the other window {:#x} at {},{}; the manager's active one {:#x}, ours {:#x})", other,
                             other_x, other_y, active_window.empty() ? 0ul : active_window.front(), d.xid()));
    d.picture(setting.name + "-inactive");
    d.click(d.screen(d.centre("main/body")));
    report.check(own.active(), "and back: active");
    x.destroy(x.display, other);
    x.flush(x.display);
    d.settle(500);
    report.check(*pressed == 0, "nothing was pressed by it");
    d.click(d.screen(d.centre("main/bar/tools/save")));
    report.check(*pressed == 1, "a button of the bar is operated, not dragged");

    // Resize at each edge and corner: a point of the shadow's reach dragged 40 px outward.
    const struct Edge {
        const char* name;
        int dx, dy;
    } edges[] = {{"left", -1, 0}, {"right", 1, 0}, {"top", 0, -1}, {"bottom", 0, 1},
                 {"top left", -1, -1}, {"top right", 1, -1}, {"bottom left", -1, 1}, {"bottom right", 1, 1}};
    for (const Edge& edge : edges) {
        const auto before = d.at();
        const int inset = static_cast<int>(std::lround(8 * s));
        const std::array<int, 2> grab{edge.dx < 0 ? before[0] + inset : edge.dx > 0 ? before[0] + before[2] - 1 - inset : before[0] + before[2] / 2,
                                      edge.dy < 0 ? before[1] + inset : edge.dy > 0 ? before[1] + before[3] - 1 - inset : before[1] + before[3] / 2};
        d.drag(grab, {grab[0] + edge.dx * 40, grab[1] + edge.dy * 40});
        const auto after = d.at();
        const bool wide = after[2] - before[2] == 40 * std::abs(edge.dx) && (edge.dx < 0 ? before[0] - after[0] == 40 : after[0] == before[0]);
        const bool tall = after[3] - before[3] == 40 * std::abs(edge.dy) && (edge.dy < 0 ? before[1] - after[1] == 40 : after[1] == before[1]);
        report.check(wide && tall, std::format("resized at the {}: {},{} {}x{} to {},{} {}x{}", edge.name, before[0], before[1], before[2], before[3],
                                               after[0], after[1], after[2], after[3]));
        // Back to where it was, for the next edge.
        const std::array<int, 2> undo{edge.dx < 0 ? after[0] + inset : edge.dx > 0 ? after[0] + after[2] - 1 - inset : after[0] + after[2] / 2,
                                      edge.dy < 0 ? after[1] + inset : edge.dy > 0 ? after[1] + after[3] - 1 - inset : after[1] + after[3] / 2};
        d.drag(undo, {undo[0] - edge.dx * 40, undo[1] - edge.dy * 40});
    }

    // Made wider and narrower by its edge, the manager asking for a frame of each size: never an undrawn area.
    {
        const auto before = d.at();
        Watch watch(d.xid(), static_cast<unsigned long>(before[2]), static_cast<unsigned long>(before[3]));
        const std::array<int, 2> grab{before[0] + before[2] - 1 - static_cast<int>(std::lround(8 * s)), before[1] + before[3] / 2};
        d.sweep(grab, {grab[0] + 400, grab[1] + 60});
        report.check(d.at()[2] >= before[2] + 380, std::format("wider by a sweep of its edge: {} to {}", before[2], d.at()[2]));
        d.sweep({grab[0] + 400, grab[1] + 60}, {grab[0], grab[1] + 60});
        watch.finish(report, "its edge swept out and back");
        report.check(d.answered() > 0, std::format("the manager asked for a frame of the new sizes and was answered ({})", d.answered()));
    }

    // Maximized by a double click of the bar, and restored by another.
    const auto normal = d.at();
    d.double_click(d.screen(d.centre("main/bar/tools/gap")));
    report.check(own.state() == WindowState::maximized, "a double click maximizes");
    report.check(d.extents() == std::vector<unsigned long>{0, 0, 0, 0}, "maximized: no shadow for the system to keep clear of");
    report.check(rt.bounds(rt.find("main/bar")).x == 0, "the bar across the whole window");
    d.picture(setting.name + "-maximized");
    d.double_click(d.screen(d.centre("main/bar/tools/gap")));
    report.check(own.state() == WindowState::normal && d.at() == normal, "a second restores it where it was");

    // And by its button.
    d.click(d.screen(d.centre("main/controls/maximize")));
    report.check(d.until([&] { return own.state() == WindowState::maximized; }),
                 std::format("the maximize button (the window at {},{} {}x{})", d.at()[0], d.at()[1], d.at()[2], d.at()[3]));
    d.click(d.screen(d.centre("main/controls/maximize")));
    report.check(d.until([&] { return own.state() == WindowState::normal && d.at() == normal; }), "and restore");

    // The menu of the window, asked of the system.
    (void)x.heard();
    d.click(d.screen(d.centre("main/bar/tools/gap")), 3);
    report.check(std::ranges::contains(x.heard(), "_GTK_SHOW_WINDOW_MENU"), "a right click asks the system for the window's menu");

    // Tiled by the window manager: the bar dragged to the left edge of the screen, then to the top.
    const auto grip = d.screen(d.centre("main/bar/tools/gap"));
    d.drag(grip, {0, grip[1] + 120});
    (void)d.until([&] { return own.tiled(); });
    const auto tiled = d.at();
    report.check(own.tiled() && tiled[0] == 0 && tiled[2] <= 1600 / 2 + 2,
                 std::format("dragged to the left edge: tiled {},{} {}x{}", tiled[0], tiled[1], tiled[2], tiled[3]));
    report.check(rt.bounds(rt.find("main/bar")).x == 0 && d.extents() == std::vector<unsigned long>{0, 0, 0, 0}, "tiled: no shadow");
    report.check(own.state() == WindowState::normal, "a half is not maximized");
    d.picture(setting.name + "-tiled");
    const auto held = d.screen(d.centre("main/bar/tools/gap"));
    d.drag(held, {800, 0});
    report.check(d.until([&] { return own.state() == WindowState::maximized; }), "dragged to the top edge: maximized");
    const auto top = d.screen(d.centre("main/bar/tools/gap"));
    d.drag(top, {top[0], top[1] + 200});
    report.check(own.state() == WindowState::normal, "and dragged down from it: normal again");

    // Minimized by its button, shown again, closed by its button.
    d.click(d.screen(d.centre("main/controls/minimize")));
    report.check(own.state() == WindowState::minimized, "the minimize button");
    SDL_RestoreWindow(d.window);
    d.settle(900);
    report.check(own.state() == WindowState::normal, "shown again");
    d.click(d.screen(d.centre("main/controls/close")));
    d.settle(800);
    report.check(!desktop.is_open(), "the close button closes it");
    return report.wrong ? 1 : 0;
}

// A window made larger by the edge of the frame the device draws, or of the system's: never an undrawn area.
int enlarge(const Setting& setting) {
    Report report;
    Server x;
    if (!x.open()) {
        std::println("  no X server, or no libX11/libXext/libXtst");
        return 1;
    }
    Desktop desktop(options(setting));
    if (auto opened = desktop.open(); !opened) {
        std::println("  no window: {}", opened.error().text());
        return 1;
    }
    mount(desktop, setting, std::make_shared<int>(0));
    Drive d{desktop, x, report};
    d.window = the_window();
    if (!d.window) return 1;
    d.settle(1500);
    const bool system = setting.frame == DesktopOptions::Frame::native;
    const omui::Window& own = desktop.main().interface_window();
    if (setting.renderer == DesktopOptions::Renderer::gpu) report.check(desktop.main().gpu(), "the device draws the window");
    if (setting.corners) {
        const auto r = d.at();
        report.check(own.transparent() && d.extents() == std::vector<unsigned long>{16, 16, 16, 16} && !d.black_at(r[0] + 1, r[1] + 1),
                     "see-through, drawn by the device: the desktop behind the shadow and the corners");
    } else if (!system) {
        const Runtime& rt = desktop.runtime();
        report.check(!own.transparent() && d.extents().empty() && rt.bounds(rt.find("main/bar")).x == 0,
                     "opaque and square: no shadow of its own, the bar from edge to edge");
    }
    d.picture(setting.name);
    const auto before = d.at();
    // The system's frame keeps its resize edge just outside the window; the interface's is inside it.
    const int inset = static_cast<int>(std::lround((system ? -4 : 3) * d.scale()));
    const std::array<int, 2> grab{before[0] + before[2] - 1 - inset, before[1] + before[3] / 2};
    Watch watch(d.xid(), static_cast<unsigned long>(before[2]), static_cast<unsigned long>(before[3]));
    d.sweep(grab, {grab[0] + 400, grab[1]});
    report.check(d.at()[2] >= before[2] + 380, std::format("wider by a sweep of its edge: {} to {}", before[2], d.at()[2]));
    d.sweep({grab[0] + 400, grab[1]}, grab);
    watch.finish(report, "its edge swept out and back");
    report.check(d.answered() > 0, std::format("the manager asked for a frame of the new sizes and was answered ({})", d.answered()));
    return report.wrong ? 1 : 0;
}

// A window's width changed in sixty steps at 30, 60 and 120 a second, by the server (as a window manager changes it): never
// an undrawn area, and what a step costs. No pointer and no keyboard: it may run on a person's display.
int step_wider(const Setting& setting, std::array<int, 2> at) {
    Report report;
    Server x;
    if (!x.open()) {
        std::println("  no X server, or no libX11/libXext/libXtst");
        return 1;
    }
    DesktopOptions o = options(setting);
    o.size = {640, 360};  // and its shadow, within what is left under a person's windows at 1.25 times
    o.position = at;
    o.devices = false;  // and so never the keyboard
    Desktop desktop(o);
    if (auto opened = desktop.open(); !opened) {
        std::println("  no window: {}", opened.error().text());
        return 1;
    }
    mount(desktop, setting, std::make_shared<int>(0));
    Drive d{desktop, x, report};
    d.window = the_window();
    if (!d.window) return 1;
    d.settle(2000);
    unsigned long root = 0;
    int left = 0, top = 0;
    unsigned screen = 0, tall = 0, border = 0, depth = 0;
    x.geometry(x.display, x.root, &root, &left, &top, &screen, &tall, &border, &depth);
    const auto first = d.at();
    const int widest = std::min(2200, static_cast<int>(screen) - first[0] - 40);
    std::println("  window at {},{} {}x{} on a screen {} wide; drawn by the {}", first[0], first[1], first[2], first[3], screen,
                 desktop.main().gpu() ? "device" : "CPU");
    if (setting.renderer == DesktopOptions::Renderer::gpu) report.check(desktop.main().gpu(), "the device draws the window");
    if (setting.corners) report.check(desktop.main().interface_window().transparent(), "see-through");
    for (const int rate : {30, 60, 120}) {
        constexpr int steps = 60;
        std::atomic<bool> done{false};
        const std::size_t frames = desktop.main().frames_shown();
        mlibs::trace::start();
        Watch watch(d.xid(), static_cast<unsigned long>(first[2]), static_cast<unsigned long>(first[3]));
        {
            const std::jthread changes([&] {
                Server own;
                if (own.open()) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(200));
                    const auto begun = std::chrono::steady_clock::now();
                    for (int step = 1; step <= steps; ++step) {
                        own.resize(own.display, d.xid(), static_cast<unsigned>(first[2] + (widest - first[2]) * step / steps), static_cast<unsigned>(first[3]));
                        own.flush(own.display);
                        std::this_thread::sleep_until(begun + std::chrono::microseconds(1'000'000ll * step / rate));
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(400));
                }
                done = true;
                desktop.runtime().queue().post([] {});  // the loop, asleep, woken to see it
            });
            while (!done && desktop.is_open()) desktop.step(true);
        }
        watch.finish(report, std::format("{} steps a second to {} wide", rate, widest));
        const auto trace = mlibs::trace::stop();
        std::println("  {} frames for {} sizes", desktop.main().frames_shown() - frames, steps);
        for (const mlibs::trace::Stat& stat : trace.summary())
            if (stat.name == "frame" || stat.name == "layout" || stat.name == "paint" || stat.name == "render" || stat.name == "present")
                std::println("    {:8} {:3} times, mean {:6.2f} ms, p95 {:6.2f}, most {:6.2f}", stat.name, stat.count, stat.mean_ms, stat.p95_ms, stat.max_ms);
        report.check(d.at()[2] >= widest - 2, std::format("the window is {} wide at the end", d.at()[2]));
        x.resize(x.display, d.xid(), static_cast<unsigned>(first[2]), static_cast<unsigned>(first[3]));
        x.flush(x.display);
        d.settle(900);
    }
    return report.wrong ? 1 : 0;
}

child framed{"framed-window", [](std::vector<std::string> args) {
    const std::string which = args.empty() ? std::string() : args.front();
    if (which == "dark") return drive({.name = "framed-dark", .dark = true}, false);
    if (which == "start") return drive({.name = "framed-start", .controls = "start"}, false);
    if (which == "twice") return drive({.name = "framed-200"}, false);
    if (which == "device") return enlarge({.name = "framed-device", .renderer = DesktopOptions::Renderer::gpu});
    if (which == "corners")
        return enlarge({.name = "framed-device-corners", .renderer = DesktopOptions::Renderer::gpu, .corners = true});
    if (which == "system") return enlarge({.name = "system-device", .renderer = DesktopOptions::Renderer::gpu, .frame = DesktopOptions::Frame::native});
    if (which == "steps-cpu" || which == "steps-device" || which == "steps-corners") {
        std::array<int, 2> at{40, 40};
        if (args.size() > 1) {
            const std::string& place = args[1];
            const auto comma = place.find(',');
            if (comma == std::string::npos || std::from_chars(place.data(), place.data() + comma, at[0]).ec != std::errc{} ||
                std::from_chars(place.data() + comma + 1, place.data() + place.size(), at[1]).ec != std::errc{})
                return 2;
        }
        return step_wider({.name = which, .renderer = which == "steps-cpu" ? DesktopOptions::Renderer::cpu : DesktopOptions::Renderer::gpu,
                           .corners = which == "steps-corners"},
                          at);
    }
    return drive({.name = "framed-light"}, true);
}};

// The drive `which` in a copy of this program on the display `server` ("": the one this runs on).
void run(std::string_view which, std::string_view server, std::string_view scale = {}, std::string_view at = {}) {
    namespace os = mcpplibs::os;
    std::vector<std::string> args{std::string(which)};
    if (!at.empty()) args.emplace_back(at);
    const auto command = child_command("framed-window", args);
    os::process::spawn_options options;
    options.program = os::fs::from_utf8(command.front());
    options.args.assign(command.begin() + 1, command.end());
    options.env = {{"SDL_VIDEO_DRIVER", "x11"}};
    if (!server.empty()) options.env.insert(options.env.end(), {{"DISPLAY", std::string(server)}, {"XAUTHORITY", ""}});
    if (!scale.empty()) options.env.emplace_back("SDL_VIDEO_X11_SCALING_FACTOR", std::string(scale));
    if (!at.empty()) options.env.emplace_back("OMUI_OPEN_AT", std::string(at));  // without the keyboard
    options.out = os::process::stdio::inherit;
    options.err = os::process::stdio::inherit;
    options.bound_lifetime = true;
    auto copy = os::process::process::spawn(options);
    expect(fatal(copy.has_value()));
    const auto status = copy->wait();
    expect(status.has_value() && status->code == 0) << std::format("the drive `{}` found something wrong (its lines above)", which);
}

}  // namespace

static UTest cases{"host.sdl3.gpu.framed_window", resource{"machine"}, [] {
    "a framed window with a bar under a window manager: moved, resized, maximized, tiled, menu, focus, closed, never undrawn (OMUI_TEST_X_DISPLAY)"_test = [] {
        const auto server = mcpplibs::os::env::get("OMUI_TEST_X_DISPLAY");
        if (!server || server->empty()) skip("no X server of the test's own (OMUI_TEST_X_DISPLAY=:N, a nested one with a window manager)");
        run("", *server);
        run("dark", *server);
        run("start", *server);
        run("twice", *server, "2");
        run("device", *server);
        run("corners", *server);
        run("system", *server);
    };
    "made wider in steps at 30, 60 and 120 a second: never undrawn (OMUI_TEST_X_DISPLAY; OMUI_REAL_WINDOW_AT=x,y on a person's display)"_test = [] {
        namespace os = mcpplibs::os;
        const auto at = os::env::get("OMUI_REAL_WINDOW_AT");
        const auto server = os::env::get("OMUI_TEST_X_DISPLAY");
        if (at && !at->empty()) {
            run("steps-device", "", {}, *at);
            run("steps-corners", "", {}, *at);
            run("steps-cpu", "", {}, *at);
        } else if (server && !server->empty()) {
            // A nested server has no hardware device: a software one, which `automatic` never draws with, shows the added
            // area black until its next frame as its window system puts it there (Mesa's software swapchain). The
            // device's steps are run on a person's display.
            run("steps-cpu", *server);
        } else {
            skip("no display asked for (OMUI_TEST_X_DISPLAY=:N, or OMUI_REAL_WINDOW_AT=x,y)");
        }
    };
}};
