module omui.host.sdl3;

import std;
import omui.core;
import omui.view;
import omui.semantic;
import omui.agent;
import omui.accessibility;
import mcpplibs.mpal;
import mrender.raster;
import mrender.vector;
import mrender.frame;
import mlibs.text;
import mlibs.image;
import mlibs.trace;
import mlibs.rhi;
import mlibs.compose;
import :gpu;
import mrender.effect;
import mcpplibs.os;
import :platform;
import :web;
import mrender.text;

namespace omui {  // names this file uses unqualified, from their owner
using mlibs::log::debug;
using mlibs::log::error;
using mlibs::log::info;
using mlibs::log::warn;
}

namespace omui {

namespace {

// A file choice as mpal asks the system for it.
mcpplibs::mpal::Pick pick_of(const Runtime::FileChoice& choice) {
    mcpplibs::mpal::Pick asked;
    asked.kind = choice.kind == Runtime::FileChoice::Kind::save     ? mcpplibs::mpal::Pick::Kind::save
                 : choice.kind == Runtime::FileChoice::Kind::folder ? mcpplibs::mpal::Pick::Kind::folder
                                                                    : mcpplibs::mpal::Pick::Kind::open;
    asked.title = choice.title;
    asked.many = choice.many;
    asked.start = choice.start;
    asked.name = choice.name;
    for (const Runtime::FileFilter& filter : choice.filters) {
        mcpplibs::mpal::Filter made{.name = filter.name, .extensions = {}};
        for (const auto part : std::views::split(std::string_view(filter.pattern), ';'))
            if (const std::string_view extension(part.begin(), part.end()); !extension.empty() && extension != "*") made.extensions.emplace_back(extension);
        asked.filters.push_back(std::move(made));
    }
    return asked;
}

// The system's notifications (mpal) and the person's answers: shown from the
// interface's thread, heard on a thread of its own over a second connection
// (a read waits there, never in a frame); a pressed notice's callback is run
// there, and posts its verb to the interface.
class NativeNotices {
public:
    // None where the system has no notification service.
    static std::unique_ptr<NativeNotices> open() {
        auto shower = mcpplibs::mpal::Notifier::open();
        if (!shower) {
            info("desktop: system notifications: {} (drawn instead)", shower.error().text);
            return nullptr;
        }
        auto notices = std::make_unique<NativeNotices>();
        notices->shower_.emplace(std::move(*shower));
        notices->listener_ = std::jthread([raw = notices.get()](std::stop_token stop) { raw->hear(stop); });
        return notices;
    }

    bool show(std::string_view application, const Runtime::Notice& notice, std::function<void()> pressed) {
        mcpplibs::mpal::Notification shown{.application = std::string(application), .title = notice.title, .body = notice.body};
        // "default": the notice itself, clicked.
        if (!notice.verb.empty()) shown.actions = {{"default", notice.title}};
        auto id = shower_->show(shown);
        if (!id) return false;
        if (!notice.verb.empty()) {
            const std::scoped_lock lock(mutex_);
            pressed_[*id] = std::move(pressed);
        }
        return true;
    }

private:
    // Waits for answers as long as the host lives (no wakeups while none comes, C1): stopping it wakes the wait.
    void hear(std::stop_token stop) {
        auto listener = mcpplibs::mpal::Notifier::listen();
        if (!listener) return;
        const std::stop_callback woken(stop, [&listener] { listener->stop(); });
        while (!stop.stop_requested()) {
            auto answer = listener->next(std::chrono::hours(24));
            if (!answer) return;  // the bus gone
            if (!*answer) continue;
            std::function<void()> pressed;
            {
                const std::scoped_lock lock(mutex_);
                const auto found = pressed_.find((*answer)->id);
                if (found == pressed_.end()) continue;  // not one of ours
                if ((*answer)->kind == mcpplibs::mpal::Answer::Kind::chosen) pressed = found->second;
                else pressed_.erase(found);
            }
            if (pressed) pressed();  // (posted: the queue wakes the loop)
        }
    }

    std::optional<mcpplibs::mpal::Notifier>                    shower_;
    std::mutex                                       mutex_;
    std::map<std::uint32_t, std::function<void()>>   pressed_;
    std::jthread                                     listener_;  // last: stopped first
};

// The person's appearance and motion as the system says them (mpal: Linux's desktop portal), read on a thread of its
// own from the host's start — beside the fonts, the runtime and the window, off the first frame's path — and listened
// to there while the window lives: one wait, no wakeups while nothing changes. A change wakes the loop, which takes it
// between frames. None where mpal has no backend (Windows and macOS: SDL says the appearance there).
class SystemPreferences {
public:
    static std::unique_ptr<SystemPreferences> start(std::function<void()> wake) {
        if constexpr (mcpplibs::os::is_linux) {
            auto preferences = std::make_unique<SystemPreferences>();
            preferences->state_->wake = std::move(wake);
            preferences->listener_ = std::thread([state = preferences->state_] { listen(state); });
            return preferences;
        }
        return nullptr;
    }

    // The first reading, waited for at most `wait`; none when it has not come (taken later, when it does) or could
    // not be read.
    std::optional<mcpplibs::mpal::Preferences> first(std::chrono::milliseconds wait) {
        std::unique_lock lock(state_->mutex);
        if (!state_->read.wait_for(lock, wait, [&] { return state_->done; })) {
            state_->late = true;
            return std::nullopt;
        }
        state_->fresh = false;
        return state_->latest;
    }

    // What the system said since it was last taken (none: nothing new).
    std::optional<mcpplibs::mpal::Preferences> take() {
        if (!state_->fresh.load(std::memory_order_acquire)) return std::nullopt;
        const std::scoped_lock lock(state_->mutex);
        state_->fresh = false;
        return state_->latest;
    }

    ~SystemPreferences() {
        bool done = false;
        {
            const std::scoped_lock lock(state_->mutex);
            state_->stopping = true;
            state_->wake = nullptr;
            if (state_->watch) state_->watch->stop();
            done = state_->done;
        }
        // Still reaching the bus (its connection, its reading): it ends by itself once it has, holding its own state.
        if (done) listener_.join();
        else listener_.detach();
    }

private:
    struct State {
        std::mutex                                 mutex;
        std::condition_variable                    read;
        bool                                       done = false;  // the first reading came, or could not be read
        bool                                       late = false;  // it came after the window opened: the loop is woken
        bool                                       stopping = false;
        std::optional<mcpplibs::mpal::Preferences> latest;
        std::atomic<bool>                          fresh{false};  // `latest` not taken yet
        std::function<void()>                      wake;
        mcpplibs::mpal::PreferenceWatch*           watch = nullptr;  // while it listens: stopped from the host
    };

    static void listen(const std::shared_ptr<State>& state) {
        auto watch = mcpplibs::mpal::PreferenceWatch::open();
        std::function<void()> wake;
        {
            const std::scoped_lock lock(state->mutex);
            state->done = true;
            if (state->stopping) return;
            if (watch) {
                state->latest = watch->now();
                state->fresh = true;
                state->watch = &*watch;
                if (state->late) wake = state->wake;
            } else {
                debug("desktop: the system's appearance is not read ({}): light, full motion", watch.error().text);
            }
        }
        state->read.notify_all();
        if (!watch) return;
        if (wake) wake();
        while (true) {
            auto changed = watch->next(std::chrono::hours(24));
            {
                const std::scoped_lock lock(state->mutex);
                if (state->stopping || !changed) {
                    if (!changed && !state->stopping) debug("desktop: the system's appearance is no longer heard ({})", changed.error().text);
                    state->watch = nullptr;
                    return;
                }
                if (!*changed) continue;
                state->latest = **changed;
                state->fresh = true;
                wake = state->wake;
            }
            if (wake) wake();
        }
    }

    std::shared_ptr<State> state_ = std::make_shared<State>();
    std::thread            listener_;
};

}  // namespace

// The process's side of the windows: what is one for all of them — the fonts, the system's appearance, the notifications,
// the loop's end — and the windows themselves.
struct Desktop::Impl {
    DesktopOptions                                 options;  // the first window's, and the process's
    std::unique_ptr<mlibs::text::FontCollection>   own_fonts;
    std::vector<std::unique_ptr<DesktopWindow>>    windows;  // in the order they were opened; the first is the main window, kept to the end
    WindowId                                       next_id = 1;
    std::function<void(DesktopWindow&)>            window_closed;
    // The system's appearance and motion as it says them (follow_system): SDL's (Windows, macOS) and the desktop portal's
    // (Linux, through mpal), applied to each window's runtime as each changes.
    std::unique_ptr<SystemPreferences>             system_preferences;
    std::optional<bool>                            sdl_dark;  // SDL's reading of the system's appearance
    mcpplibs::mpal::Preferences                    portal;    // the portal's
    // The system's notifications, opened when the first is shown (none: drawn instead).
    std::optional<std::unique_ptr<NativeNotices>>  notices;
    bool                                           quitting = false;
    int                                            exit_code = 0;

    // A window made, not yet opened: its runtime and tree, and its device begun where the GPU may draw it.
    DesktopWindow* make_window(DesktopOptions options, std::string name, std::optional<WindowId> parent, bool modal);

    // The fonts a window without its own uses: the defaults, loaded once.
    mlibs::text::FontCollection* fonts() {
        if (options.fonts) return options.fonts;
        if (!own_fonts) {
            mlibs::trace::Span span("start.fonts", "host");
            own_fonts = std::make_unique<mlibs::text::FontCollection>();
            if (auto r = own_fonts->add_defaults(); !r) warn("the default fonts did not load: {}", r.error());
        }
        return own_fonts.get();
    }
};

namespace {

// Whether a device can draw a see-through window here (SDL is brought up to say which system this is).
bool device_sees_through(const DesktopOptions& o) { return platform::start(o.video_driver).has_value() && platform::claims_see_through(); }

// Whether the window is made see-through: a frame of the interface's own with corners and a shadow (Linux; macOS and
// Windows keep the system's edge). Where a device may draw, the window is opaque and square unless the program asks for
// the corners, and then only where the device can draw them: the frame's look never takes the device away (D-187).
bool see_through(const DesktopOptions& o) {
    if (o.frame != DesktopOptions::Frame::framework) return false;
    if (o.renderer == DesktopOptions::Renderer::cpu || !mlibs::compose::process().get(gpu_slot))
        return o.renderer != DesktopOptions::Renderer::gpu;
    return o.transparent_frame && device_sees_through(o);
}

// Whether a device may come to draw this window: the program has the GPU path (or insists on it) and the window takes one.
bool may_draw_on_device(const DesktopOptions& o) {
    if (o.renderer == DesktopOptions::Renderer::gpu) return true;
    return o.renderer != DesktopOptions::Renderer::cpu && mlibs::compose::process().get(gpu_slot);
}

}  // namespace

struct DesktopWindow::Impl final : WindowHost {
    Desktop::Impl*                           host = nullptr;
    WindowId                                 id = 0;
    std::string                              name;     // empty: the first window
    std::optional<WindowId>                  parent;
    bool                                     modal = false;
    DesktopOptions                           options;  // the host's, with what this window says over it
    // The interface's window state, as `window()` answers while this window's interface runs: the thread's own for
    // the first window (a program with one is as it always was), a `Window` of its own for each other.
    omui::Window*                            ui_window = nullptr;
    std::unique_ptr<omui::Window>            own_ui_window;
    std::unique_ptr<Runtime>                 own_runtime;
    Runtime*                                 runtime = nullptr;  // own_runtime's, or the one adopted
    std::unique_ptr<semantic::Tree>          tree;
    std::unique_ptr<mrender::text::GlyphCache>     glyphs;
    agent::Served                            endpoint;  // through the agent surface's slot (agent::endpoint_slot)
    // Assistive technology's view of the tree (D-21).
    std::unique_ptr<accessibility::Mirror>   mirror;
    std::unique_ptr<accessibility::Adapter>  access;
    std::array<float, 8>                     access_bounds{};  // the window's place last told it (frame, content)
    platform::WindowPtr                      window;
    // Web pages in the system's own view over the window (D-141; macOS's WKWebView), gone before it.
    std::unique_ptr<web::Pages, void (*)(web::Pages*)> web_pages{nullptr, [](web::Pages*) {}};
    mrender::CpuFrame                         composed;  // the frame's entry (mrender.frame): the host composes nothing itself
    mrender::DamageTracker                    damage;     // what the next list changes
    mrender::raster::Surface                          frame;
    std::uint64_t                            shown = 0;   // the list hash on screen
    std::size_t                              frames_shown = 0;
    std::size_t                              failed_frames = 0;  // in a row: a stage failed, the last good frame kept on screen
    bool                                     ended = false;  // closed (and dissolved): the host lets it go at the turn's end
    bool                                     idle = false;  // the last frame wanted no other
    bool                                     showed = false;  // the last turn showed a frame (its present may have waited)
    FrameDemand                              demand;        // what the last frame said frames are wanted for (D-70)
    std::chrono::steady_clock::time_point    last_frame{};

    // The GPU path: a device that claimed the window, the renderer, and the
    // frame texture the swapchain shows.
    std::unique_ptr<mlibs::rhi::Device>             device;
    // The device being made on a thread of its own from the start (RC3.6): the driver's start overlaps the fonts,
    // the runtime and the window rather than following them; the window claimed when it is taken.
    std::unique_ptr<GpuMaking>                      making;
    // UI9: the CPU draws the first frames into the window's own framebuffer while the device is made; the device takes
    // over between frames once it is ready (its thread wakes the loop). The two paths are one contract (D-184): the
    // CPU's frame stays on screen until the list changes, and from then on the GPU draws.
    GpuDeviceOptions                                device_options;         // what the device is begun with
    bool                                            cpu_first = false;      // the CPU's first frames, the device begun after the first
    bool                                            taking_over = false;
    std::optional<std::chrono::steady_clock::time_point> ready_at;          // when the device was first seen ready
    bool                                            cpu_on_screen = false;  // taken over: the CPU's frame still shown
    // UI10: what the CPU's frames cost — the last one drawn and shown (render and present), and whether each of the
    // last ten in motion took more than half the display's interval — and whether the window needs its device.
    double                                          cpu_frame_ms = 0;
    double                                          device_ms = -1;  // the last frame's on the device, where it is measured
    std::span<const mrender::RowSpan>               changed_rows;  // the last update's bands (the tracker's, until its next)
    std::array<bool, 10>                            over_budget{};
    std::size_t                                     motion_frames = 0;
    bool                                            device_needed = false;
    std::unique_ptr<GpuRenderer>                    gpu;
    mlibs::rhi::Texture                             gpu_frame;
    std::size_t                                     devices_lost = 0;  // how many times the device was lost and made again
    std::array<std::chrono::steady_clock::time_point, 3> lost_at{};    // the last three
    std::uint32_t                            gpu_w = 0, gpu_h = 0;
    std::unique_ptr<GpuEffects>                       effects;  // the GPU path's (gpu_slot)
    // GP5: the device handed back at rest (DesktopOptions::device_rest).
    std::chrono::steady_clock::time_point    stirred{};        // the last turn it was not at rest
    std::chrono::steady_clock::time_point    changed_at{};     // the last change shown
    std::chrono::steady_clock::time_point    released_at{};    // the device last handed back
    double                                   rest = 0;         // seconds of rest before the device goes
    bool                                     handed_back = false;  // handed back, and not begun again since
    std::uint64_t                            kept_for = 0;     // the picture the CPU was too slow to take over
    bool                                     resend = false;   // the framebuffer is not whole: sent again at the next turn
    std::vector<std::unique_ptr<GpuEnding>>  endings;          // devices handed back, ending on their own threads

    // What the program asked of motion, before the system's (the host reads the system's: follow_system).
    bool                                     program_reduce_motion = false;

    // The system's reading in the runtime: a dark appearance where SDL or the portal says so (SDL first: the
    // system's own interface), else light; less motion where the program asked for it or the portal says so (where
    // the portal says nothing of motion, the program's choice stands untouched).
    void prefer() {
        const bool dark = host->sdl_dark ? *host->sdl_dark : host->portal.dark.value_or(false);
        const bool reduce = host->portal.reduce_motion ? program_reduce_motion || *host->portal.reduce_motion : runtime->reduce_motion();
        if (dark != runtime->dark_preferred() || reduce != runtime->reduce_motion())
            debug("desktop: the system prefers a {} appearance{}", dark ? "dark" : "light", reduce ? ", and less motion" : "");
        runtime->set_dark_preferred(dark);
        runtime->set_reduce_motion(reduce);
    }

    // The window as a window (D-75): who draws its frame, and its close.
    bool                                     framework = false;
    bool                                     close_requested = false;
    bool                                     holds_sdl = false;  // it brought SDL up for its device: held until it ends
    std::optional<std::chrono::steady_clock::time_point> closed_at;  // closed, dissolving until then

    bool framework_drawn() const noexcept override { return framework; }
    bool controls_at_start() const noexcept override { return mcpplibs::os::is_macos; }
    bool system_edge() const noexcept override { return mcpplibs::os::is_macos || mcpplibs::os::is_windows; }
    bool show_menu(Point at) override { return window && platform::window_menu(*window, at); }
    void set_shadow_reach(float reach) override {
        if (window) platform::shadow_reach(*window, reach);
    }
    void set_maximize_button(Rect at) override {
        if (window) platform::maximize_button(*window, at);
    }
    void minimize() override {
        if (window) platform::minimize(*window);
    }
    void toggle_maximize() override {
        if (window) platform::toggle_maximize(*window);
    }
    void set_fullscreen(bool on) override {
        if (window) platform::set_fullscreen(*window, on);
    }
    void request_close() override {
        close_requested = true;
        platform::wake();
    }
    bool pass_through(bool on) override { return window && platform::pass_through(*window, on); }
    bool set_framework_drawn(bool on) override {
        if (!window) return false;
        if (on == framework) return true;
        framework = on;
        platform::set_framed(*window, !on);
        hit_test();
        window_state();
        return true;
    }

    // The system asks what lies under a point of a frameless window.
    void hit_test() {
        if (!window) return;
        if (!framework) {
            (void)platform::set_hit_test(*window, {});
            return;
        }
        if (!platform::set_hit_test(*window, [this](Point p) { return window_area_at(*runtime, p, runtime->size()); }))
            debug("this system does not ask a frameless window what lies under the pointer: it cannot be moved or resized by its frame");
    }

    // What the system says of the window, for the interface.
    void window_state() {
        if (!window) return;
        ui_window->set_transparent(framework && platform::transparent(*window));
        ui_window->set_state(platform::state(*window));
        tile_state();
    }

    void tile_state() {
        if (window) ui_window->set_tiled(framework && platform::tiled(*window));
    }

    // Closed at once, and gone when the dissolve ends: input from now on is
    // not the application's (it goes to what is beneath, where the system
    // can send it there), and the agent's requests see a closing window.
    // Until the first frame (`DesktopOptions::launch_picture`): what the window showed last, else its theme's ground.
    void show_launch() {
        if (gpu || !platform::take_framebuffer(*window)) return;
        const mlibs::trace::Span span("start.launch_picture", "host");
        const float scale = runtime->scale();
        const int width = static_cast<int>(std::lround(runtime->size().width * scale)), height = static_cast<int>(std::lround(runtime->size().height * scale));
        if (width <= 0 || height <= 0) return;
        if (!options.launch_picture.empty())
            if (const auto kept = mcpplibs::os::fs::read(options.launch_picture))
                if (const auto picture = mrender::raster::unpacked(*kept); picture && picture->width() == width && picture->height() == height)
                    return platform::present(*window, *picture);
        // A see-through window shows nothing until its first frame: what it leaves clear is not the theme's ground.
        if (framework && platform::transparent(*window)) return;
        const Color ground = runtime->theme().color("background", options.background);
        mrender::raster::Surface empty(width, height);
        empty.clear(mrender::raster::premultiply(ground));
        platform::present(*window, empty);
    }
    void keep_launch() {
        if (options.launch_picture.empty() || frames_shown == 0) return;
        const auto shown = pixels();
        if (!shown) return;
        std::error_code error;
        std::filesystem::create_directories(options.launch_picture.parent_path(), error);
        static_cast<void>(mcpplibs::os::fs::write_atomic(options.launch_picture, mrender::raster::packed(*shown)));
    }

    void begin_close() {
        if (closed_at) return;
        keep_launch();
        const double d = options.close_dissolve;
        if (!framework || d <= 0 || runtime->reduce_motion()) {
            ended = true;
            return;
        }
        ui_window->set_closing(true);
        (void)pass_through(true);
        runtime->set(runtime->root(), "pixel_effect", Value{}.set("name", "dissolve").set("duration", d));
        closed_at = std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(d));
    }

    // A device for the window, when the options and the machine say the GPU
    // draws: none for a software rasteriser unless the GPU is insisted on.
    std::expected<void, ViewFailure> open_gpu() {
        using R = DesktopOptions::Renderer;
        if (options.renderer == R::cpu) return {};
        // The GPU path is a provider's (gpu_slot): a program built without it draws with the CPU, as on a machine
        // with no GPU — unless the GPU was insisted on, which is refused saying how to have it.
        const GpuService* service = mlibs::compose::process().get(gpu_slot);
        if (!service) {
            if (options.renderer == R::gpu) return std::unexpected(ViewFailure{ViewError::device_failed, mlibs::compose::process().missing(gpu_slot.info).message});
            return {};
        }
        GpuDeviceOptions o;
        o.window = platform::window_id(*window);
        o.vsync = options.vsync;
        o.vulkan_library = options.vulkan_library;
        o.hardware_only = options.renderer == R::automatic;
        const bool made_early = making != nullptr;
        std::optional<mlibs::trace::Span> waited{std::in_place, made_early ? "start.device.wait" : "start.device", "host"};
        auto made = made_early ? making->get() : service->create(o);
        std::unique_ptr<GpuRenderer> early = made_early && made ? making->renderer() : nullptr;  // made on its thread
        making.reset();
        waited.reset();
        // Made before the window: claimed now (a software device is let go below, unclaimed, when the CPU is faster).
        if (made && made_early && !((*made)->caps().software && options.renderer == R::automatic)) {
            if (auto claimed = service->claim(**made, o.window, o.vsync); !claimed) made = std::unexpected(claimed.error());
        }
        if (!made) {
            if (options.renderer == R::gpu) return std::unexpected(ViewFailure{ViewError::device_failed, std::format("no GPU device for the window: {}", made.error().message)});
            return {};
        }
        if ((*made)->caps().software && options.renderer == R::automatic) return {};  // the CPU renderer is faster
        std::optional<mlibs::trace::Span> renderer{std::in_place, "start.renderer", "host"};
        auto r = early ? mlibs::rhi::Result<std::unique_ptr<GpuRenderer>>(std::move(early)) : service->renderer(**made);
        renderer.reset();
        if (!r) {
            if (options.renderer == R::gpu) return std::unexpected(ViewFailure{ViewError::device_failed, std::format("the GPU renderer: {}", r.error().message)});
            return {};
        }
        device = std::move(*made);
        gpu = std::move(*r);
        if (runtime) runtime->set_on_device(true), runtime->set_device(device.get());  // content as lists where it may be (a canvas's `content: auto`); worlds drawn on it
        return {};
    }

    // UI9: the device made while the CPU drew the first frames, taken over between frames once it is ready (its thread
    // woke the loop): the window claimed — then its framebuffer let go —, the renderer its thread made. What is on
    // screen is the CPU's frame of the same list, the same picture by the one contract (D-184): nothing is drawn again
    // until the list changes. No device, a software one (the CPU renderer is faster), or a window the device cannot
    // claim: the CPU goes on drawing, as it would have without a GPU.
    // The claim holds the loop: SDL syncs the window with its manager and the driver makes the swapchain (75 ms on an
    // RTX 4080 under X11). So it is taken at rest — the loop asleep, no input come and nothing moved for half a second:
    // a hand between two presses, a page filling in, is no rest — or, where something keeps moving, a second after the
    // device is ready: one pause in place of CPU frames that go on.
    void take_over(bool at_rest) {
        if (!taking_over || !making || !making->ready()) return;
        const auto now = std::chrono::steady_clock::now();
        if (!ready_at) ready_at = now;
        const bool rested = at_rest && now - std::max(stirred, changed_at) >= std::chrono::milliseconds(500);
        if (!rested && (at_rest || now - *ready_at < std::chrono::seconds(1))) return;
        taking_over = false;
        mlibs::trace::Span span("takeover", "host");
        const GpuService* service = mlibs::compose::process().get(gpu_slot);
        auto made = making->get();
        std::unique_ptr<GpuRenderer> early = made ? making->renderer() : nullptr;
        making.reset();
        if (!made) {
            info("no GPU device ({}): the CPU draws", made.error().message);
            return;
        }
        const auto let_go = [&] { early.reset(); };  // the renderer before its device
        if ((*made)->caps().software) return let_go();  // automatic: the CPU renderer is faster
        std::optional<mlibs::trace::Span> claiming{std::in_place, "takeover.claim", "host"};
        if (auto claimed = service->claim(**made, platform::window_id(*window), options.vsync); !claimed) {
            info("the GPU device does not take the window ({}): the CPU draws", claimed.error().message);
            return let_go();
        }
        claiming.reset();
        auto r = early ? mlibs::rhi::Result<std::unique_ptr<GpuRenderer>>(std::move(early)) : service->renderer(**made);
        if (!r) {
            warn("the GPU renderer: {}; the CPU draws", r.error().message);
            return;
        }
        platform::release_framebuffer(*window);
        device = std::move(*made);
        gpu = std::move(*r);
        // What is on screen — the CPU's frame of the list — becomes the device's frame texture: captures read it there,
        // and the CPU's side goes (its surface, its renderer's caches): at rest the window holds the device's alone.
        if (frame.width() > 0) {
            mlibs::trace::Span adopting("takeover.adopt", "host");
            if (adopt_cpu_frame()) {
                frame = mrender::raster::Surface();
                composed = mrender::CpuFrame();
                damage = mrender::DamageTracker();
            } else {
                cpu_on_screen = true;
            }
        }
        runtime->set_on_device(true);
        runtime->set_device(device.get());
        tell_renderer();
        stirred = std::chrono::steady_clock::now();
        debug("the GPU took over from the CPU after {} frames", frames_shown);
    }

    // The frame texture the swapchain is shown from, at this size (made again when the size changes).
    bool frame_texture(std::uint32_t width, std::uint32_t height) {
        if (gpu_frame && width == gpu_w && height == gpu_h) return true;
        if (gpu_frame) device->destroy(gpu_frame);
        gpu_frame = {};
        gpu_w = gpu_h = 0;
        auto made = device->create(mlibs::rhi::TextureDesc{mlibs::rhi::Format::rgba8_unorm, width, height,
                                                           mlibs::rhi::TextureUsage::color_target | mlibs::rhi::TextureUsage::sampled, "host.frame"});
        if (!made) {
            warn("the frame texture: {}", made.error().message);
            return false;
        }
        gpu_frame = *made;
        gpu_w = width;
        gpu_h = height;
        return true;
    }

    // The CPU's frame on screen, sent to the device's frame texture as it is (the same premultiplied bytes): the frame
    // shown is the device's from now on, with nothing drawn again. In bands of about 256 KB, each waited for: the
    // device's staging buffer is written that much and no more (the whole frame at once would leave all of its pages
    // written for as long as the window lives — 1.9 MB at 800 × 600, 7.8 at 1896 × 1030).
    bool adopt_cpu_frame() {
        const auto width = static_cast<std::uint32_t>(frame.width()), height = static_cast<std::uint32_t>(frame.height());
        if (!frame_texture(width, height)) return false;
        const std::uint32_t band = std::max<std::uint32_t>(1, (256u << 10) / (width * 4));
        const auto bytes = std::as_bytes(frame.pixels());
        for (std::uint32_t top = 0; top < height; top += band) {
            const std::uint32_t rows = std::min(band, height - top);
            mlibs::rhi::CommandList sent;
            sent.upload_borrowed(gpu_frame, mlibs::rhi::Region{0, top, width, rows},
                                 bytes.subspan(static_cast<std::size_t>(top) * width * 4, static_cast<std::size_t>(rows) * width * 4));
            auto submitted = device->submit(sent);
            if (!submitted || !device->wait(*submitted)) {
                warn("the CPU's frame did not reach the device: the GPU draws from the next change");
                return false;
            }
        }
        return true;
    }

    // Who draws, as the runtime and its tools see it: the renderer's name and the machine's tier (performance tiers
    // §1: a discrete GPU T4, integrated graphics T3, the CPU drawing T2).
    void tell_renderer() {
        runtime->set_renderer(gpu ? std::string(mlibs::rhi::name(device->caps().backend)) : std::string("cpu"));
        mlibs::pipeline::Tier tier = mlibs::pipeline::Tier::t2;
        std::string why = "the CPU draws";
        if (gpu) {
            const std::string name = device->caps().device;
            const bool integrated = std::ranges::any_of(std::array<std::string_view, 6>{"Intel", "UHD", "Iris", "Mali", "Adreno", "Vega"},
                                                        [&](std::string_view s) { return name.find(s) != std::string::npos; });
            tier = integrated ? mlibs::pipeline::Tier::t3 : mlibs::pipeline::Tier::t4;
            why = std::format("{}: {}", integrated ? "integrated graphics" : "a GPU", name);
        }
        runtime->set_device_tier(tier, std::move(why));
    }

    // The device let go: what the components made on it first (`Runtime::set_device`: each is told), then the host's, then
    // the device. A component that made something there and says nothing of `device_leaves` would later destroy it on a
    // device that is gone: the device is then kept to the program's end, and who wrote the component is told.
    void drop_device() {
        if (runtime) runtime->set_device(nullptr);
        making.reset();  // one still being made: waited for, then let go
        if (device && gpu_frame) device->destroy(gpu_frame);
        gpu_frame = {};
        gpu_w = gpu_h = 0;
        if (device) shown_pictures.release(*device);
        gpu.reset();
        if (device && device->live() > 0) {
            // Ended as a rested window's is: it says what is left, and keeps the device — without the window, whose changes
            // would be told by its address, the next window's perhaps.
            if (const GpuService* service = mlibs::compose::process().get(gpu_slot)) endings.push_back(service->end(std::move(device), nullptr));
            else static_cast<void>(device.release());
        }
        device.reset();
    }

    // The device lost (a driver reset, a resume from sleep, a GPU taken away): what was made on it is gone with it, and
    // another is made. Where the window keeps a framebuffer the CPU draws the very next frame and the new device takes
    // over at rest, as the first did; elsewhere, and where the GPU is insisted on, the new one is made here. Lost three
    // times in a minute, the machine's GPU is not to be drawn with: the CPU goes on, or — where it may not — the
    // application ends once, saying why (exit code 3).
    void lost(std::string_view where, std::string_view why) {
        if (host->quitting) return;
        ++devices_lost;
        const auto now = std::chrono::steady_clock::now();
        std::ranges::rotate(lost_at, lost_at.begin() + 1);
        lost_at.back() = now;
        const bool again = lost_at.front() == std::chrono::steady_clock::time_point{} || now - lost_at.front() > std::chrono::minutes(1);
        warn("{}: the GPU device was lost ({}); {}", where, why, again ? "another is made" : "three times in a minute: no other is made");
        drop_device();
        shown = 0;
        handed_back = false;
        cpu_on_screen = false;
        ready_at.reset();
        if (cpu_first && platform::take_framebuffer(*window)) {
            damage = mrender::DamageTracker();
            taking_over = device_needed = again;
            runtime->set_on_device(false);
        } else if (const auto made = again ? open_gpu() : std::expected<void, ViewFailure>{}; !gpu) {
            error("{}: the GPU device was lost and cannot be made again ({}); the application ends — start it again", where,
                  made ? std::string("lost three times in a minute") : std::format("{}", made.error()));
            host->quitting = true;
            host->exit_code = 3;
            return;
        }
        tell_renderer();
        runtime->request_frame();
    }

    // The frame as shown, read back (the GPU's texture, or the CPU's surface).
    std::expected<mrender::raster::Surface, ViewFailure> pixels() {
        if (!gpu || cpu_on_screen) {
            if (frame.width() <= 0) return std::unexpected(ViewFailure{ViewError::nothing_shown});
            return frame;
        }
        if (!gpu_frame) return std::unexpected(ViewFailure{ViewError::nothing_shown});
        auto bytes = device->read(gpu_frame, mlibs::rhi::Region{0, 0, gpu_w, gpu_h});
        if (!bytes) return std::unexpected(ViewFailure{ViewError::capture_failed, bytes.error().message});
        mrender::raster::Surface out(static_cast<int>(gpu_w), static_cast<int>(gpu_h));
        std::memcpy(out.pixels().data(), bytes->data(), bytes->size());
        return out;
    }

    // Whether an agent waits on frames of this window: input of its queued or unanswered. (A `wait` watched waits for a
    // change, which brings its own frame, or for its time: the window rests meanwhile.)
    [[nodiscard]] bool owes() const { return endpoint && endpoint.queued() > 0; }

    // GP5: whether the window may hand its device back once it has rested (DesktopOptions::device_rest says which may).
    [[nodiscard]] bool may_release() {
        return options.device_rest > 0 && cpu_first && gpu && !taking_over && !closed_at && shown != kept_for && window &&
               !platform::transparent(*window) && !runtime->has_device_pictures();
    }

    // GP5: the device handed back, the window left as it is. The CPU draws the list once first, as its frames after the
    // rest will: that says what they cost — more than two of the display's refreshes and the device stays, for this
    // picture — and tells the damage tracker what is on screen, so the next change draws the rows it touches. The
    // picture itself is the device's, read back into the CPU's frame and shown in the window's own framebuffer.
    // A person who acts meanwhile is not kept waiting: the drawing and the reading are in slices of a few ms with a
    // look for input between them — what comes before the device goes leaves it where it is, for another rest —, the
    // device itself is destroyed on a thread of its own, and only the window's letting go stays on this one.
    void release_at_rest(double display_hz) {
        stirred = std::chrono::steady_clock::now();  // whatever follows, not asked again before another rest
        const GpuService* service = mlibs::compose::process().get(gpu_slot);
        const mrender::DisplayList& list = runtime->display_list();
        if (!service || mrender::frame_key(list, runtime->images()) != shown) return;  // not yet what is on screen
        const float scale = runtime->scale();
        const int width = static_cast<int>(std::lround(runtime->size().width * scale));
        const int height = static_cast<int>(std::lround(runtime->size().height * scale));
        constexpr int slice = 128;  // rows: a few ms of the CPU's drawing, the device's reading or the framebuffer's sending
        const auto waiting = [this] { return platform::input_waiting() || runtime->queue().approximate_size() > 0; };
        const auto bands = [height](auto&& each) {
            for (int top = 0; top < height; top += slice)
                if (!each(mrender::RowSpan{top, std::min(height, top + slice)})) return false;
            return true;
        };
        mlibs::trace::Span span("device.release", "host");
        mrender::raster::Surface drawn(width, height);
        mrender::DamageTracker tracked;
        const mrender::Resources resources{&runtime->images(), glyphs.get()};
        static_cast<void>(tracked.update(list, width, height, scale, resources));
        std::chrono::steady_clock::duration drawing{};
        const bool tried = bands([&](mrender::RowSpan band) {
            if (waiting()) return false;
            mlibs::trace::Span part("device.release.draw", "host");
            const auto from = std::chrono::steady_clock::now();
            draw_rows(list, scale, drawn, std::span(&band, 1), false);
            drawing += std::chrono::steady_clock::now() - from;
            return true;
        });
        if (!tried) return;
        const double ms = std::chrono::duration<double, std::milli>(drawing).count();
        const double refresh = 1000.0 / (display_hz > 0 ? display_hz : 60.0);
        if (ms > 2 * refresh) {
            kept_for = shown;
            debug("desktop: the window keeps its GPU device at rest: the CPU takes {:.1f} ms for its frame", ms);
            return;
        }
        mrender::raster::Surface seen;
        if (cpu_on_screen) {
            seen = frame;
        } else {
            if (!gpu_frame || gpu_w != static_cast<std::uint32_t>(width) || gpu_h != static_cast<std::uint32_t>(height)) return;
            seen = mrender::raster::Surface(width, height);
            const bool read = bands([&](mrender::RowSpan band) {
                if (waiting()) return false;
                mlibs::trace::Span part("device.release.read", "host");
                auto bytes = device->read(gpu_frame, mlibs::rhi::Region{0, static_cast<std::uint32_t>(band.top), gpu_w,
                                                                        static_cast<std::uint32_t>(band.bottom - band.top)});
                if (bytes) std::memcpy(seen.row(band.top), bytes->data(), bytes->size());
                return bytes.has_value();
            });
            if (!read) return;
        }
        if (seen.width() != width || seen.height() != height || waiting()) return;
        // From here on the device goes.
        {
            mlibs::trace::Span part("device.release.drop", "host");
            runtime->set_device(nullptr);
            if (gpu_frame) device->destroy(gpu_frame);
            gpu_frame = {};
            gpu_w = gpu_h = 0;
            shown_pictures.release(*device);
            endings.push_back(service->end(std::move(device), std::move(gpu)));
        }
        if (!platform::take_framebuffer(*window)) {
            warn("the window's framebuffer cannot be had again: the GPU device is made again");
            shown = 0;
            if (const auto made = open_gpu(); !made) error("no GPU device for the window: {}", made.error());
            return;
        }
        frame = std::move(seen);
        damage = std::move(tracked);
        // The same picture the window has: what input interrupts is sent with the next turn.
        resend = !bands([&](mrender::RowSpan band) {
            mlibs::trace::Span part("device.release.present", "host");
            platform::present_band(*window, frame, band);
            return band.bottom == height || !waiting();
        });
        runtime->set_renderer("cpu");  // the interface draws what it drew: lists stay lists, the machine's tier stays
        cpu_frame_ms = ms;
        cpu_on_screen = false;
        taking_over = true;
        handed_back = true;
        device_needed = false;
        ready_at.reset();
        over_budget = {};
        motion_frames = 0;
        released_at = stirred;
        mlibs::trace::mark("device.released", "host");
        debug("desktop: the window handed its GPU device back after {:.1f} s at rest", rest);
    }

    // The devices that have ended: SDL's video given back here, and what a component left made on one said.
    void finish_endings(bool all) {
        std::erase_if(endings, [&](const std::unique_ptr<GpuEnding>& ending) {
            if (!all && !ending->done()) return false;
            if (const std::size_t left = ending->finish(); left > 0)
                warn("{} things are still made on a device let go: a component destroys what it made there in device_leaves()", left);
            return true;
        });
    }

    // UI10: whether the frame just shown by the CPU says the window needs its device. A frame in motion has half the
    // display's interval (4.2 ms at 120 Hz) for the CPU to draw and show it: D-187 holds the whole frame to the
    // interval, the rest is the runtime's own work. Three of the last ten frames in motion above that: the device is
    // begun. A window of a megapixel or more begins it with its first frame at that size (its full redraws alone
    // are above the budget: below). No single frame decides it: a first frame is mostly what is done once (glyphs
    // rasterised, the framebuffer made, the display's first round trips), and one sample of it is the machine's
    // load as much as the window's. A window at rest, or one whose changes are small, never needs it.
    void weigh_cpu_frame(bool in_motion, double display_hz) {
        if (device_needed) return;
        if (handed_back) {  // GP5: after a rest only motion asks for the device again, by the rules below
            if (!in_motion) return;
            if (options.device_when == DesktopOptions::DeviceWhen::first_frame) return need_device("it moves again");
        }
        const double budget = 0.5 * 1000.0 / (display_hz > 0 ? display_hz : 60.0);
        // A window of a megapixel or more sends 4 MB and more to the display with every full redraw (a scroll, a resize,
        // a page): 4.4–18.9 ms for 7.8 MB on this machine's X server, more than a 120 Hz frame's whole budget. Its
        // device is begun with its first frame at that size, so that its takeover comes at its first rest, not in its
        // first scroll.
        if (static_cast<double>(frame.width()) * static_cast<double>(frame.height()) >= 1.0e6)
            return need_device(std::format("the window is {} x {}: every full redraw sends {:.1f} MB", frame.width(), frame.height(),
                                           static_cast<double>(frame.width()) * frame.height() * 4 / 1.0e6));
        if (frames_shown == 1 || !in_motion) return;  // the first frame is the window's, not its motion's
        over_budget[motion_frames++ % over_budget.size()] = cpu_frame_ms > budget;
        if (std::ranges::count(over_budget, true) >= 3)
            need_device(std::format("three of its last ten frames in motion took the CPU more than {:.1f} ms (the last {:.1f})", budget, cpu_frame_ms));
    }

    // Once a window: a fact an agent reads among the recent records (ui.logs), not only in a debug log.
    void need_device(std::string why) {
        device_needed = true;
        mlibs::trace::mark("device.needed", "host");
        info("desktop: the window begins its GPU device: {}", why);
    }

    void show() {
        const mrender::DisplayList& list = runtime->display_list();
        const std::uint64_t h = mrender::frame_key(list, runtime->images());  // an image changed in place draws anew
        const float scale = runtime->scale();
        const int w = static_cast<int>(std::lround(runtime->size().width * scale));
        const int hgt = static_cast<int>(std::lround(runtime->size().height * scale));
        if (gpu) {
            show_gpu(list, h, scale, w, hgt);
            return;
        }
        if (h == shown && frame.width() == w && frame.height() == hgt) {
            if (std::exchange(resend, false)) platform::present(*window, frame);
            return;
        }
        resend = false;
        const auto drawing = std::chrono::steady_clock::now();
        if (frame.width() != w || frame.height() != hgt) frame = mrender::raster::Surface(w, hgt);
        {
            mlibs::trace::Span span("render", "host");
            // In bands at once — but not the first frames of a window the device takes over (UI9): the pool's threads
            // would stay for frames the CPU no longer draws.
            changed_rows = draw_cpu(list, scale, frame, damage, options.parallel_raster && !taking_over);
        }
        {
            mlibs::trace::Span span("present", "host");
            // The bands that changed, which is all the window's own framebuffer is sent (UI10: a small change costs
            // the CPU little, however large the window); every row the first time and after a resize.
            platform::present(*window, frame, damage.full() ? std::nullopt : std::optional(changed_rows));
        }
        shown = h;
        ++frames_shown;
        cpu_frame_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - drawing).count();
    }

    // The list drawn on the CPU into `into`: only the rows `tracked` says it can change, the same bytes as a full
    // render (all of them the first time). Answers those rows.
    std::span<const mrender::RowSpan> draw_cpu(const mrender::DisplayList& list, float scale, mrender::raster::Surface& into,
                                               mrender::DamageTracker& tracked, bool parallel) {
        const mrender::Resources resources{&runtime->images(), glyphs.get()};
        const auto rows = tracked.update(list, into.width(), into.height(), scale, resources);
        draw_rows(list, scale, into, rows, parallel);
        return rows;
    }
    void draw_rows(const mrender::DisplayList& list, float scale, mrender::raster::Surface& into, std::span<const mrender::RowSpan> rows, bool parallel) {
        const mrender::Resources resources{&runtime->images(), glyphs.get()};
        const mrender::FrameLayer ui_layer{.name = "ui", .list = &list, .resources = resources, .scale = scale};
        mrender::FrameOptions how;
        how.background = options.background;
        how.rows = rows;
        if (parallel) how.parallel = &raster_parallel();
        how.external = [this](std::uint64_t number) { return runtime->picture(number); };  // a world in a viewport
        if (!rows.empty()) (void)composed.render({&ui_layer, 1}, into, how);
    }

    // A picture a component shows from elsewhere (Services::add_picture: a world in a viewport), as a texture of
    // this device: its pixels sent when the number it is drawn by changes, kept until it is another size.
    ShownPictures shown_pictures;  // the viewports' pictures as textures on the device
    std::optional<mlibs::rhi::Texture> shown_texture(std::uint64_t number) {
        auto texture = shown_pictures.texture(*runtime, *device, number);
        if (!shown_pictures.failed().empty()) warn("{}", shown_pictures.failed());
        return texture;
    }

    void show_gpu(const mrender::DisplayList& list, std::uint64_t h, float scale, int w, int hgt) {
        if (w <= 0 || hgt <= 0) return;
        const auto uw = static_cast<std::uint32_t>(w), uh = static_cast<std::uint32_t>(hgt);
        if (h == shown && uw == gpu_w && uh == gpu_h) return;
        if (cpu_on_screen && h == shown && frame.width() == w && frame.height() == hgt) return;  // the CPU's frame of this list (UI9)
        if (!frame_texture(uw, uh)) return;
        {
            mlibs::trace::Span span("render", "host");
            const mrender::Resources resources{&runtime->images(), glyphs.get()};
            const mrender::FrameLayer ui_layer{.name = "ui", .list = &list, .resources = resources, .scale = scale};
            mrender::GpuFrameOptions how;
            how.background = options.background;
            how.external = [this](std::uint64_t number) { return shown_texture(number); };
            how.glyph_masks = mrender::glyph_masks_a_live_frame;  // a window's frames: text is its outlines', in motion and at rest
            auto r = gpu->render({&ui_layer, 1}, gpu_frame, uw, uh, how);
            if (r && options.time_device) {
                const auto submitted = std::chrono::steady_clock::now();
                static_cast<void>(device->wait_idle());
                device_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - submitted).count();
            }
            if (!r) {
                if (r.error().code == mlibs::rhi::Errc::device_lost) return lost("the GPU renderer", r.error().message);
                warn("the GPU renderer: {}", r.error().message);
                return;
            }
        }
        mlibs::trace::Span span("present", "host");
        auto p = device->present(gpu_frame);
        if (!p) {
            if (p.error().code == mlibs::rhi::Errc::device_lost) return lost("present", p.error().message);
            warn("present: {}", p.error().message);
        }
        shown = h;
        ++frames_shown;
        if (cpu_on_screen) {
            cpu_on_screen = false;
            frame = mrender::raster::Surface();  // the CPU's frame is no longer what is shown
        }
    }

    // Effects whose files changed, loaded again; the next frame redrawn.
    void reload_effects() {
        if (!effects) return;
        const GpuEffects::Reloaded again = effects->reload();
        for (const std::string& line : again.reloaded) info("{}", line);
        for (const std::string& line : again.problems) warn("{}", line);
        if (!again.reloaded.empty()) shown = 0;
    }

    // The name its agent endpoint is found by: the application's (or the one it was given) for the first window, that and
    // the window's for the others: `<app>.<name>`.
    [[nodiscard]] std::string endpoint_name() const {
        const std::string& first = options.agent_name.empty() ? options.app : options.agent_name;
        return name.empty() ? first : first + "." + name;
    }

    // The system's window and everything that draws into it let go; the interface stays (the first window's object
    // does, until the host ends: what a program reads after its window closed is still there).
    void release_window() {
        if (ui_window->host() == this) ui_window->detach();
        if (endpoint) endpoint.stop();
        // The adapter lets go of the window before the window goes.
        access.reset();
        mirror.reset();
        drop_device();  // before the window it claimed
        finish_endings(true);  // before SDL is let go
        window.reset();
        // SDL brought up for a device: its hold given back (and SDL let go when no window and no other host keeps it).
        if (holds_sdl) platform::release();
        holds_sdl = false;
    }
};



// ── the host ────────────────────────────────────────────────────────────

DesktopWindow* Desktop::Impl::make_window(DesktopOptions given, std::string name, std::optional<WindowId> parent, bool modal) {
    auto made = std::make_unique<DesktopWindow::Impl>();
    DesktopWindow::Impl& d = *made;
    d.host = this;
    d.id = next_id++;
    d.name = std::move(name);
    d.parent = parent;
    d.modal = modal;
    d.options = std::move(given);
    d.ui_window = windows.empty() ? &omui::window() : (d.own_ui_window = std::make_unique<omui::Window>()).get();
    // When the GPU may draw, SDL is brought up here and the device is made on a thread of its own. A window that
    // waits for it (the GPU insisted on, effects, a window with no framebuffer of its own) begins it at once, so the
    // driver's start overlaps the fonts, the runtime and the window (RC3.6). A window whose first frames the CPU draws
    // (UI9) begins it once the first frame is shown: the driver's start — its libraries read and loaded, the device
    // made — is then wholly off the first frame's path, cold or warm. Where SDL cannot start, the window's opening
    // says so. The start's parts as spans (a run's --profile): where a cold start's time goes before the first frame.
    std::optional<mlibs::trace::Span> sdl{std::in_place, "start.sdl", "host"};
    if (const GpuService* service = mlibs::compose::process().get(gpu_slot);
        service && may_draw_on_device(d.options) && platform::start(d.options.video_driver)) {
        d.device_options.vulkan_library = d.options.vulkan_library;
        d.device_options.hardware_only = d.options.renderer == DesktopOptions::Renderer::automatic;
        d.device_options.video_driver = d.options.video_driver;
        d.device_options.made = [] { platform::wake(); };  // a loop asleep with the CPU's frame on screen takes the device (UI9)
        platform::hold();  // no other host's end, and no last window closing, quits SDL under this making
        d.holds_sdl = true;
        d.cpu_first = d.options.renderer == DesktopOptions::Renderer::automatic && d.options.effects.empty() && d.options.render_driver.empty() &&
                      platform::own_framebuffer();
        if (!d.cpu_first) d.making = service->begin(d.device_options);
    }
    sdl.reset();
    if (d.options.runtime) {
        // A runtime the caller made (a script binding's, which existed first):
        // the window shows it, on the interactive clock.
        d.runtime = d.options.runtime;
        d.runtime->clock() = hanim::Clock::interactive();
        d.runtime->resize(d.options.size, d.runtime->scale());
        d.tree = std::make_unique<semantic::Tree>(*d.runtime);
        d.glyphs = std::make_unique<mrender::text::GlyphCache>(d.runtime->fonts());
    } else {
        mlibs::text::FontCollection* font_set = d.options.fonts ? d.options.fonts : fonts();
        mlibs::trace::Span span("start.runtime", "host");
        RuntimeOptions ro;
        ro.theme = d.options.theme;
        ro.fonts = font_set;
        ro.clock = hanim::Clock::interactive();
        ro.size = d.options.size;
        ro.reduce_motion = d.options.reduce_motion;
        ro.reduce_transparency = d.options.reduce_transparency;
        d.own_runtime = std::make_unique<Runtime>(std::move(ro));
        d.runtime = d.own_runtime.get();
        d.tree = std::make_unique<semantic::Tree>(*d.runtime);
        d.glyphs = std::make_unique<mrender::text::GlyphCache>(*font_set);
    }
    windows.push_back(std::unique_ptr<DesktopWindow>(new DesktopWindow(std::move(made))));
    return windows.back().get();
}

Desktop::Desktop(DesktopOptions options) : impl_(std::make_unique<Impl>()) {
    Impl& h = *impl_;
    h.options = options;
    install_drawing();  // what its renderers draw, where the program installed none (as the headless host does)
    // The system's appearance read from now, beside everything that follows (the window opening takes it).
    if (h.options.follow_system) h.system_preferences = SystemPreferences::start([] { platform::wake(); });
    // The interface answers as the platform it runs on does (D6): Command for shortcuts, a scroll's
    // edges, when a right button asks for a context menu.
    if constexpr (mcpplibs::os::is_macos) set_platform(Platform::macos);
    else if constexpr (mcpplibs::os::is_windows) set_platform(Platform::windows);
    else set_platform(Platform::freedesktop);
    (void)h.make_window(std::move(options), {}, std::nullopt, false);
}

Desktop::~Desktop() {
    impl_->system_preferences.reset();  // no longer listened to: nothing wakes the loop from there
    // Children before their parents, the first window last.
    while (!impl_->windows.empty()) impl_->windows.pop_back();
    platform::stop();
}

DesktopWindow& Desktop::main() noexcept { return *impl_->windows.front(); }

namespace {

// A window's name: 1–32 of [a-z0-9_-].
bool valid_name(std::string_view name) {
    return !name.empty() && name.size() <= 32 &&
           std::ranges::all_of(name, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-'; });
}

}  // namespace

std::expected<DesktopWindow*, ViewFailure> Desktop::open_window(WindowOptions given) {
    Impl& h = *impl_;
    if (h.quitting) return std::unexpected(ViewFailure{ViewError::not_open, "the program is ending"});
    DesktopWindow* parent = given.parent ? window(*given.parent) : nullptr;
    if (given.parent && (!parent || !parent->is_open()))
        return std::unexpected(ViewFailure{ViewError::not_open, std::format("the parent window {} is not an open window of this program", *given.parent)});
    if (given.modal && !given.parent) return std::unexpected(ViewFailure{ViewError::window_failed, "a modal window has a parent: say which"});
    if (!given.name.empty() && !valid_name(given.name))
        return std::unexpected(ViewFailure{ViewError::window_failed, std::format("`{}` is not a window name: 1–32 of a-z, 0-9, `_`, `-`", given.name)});
    if (!given.name.empty() && window(given.name))
        return std::unexpected(ViewFailure{ViewError::window_failed, std::format("a window is named `{}` already", given.name)});
    // What it says over the first window's options.
    DesktopOptions o = h.options;
    o.title = std::move(given.title);
    o.size = given.size;
    o.position = given.position;
    o.resizable = given.resizable;
    if (given.frame) o.frame = *given.frame;
    if (given.theme) o.theme = std::move(*given.theme);
    if (given.renderer) o.renderer = *given.renderer;
    if (given.background) o.background = *given.background;
    o.runtime = given.runtime;
    o.launch_picture.clear();  // the first window's alone
    // One name per window; `w<id>` for one that gave none.
    const WindowId id = h.next_id;
    std::string name = given.name.empty() ? std::format("w{}", id) : std::move(given.name);
    DesktopWindow* made = h.make_window(std::move(o), std::move(name), given.parent, given.modal);
    if (auto opened = made->open(); !opened) {
        std::erase_if(h.windows, [&](const auto& w) { return w.get() == made; });
        return std::unexpected(opened.error());
    }
    return made;
}

std::vector<DesktopWindow*> Desktop::windows() {
    std::vector<DesktopWindow*> out;
    for (const auto& w : impl_->windows)
        if (w->is_open()) out.push_back(w.get());
    return out;
}

DesktopWindow* Desktop::window(WindowId id) noexcept {
    for (const auto& w : impl_->windows)
        if (w->id() == id) return w.get();
    return nullptr;
}

DesktopWindow* Desktop::window(std::string_view name) noexcept {
    for (const auto& w : impl_->windows)
        if (w->name() == name) return w.get();
    return nullptr;
}

DesktopWindow* Desktop::focused() noexcept {
    for (const auto& w : impl_->windows)
        if (w->focused()) return w.get();
    return nullptr;
}

DesktopWindow* Desktop::window_of(std::string_view slot) noexcept {
    for (const auto& w : impl_->windows)
        if (w->is_open() && w->runtime().mounted_view(slot)) return w.get();
    return nullptr;
}

std::expected<DesktopWindow*, ViewFailure> Desktop::detach(DesktopWindow& from, std::string_view slot, WindowOptions options) {
    auto view = from.runtime().mounted_view(slot);
    if (!view) return std::unexpected(ViewFailure{ViewError::not_open, std::format("window {} shows nothing at `{}`", from.id(), slot)});
    auto made = open_window(std::move(options));
    if (!made) return std::unexpected(made.error());
    (*made)->mount(slot, std::move(*view));
    {
        const WindowScope scope(from.interface_window());
        from.runtime().unmount(slot);
    }
    return *made;
}

std::expected<void, ViewFailure> Desktop::attach(DesktopWindow& from, std::string_view slot, DesktopWindow& to, bool close_emptied) {
    auto view = from.runtime().mounted_view(slot);
    if (!view) return std::unexpected(ViewFailure{ViewError::not_open, std::format("window {} shows nothing at `{}`", from.id(), slot)});
    if (&from == &to) return {};
    to.mount(slot, std::move(*view));
    {
        const WindowScope scope(from.interface_window());
        from.runtime().unmount(slot);
    }
    if (close_emptied && from.id() != main().id() && from.runtime().mounted_slots().empty()) from.close();
    return {};
}

void Desktop::on_window_closed(std::function<void(DesktopWindow&)> told) { impl_->window_closed = std::move(told); }

// The first window, as a program with one writes it.
std::expected<void, ViewFailure> Desktop::open() { return main().open(); }
bool Desktop::is_open() const noexcept { return impl_->windows.front()->is_open(); }
Runtime& Desktop::runtime() noexcept { return main().runtime(); }
semantic::Tree& Desktop::tree() noexcept { return main().tree(); }
NodeId Desktop::mount(std::string_view slot, View view) { return main().mount(slot, std::move(view)); }
void Desktop::close() { main().close(); }
bool Desktop::closing() const noexcept { return impl_->windows.front()->closing(); }
void Desktop::synthesize(std::span<const InputEvent> events) { main().synthesize(events); }
std::expected<mrender::raster::Surface, ViewFailure> Desktop::window_pixels() { return main().window_pixels(); }
float Desktop::scale() const noexcept { return impl_->windows.front()->scale(); }
agent::Endpoint* Desktop::endpoint() noexcept { return main().endpoint(); }
accessibility::Mirror* Desktop::accessibility_mirror() noexcept { return main().accessibility_mirror(); }
accessibility::Adapter* Desktop::accessibility_adapter() noexcept { return main().accessibility_adapter(); }
std::size_t Desktop::frames_shown() const noexcept { return impl_->windows.front()->frames_shown(); }
bool Desktop::gpu() const noexcept { return impl_->windows.front()->gpu(); }
bool Desktop::gpu_pending() const noexcept { return impl_->windows.front()->gpu_pending(); }
mrender::effect::Library* Desktop::effects() noexcept { return main().effects(); }

void Desktop::quit(int code) {
    impl_->quitting = true;
    impl_->exit_code = code;
}

void Desktop::wake() { platform::wake(); }

int Desktop::run() {
    while (step(true)) {}
    return impl_->exit_code;
}

// ── one window ──────────────────────────────────────────────────────────

DesktopWindow::DesktopWindow(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

DesktopWindow::~DesktopWindow() {
    if (!impl_) return;
    Impl& d = *impl_;
    // The components drawn on the device (a world's targets) before the device: an own runtime goes first, with what
    // reads it; a borrowed one is told there is no device any more.
    d.release_window();
    if (d.own_runtime) {
        d.endpoint.reset();
        d.tree.reset();
        d.runtime = nullptr;
        d.own_runtime.reset();
    }
}


std::expected<void, ViewFailure> DesktopWindow::open() {
    Impl& d = *impl_;
    if (d.window) return {};
    if (d.ended) return std::unexpected(ViewFailure{ViewError::not_open, "the window has closed"});
    const WindowScope scope(*d.ui_window);  // what it builds and attaches is this window's own
    // A window for the GPU first (when it may draw); the CPU's otherwise.
    // (No provider of the GPU path: the CPU's window at once — unless the GPU is insisted on, which open_gpu refuses.)
    const bool try_gpu = may_draw_on_device(d.options);
    // UI9: the CPU draws the first frames into the window's own framebuffer, the device is made meanwhile and takes
    // over when it is ready — where the window keeps a framebuffer (X11, Windows, offscreen; elsewhere the CPU's frames
    // need a renderer the device could not share the window with). Not when the GPU is insisted on, nor with effects
    // (only the GPU draws them): the first frames would not be the picture the GPU draws.
    const bool cpu_first = try_gpu && d.cpu_first;
    d.framework = d.options.frame == DesktopOptions::Frame::framework;
    const bool clear = see_through(d.options);
    platform::WindowOptions wo{.title = d.options.title,
                               .size = d.options.size,
                               .position = d.options.position,
                               .resizable = d.options.resizable,
                               .vsync = d.options.vsync,
                               .video_driver = d.options.video_driver,
                               .render_driver = d.options.render_driver,
                               .gpu = try_gpu && !cpu_first,
                               .framework = d.framework,
                               .see_through = clear,
                               .hidden = true,
                               // The CPU's frames into the window's own framebuffer where its driver keeps one (X11's,
                               // Windows', the offscreen driver's), unless a renderer is named: no graphics library is
                               // loaded for them (C1: 46.7 → 13.1 MiB private dirty, half the cold start, where OpenGL
                               // would be llvmpipe). A GPU's window ignores it.
                               .framebuffer = d.options.render_driver.empty(),
                               .focusable = d.options.devices};
    // A child, and modal: the system keeps it with its parent.
    if (d.parent)
        for (const auto& other : d.host->windows)
            if (other->id() == *d.parent && other->impl_->window) {
                wo.parent = other->impl_->window.get();
                wo.modal = d.modal;
            }
    // Where the interface draws nothing, a see-through window shows what is behind it.
    if (clear) d.options.background = Color::transparent();
    std::optional<mlibs::trace::Span> opening{std::in_place, "start.window", "host"};
    auto w = platform::open(wo);
    opening.reset();
    if (!w) return std::unexpected(ViewFailure{ViewError::window_failed, w.error()});
    d.window = std::move(*w);
    if (cpu_first) d.taking_over = true;
    else if (try_gpu) {
        if (auto g = d.open_gpu(); !g) return std::unexpected(g.error());
        if (!d.gpu) {
            // No GPU after all: the window again, for the CPU's frames (into its own framebuffer, as above).
            d.window.reset();
            mlibs::trace::Span reopened("start.window.cpu", "host");
            wo.gpu = false;
            auto again = platform::open(wo);
            if (!again) return std::unexpected(ViewFailure{ViewError::window_failed, again.error()});
            d.window = std::move(*again);
        }
    }
    if (!d.options.effects.empty()) {
        // Effects are the GPU path's: a program built without it loads none, and says so once.
        if (const GpuService* service = mlibs::compose::process().get(gpu_slot)) {
            d.effects = service->effects(d.device.get(), d.options.effect_data);
            for (const std::string& line : d.effects->load(d.options.effects)) warn("{}", line);
        } else {
            warn("effects in {} are not loaded: {}", mcpplibs::os::fs::utf8(d.options.effects), mlibs::compose::process().missing(gpu_slot.info).message);
        }
        if (d.effects && !d.gpu) warn("effects in {} are drawn by the GPU renderer; the CPU renderer draws their layers without them", mcpplibs::os::fs::utf8(d.options.effects));
    }
    d.runtime->resize(platform::logical_size(*d.window), platform::pixel_scale(*d.window));
    // The person's appearance and motion as the system says them now — SDL's once its video is up, the portal's read
    // since the host began (waited for a little at most: a portal being started is taken when it answers) — before
    // the application prepares its theme and the first frame is drawn.
    if (d.options.follow_system) {
        d.program_reduce_motion = d.runtime->reduce_motion();
        d.host->sdl_dark = platform::system_dark();
        if (d.host->system_preferences) {
            mlibs::trace::Span waited("start.preferences", "host");  // the reading's wait, if it had not come yet
            if (auto read = d.host->system_preferences->first(std::chrono::milliseconds(100))) d.host->portal = *read;
        }
        d.prefer();
    }
    // Who draws, and the machine's tier (told again when a device takes over); the governor on: these frames are a person's.
    d.rest = d.options.device_rest;
    d.stirred = std::chrono::steady_clock::now();
    d.tell_renderer();
    d.runtime->set_governor(true);
    d.runtime->queue().on_post([] { platform::wake(); });  // what another thread brings is taken now, not when something else moves
    // The window's operations are verbs (window.*), its state the interface's to read.
    d.ui_window->attach(&d, d.runtime->verbs());
    d.window_state();
    d.hit_test();
    d.runtime->set_clipboard([] { return platform::clipboard(); }, [](std::string_view t) { platform::set_clipboard(t); });
    d.runtime->set_pointer_lock([](bool held) { return platform::lock_pointer(held); });
    d.runtime->set_url_opener([](std::string_view url) { return platform::open_url(url); });
    d.runtime->set_file_offer([](const Runtime::OfferedFile& file) { return platform::save_download(file.name, file.bytes); });
    // The system's file chooser and tray (W7: the SDK's System draws what is missing).
    d.runtime->set_native_surfaces({.choose_files = [&d](const Runtime::FileChoice& choice, Runtime::FilesChosen chosen) {
                                        // The system's chooser through mpal where it is here (Linux's desktop portal),
                                        // the person answering on a thread of its own; else SDL's.
                                        if (mcpplibs::mpal::can_pick()) {
                                            std::thread([asked = pick_of(choice), chosen = std::move(chosen)] {
                                                auto picked = mcpplibs::mpal::pick(asked);
                                                if (!picked) warn("desktop: choosing files: {}", picked.error().text);
                                                chosen(picked ? std::move(*picked) : std::vector<std::filesystem::path>{});  // (posted: the queue wakes the loop)
                                            }).detach();
                                            return true;
                                        }
                                        return d.window && platform::choose_files(*d.window, choice, std::move(chosen));
                                    },
                                    // The system's notification (mpal); the person pressing it runs its verb.
                                    .notify = [&d](const Runtime::Notice& notice, std::function<void()> pressed) {
                                        if (!d.host->notices) d.host->notices = NativeNotices::open();
                                        return *d.host->notices && (*d.host->notices)->show(d.options.title, notice, std::move(pressed));
                                    },
                                    .tray = [](const std::vector<Runtime::MenuEntry>& entries, std::string_view tooltip,
                                               std::function<void(std::string_view)> chosen) { return platform::tray(entries, tooltip, std::move(chosen)); }});
    // Web pages in the system's own view (D-141), where it has one: macOS's WKWebView.
    if constexpr (mcpplibs::os::is_macos) {
        if (d.window) d.web_pages = web::open_pages(platform::native_window(*d.window));
        if (d.web_pages) {
            Runtime::NativeSurfaces surfaces = d.runtime->native_surfaces();
            surfaces.web_open = [&d](std::string_view url, std::function<void(const WebPage&)> changed) {
                return web::open(*d.web_pages, url, std::move(changed));
            };
            surfaces.web_place = [&d](std::uint64_t page, Rect bounds, bool shown) { web::place(*d.web_pages, page, bounds, shown, d.runtime->size().height); };
            surfaces.web_command = [&d](std::uint64_t page, std::string_view what, std::string_view argument) {
                return web::command(*d.web_pages, page, what, argument);
            };
            surfaces.web_close = [&d](std::uint64_t page) { web::close(*d.web_pages, page); };
            d.runtime->set_native_surfaces(std::move(surfaces));
        }
    }
    // The agent surface is a provider's (agent::endpoint_slot): a program built without it has no captures and
    // serves no agent, as a platform without local endpoints does not.
    const agent::EndpointService* surface = mlibs::compose::process().get(agent::endpoint_slot);
    const agent::CaptureService* captures = agent::captures();  // installed with it (agent::install)
    if (surface && captures)
        d.runtime->set_svg_capture([&d, captures](Rect region) -> std::expected<std::string, ViewFailure> {
            const mrender::Resources resources{&d.runtime->images(), d.glyphs.get()};
            auto capture = captures->vector_capture(*d.runtime, resources, region, d.runtime->scale(), std::nullopt);
            if (!capture) return std::unexpected(capture.error());
            return std::move(capture->svg);
        });
    // The frame on screen as PNG, cut to a region: the runtime's capture_png and the agent's capture. While a design's
    // changes are being shown place by place, the application as it is now, whole, drawn apart on the CPU
    // (Runtime::complete_list): never half shown.
    const auto shown_png = [&d, captures](Rect region) -> std::expected<std::vector<std::uint8_t>, ViewFailure> {
        if (!captures) return std::unexpected(ViewFailure{ViewError::no_pixel_capture});
        // The frame on screen, cut to the region (logical pixels).
        const mrender::DisplayList& whole = d.runtime->complete_list();
        auto shown_frame = &whole == &d.runtime->display_list() ? d.pixels() : [&] {
            const float scale = d.runtime->scale();
            mrender::raster::Surface apart(static_cast<int>(std::lround(d.runtime->size().width * scale)),
                                           static_cast<int>(std::lround(d.runtime->size().height * scale)));
            const mrender::RowSpan all{0, apart.height()};
            d.draw_rows(whole, scale, apart, std::span(&all, 1), false);
            return std::expected<mrender::raster::Surface, ViewFailure>(std::move(apart));
        }();
        if (!shown_frame) return std::unexpected(shown_frame.error());
        const mrender::raster::Surface& f = *shown_frame;
        const PixelRect r = mlibs::geom::snap(region, d.runtime->scale());
        const int x0 = std::clamp(r.x, 0, f.width()), y0 = std::clamp(r.y, 0, f.height());
        const int x1 = std::clamp(r.x + r.width, x0, f.width()), y1 = std::clamp(r.y + r.height, y0, f.height());
        if (x1 <= x0 || y1 <= y0) return std::unexpected(ViewFailure{ViewError::empty_region, "the region is outside the window"});
        mlibs::image::View v{reinterpret_cast<const std::uint8_t*>(f.row(y0) + x0), x1 - x0, y1 - y0, f.width() * 4, mlibs::image::Alpha::premultiplied};
        auto png = captures->png(v);
        if (!png) return std::unexpected(ViewFailure{ViewError::capture_failed, std::move(png.error())});
        return std::move(*png);
    };
    if (surface && captures) d.runtime->set_png_capture(shown_png);
    if (d.options.agent && surface) {
        agent::EndpointOptions eo;
        eo.name = d.endpoint_name();
        eo.directory = d.options.agent_directory;
        eo.protocol.app = d.options.app;
        eo.protocol.input = d.options.agent_input;
        eo.protocol.capture = shown_png;
        eo.protocol.capture_svg = [&d, captures](Rect region) -> std::expected<agent::VectorCapture, ViewFailure> {
            if (!captures) return std::unexpected(ViewFailure{ViewError::no_vector_capture});
            const mrender::Resources resources{&d.runtime->images(), d.glyphs.get()};
            return captures->vector_capture(*d.runtime, resources, region, d.runtime->scale(), std::nullopt);
        };
        eo.protocol.window = d.name;
        // The process's windows, as `describe` tells them: each is asked of its own endpoint.
        eo.protocol.windows = [host = d.host] {
            std::vector<agent::WindowInfo> windows;
            for (const auto& w : host->windows) {
                if (!w->is_open()) continue;
                const DesktopWindow::Impl& other = *w->impl_;
                std::string parent;
                for (const auto& p : host->windows)
                    if (other.parent && p->id() == *other.parent) parent = p->impl_->endpoint_name();
                windows.push_back({other.name, other.endpoint_name(), other.options.title, std::move(parent), w->focused()});
            }
            return windows;
        };
        eo.wake = [] { platform::wake(); };
        d.endpoint = agent::Served(*surface, *d.runtime, std::move(eo));
        if (auto r = d.endpoint.start(); !r) {
            warn("the agent endpoint did not start: {}", r.error());
            d.endpoint.reset();
        }
    }
    // Assistive technology's adapter, attached before the window is shown.
    if (d.options.accessibility && accessibility::available()) {
        d.mirror = std::make_unique<accessibility::Mirror>(*d.runtime, accessibility::MirrorOptions{.name = d.options.title});
        d.mirror->set_wake([] { platform::wake(); });
        auto adapter = accessibility::Adapter::attach(*d.mirror, platform::native_window(*d.window), {.scale = d.runtime->scale()});
        if (adapter) {
            d.access = std::move(*adapter);
        } else {
            warn("assistive technology is not served: {}", adapter.error());
            d.mirror.reset();
        }
    }
    // The server's ground before the window is shown, where nothing of it is to be seen through.
    if (!platform::transparent(*d.window)) platform::set_ground(*d.window, d.runtime->theme().color("background", Color::white()));
    platform::show(*d.window);
    d.show_launch();
    return {};
}



WindowId DesktopWindow::id() const noexcept { return impl_->id; }
const std::string& DesktopWindow::name() const noexcept { return impl_->name; }
std::optional<WindowId> DesktopWindow::parent() const noexcept { return impl_->parent; }
bool DesktopWindow::modal() const noexcept { return impl_->modal; }
bool DesktopWindow::focused() const noexcept { return impl_->window && platform::has_keyboard_focus(*impl_->window); }
bool DesktopWindow::is_open() const noexcept { return impl_->window != nullptr && !impl_->ended; }
Runtime& DesktopWindow::runtime() noexcept { return *impl_->runtime; }
semantic::Tree& DesktopWindow::tree() noexcept { return *impl_->tree; }
omui::Window& DesktopWindow::interface_window() noexcept { return *impl_->ui_window; }
agent::Endpoint* DesktopWindow::endpoint() noexcept { return impl_->endpoint.get(); }
accessibility::Mirror* DesktopWindow::accessibility_mirror() noexcept { return impl_->mirror.get(); }
accessibility::Adapter* DesktopWindow::accessibility_adapter() noexcept { return impl_->access.get(); }
std::size_t DesktopWindow::frames_shown() const noexcept { return impl_->frames_shown; }
bool DesktopWindow::gpu() const noexcept { return impl_->gpu != nullptr; }
bool DesktopWindow::gpu_pending() const noexcept { return impl_->taking_over && impl_->making != nullptr; }
mrender::effect::Library* DesktopWindow::effects() noexcept { return impl_->effects ? &impl_->effects->library() : nullptr; }
float DesktopWindow::scale() const noexcept { return impl_->runtime->scale(); }

NodeId DesktopWindow::mount(std::string_view slot, View view) {
    const WindowScope scope(*impl_->ui_window);
    return impl_->runtime->mount(slot, std::move(view));
}

void DesktopWindow::close() {
    impl_->close_requested = true;
    platform::wake();
}

bool DesktopWindow::closing() const noexcept { return impl_->closed_at.has_value(); }

void DesktopWindow::synthesize(std::span<const InputEvent> events) {
    if (impl_->window) platform::synthesize(*impl_->window, events);
}

std::expected<mrender::raster::Surface, ViewFailure> DesktopWindow::window_pixels() {
    if (!impl_->window) return std::unexpected(ViewFailure{ViewError::not_open});
    if (impl_->gpu) return impl_->pixels();  // the frame the swapchain was given, exactly
    auto read = platform::read_back(*impl_->window);
    if (!read) return std::unexpected(ViewFailure{ViewError::capture_failed, std::move(read.error())});
    return std::move(*read);
}


namespace {

// What a window's turn waits for: whether it can sleep until an event, and at most how long.
struct Plan {
    bool                                     sleep = false;
    std::optional<std::chrono::milliseconds> timeout;
    double                                   display = 0;   // the display's refresh in Hz (0: it says none)
    double                                   interval = 0;  // seconds between the frames its demand asks for
};

// What a window's turn waits for (D-70): none while nothing moves — sleep until an event or the next timer —, and
// while something does, the rate its demand asks within the display's.
Plan plan_of(DesktopWindow::Impl& d, bool wait) {
    // (A stream's 60 on a 120 Hz panel: half the frames, and the display may follow down.)
    Plan plan;
    plan.display = d.window ? platform::refresh_hz(*d.window) : 0;
    plan.interval = frame_interval(d.demand, plan.display);
    const double display = plan.display;
    std::optional<std::chrono::milliseconds> timeout;
    // An agent's input is under way: what moves it on is a frame, so frames go on at the display's pace though nothing
    // in the window moves.
    const bool owed = d.owes();
    if (owed) plan.interval = 1.0 / (display > 0 ? display : 60);
    const double interval = plan.interval;
    bool sleep = wait && d.idle && !owed;
    if (sleep) {
        if (auto next = d.runtime->next_timer()) {
            const double left = (*next - d.runtime->now()).count();
            timeout = std::chrono::milliseconds(static_cast<std::int64_t>(std::max(0.0, std::ceil(left * 1000))));
        }
    } else if (wait && interval > 0) {
        // Slower than the display — or with no vsync to hold the loop to it (none asked, a window's own
        // framebuffer, which shows a frame at once, or a turn that showed nothing and so waited for nothing): wait
        // out the interval (an event still wakes it).
        const double period = display > 0 ? 1.0 / display : 1.0 / 60;
        const auto due = d.last_frame + std::chrono::duration<double>(interval);
        const auto now = std::chrono::steady_clock::now();
        const bool held = d.showed && d.options.vsync && platform::held_to_refresh(*d.window);
        if ((interval > period * 1.5 || !held) && due > now) {
            sleep = true;
            timeout = std::chrono::milliseconds(static_cast<std::int64_t>(std::ceil(std::chrono::duration<double, std::milli>(due - now).count())));
        }
    }
    if (d.closed_at) {
        // Dissolving: frames as fast as the display shows them, until it is gone.
        sleep = false;
        timeout.reset();
    }
    // A device that was ready while input came waits for the next rest (UI9): a wait for an event alone would not
    // come back to take it, so the loop looks again soon.
    if (sleep && d.taking_over && d.ready_at) timeout = std::min(timeout.value_or(std::chrono::milliseconds(50)), std::chrono::milliseconds(50));
    // A wait an agent watches is up: a timer like the runtime's.
    if (sleep && d.endpoint)
        if (const auto due = d.endpoint.next_deadline()) {
            const auto left = std::chrono::ceil<std::chrono::milliseconds>(
                std::max(std::chrono::steady_clock::duration::zero(), *due - std::chrono::steady_clock::now()));
            timeout = std::min(timeout.value_or(left), left);
        }
    // A device the window may hand back (GP5): the loop looks again when the rest is long enough.
    if (sleep && d.may_release()) {
        const auto due = d.stirred + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(d.rest));
        const auto left = std::chrono::ceil<std::chrono::milliseconds>(std::max(std::chrono::steady_clock::duration::zero(), due - std::chrono::steady_clock::now()));
        timeout = std::min(timeout.value_or(left), left);
    }
    plan.sleep = sleep;
    plan.timeout = timeout;
    return plan;
}

// One window's turn once its events came: what the person and its agent gave, the frame, and showing it.
void turn(DesktopWindow::Impl& d, platform::Polled& polled, bool was_idle, const Plan& plan, bool always) {
    const double display = plan.display;
    const WindowScope scope(*d.ui_window);  // what the frame builds and reads of its window is this one's
    d.take_over(was_idle && polled.events.empty());  // the device, when it became ready meanwhile (UI9)
    if (polled.state) d.ui_window->set_state(*polled.state);
    // A side or a quarter of the screen taken or left: the window manager says so by the window's size.
    if (polled.state || std::ranges::any_of(polled.events, [](const InputEvent& event) { return std::holds_alternative<ResizeEvent>(event); })) d.tile_state();
    if (polled.shown) d.ui_window->set_shown(*polled.shown);
    if (polled.quit || d.close_requested) {
        d.close_requested = false;
        polled.quit = false;
        d.begin_close();
    }
    if (d.closed_at) {
        // Closed: the application takes no more input.
        polled.events.clear();
        if (std::chrono::steady_clock::now() >= *d.closed_at) d.ended = true;
    }
    // A window under test takes nothing from the system's devices (D-419): only its size and its close come through.
    if (!d.options.devices)
        std::erase_if(polled.events, [](const InputEvent& event) { return !std::holds_alternative<ResizeEvent>(event) && !std::holds_alternative<CloseRequestEvent>(event); });
    // Whether the person's keyboard is in this window: a frame the interface draws is muted without it.
    for (const InputEvent& event : polled.events)
        if (const auto* focus = std::get_if<FocusEvent>(&event)) d.ui_window->set_active(focus->gained);
    std::optional<agent::AgentInput> given;
    const auto agent_begin = polled.events.size();
    std::size_t served = 0;  // requests taken this turn: one may have changed what the window shows
    if (d.endpoint) {
        served = d.endpoint.pump();
        // An agent's input, a frame's worth, after the person's own.
        given = d.endpoint.take_input();
        if (given) polled.events.insert(polled.events.end(), std::make_move_iterator(given->events.begin()), std::make_move_iterator(given->events.end()));
    }
    const bool owed = d.owes();  // (after the pump: what just arrived counts)
    // At rest (GP5): no input, no motion wanted, nothing an agent is owed, and no change shown sooner than a quarter
    // second after the one before.
    if (const auto now = std::chrono::steady_clock::now(); !polled.events.empty() || !d.idle || owed) d.stirred = now;
    else if (d.may_release() && now - d.stirred >= std::chrono::duration<double>(d.rest)) d.release_at_rest(display);
    // A window with nothing to do is let alone while others move (an idle window's frame is a frame for nothing); one
    // that is the only window, or stepped by hand, or served to assistive technology, runs one each turn.
    const bool due = d.runtime->next_timer() && *d.runtime->next_timer() <= d.runtime->now();
    if (!always && !polled.events.size() && !d.closed_at && !d.mirror && !given && !owed && !served && !due && d.idle && d.frames_shown > 0 &&
        d.runtime->queue().approximate_size() == 0 && !d.runtime->owes_frame())
        return;
    d.finish_endings(false);
    d.reload_effects();
    // What the system's web views show now, told where it changed (posted to the runtime).
    if constexpr (mcpplibs::os::is_macos)
        if (d.web_pages) web::poll(*d.web_pages);
    FrameInput in;
    in.events = std::move(polled.events);
    // Evaluated where it will be seen: the next refresh (D-70).
    const auto start = std::chrono::steady_clock::now();
    const double interval = plan.interval;
    in.present_at = start + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(display > 0 ? 1.0 / display : 1.0 / 60));
    in.display_hz = display;
    // The frame's place on its schedule: one the timer woke a little late (its millisecond) keeps the rate — the
    // next waits that much less —; one later than a whole interval (idle, or slow) starts the schedule again.
    const auto every = std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(interval));
    const auto slot = d.last_frame + every;
    d.last_frame = interval > 0 && start >= slot && start - slot < every ? slot : start;
    if (d.access) {
        // What a screen reader asked, performed as the person's input before
        // the frame shows it; the window's focus, as assistive technology
        // must know it.
        for (const InputEvent& e : in.events)
            if (const auto* f = std::get_if<FocusEvent>(&e)) d.access->window_focus(f->gained);
        if (!d.closed_at) (void)d.mirror->serve();
    }
    std::array<InputAttribution, 1> attribution;
    if (given && in.events.size() > agent_begin) {
        attribution[0] = {agent_begin, in.events.size(), given->actor, given->session, given->from};
        in.attribution = attribution;
    }
    FrameOutput out = d.runtime->frame(in);
    if (d.access) {
        d.access->set_scale(d.runtime->scale());
        // Where the window is on the screen, told when it moved: a node's place on the screen is the window's plus its
        // own (AT-SPI's screen coordinates; the window at 0,0 otherwise, RM2).
        if (const auto placed = platform::screen_bounds(*d.window)) {
            const auto& [frame, content] = *placed;
            const std::array<float, 8> now{frame.x, frame.y, frame.width, frame.height, content.x, content.y, content.width, content.height};
            if (now != d.access_bounds) {
                d.access_bounds = now;
                d.access->window_bounds(frame, content);
            }
        }
        d.access->update();
    }
    d.demand = out.demand;
    const std::size_t before = d.frames_shown;
    // A stage failed: what it would show is not finished — the last frame shown stays, and it is said once
    // (and again if it keeps failing for a second), not every frame.
    if (!out.failure.empty()) {
        if (d.failed_frames++ % 60 == 0)
            warn("a frame failed ({}{}): the last frame shown stays", out.failure,
                 d.failed_frames > 1 ? std::format(", {} in a row", d.failed_frames) : std::string());
    } else {
        if (d.failed_frames > 0) warn("frames are drawn again after {} that failed", d.failed_frames);
        d.failed_frames = 0;
    }
    // What the server shows where no frame has reached: the theme's ground, kept as the theme is (TB8). A see-through
    // window's once its first frame is there (nothing shows before it).
    if (d.frames_shown > 0 || !platform::transparent(*d.window))
        platform::set_ground(*d.window, d.runtime->theme().color("background", Color::white()));
    if (out.failure.empty()) d.show();
    d.showed = d.frames_shown != before;
    // Changes shown one soon after another are motion (a caret's blink and a clock's seconds are not).
    bool quick = false;
    if (d.frames_shown != before) {
        const auto now = std::chrono::steady_clock::now();
        quick = now - d.changed_at < std::chrono::milliseconds(250);
        d.changed_at = now;
        if (quick) d.stirred = now;
    }
    // A frame shown: when, and what it cost from taking the input to presenting it (D-59).
    if (d.frames_shown != before)
        d.runtime->frame_shown({d.runtime->clock().now(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), std::exchange(d.device_ms, -1)});
    platform::text_input(*d.window, d.runtime->text_input_rect());
    platform::cursor(*d.window, d.runtime->cursor());
    d.idle = !out.animating && out.demand.idle() && !d.closed_at;
    // What this frame settled for an agent is answered now: the loop may sleep next, and nothing else would look.
    if (d.endpoint) d.endpoint.answer();
    // The device begun off the first frame's path (UI9): once the window needs it (UI10, `needed`: what the CPU's
    // frames cost says so), or once the first frame is shown (`first_frame`). One handed back at rest (GP5) is begun
    // again as `needed` says, and only by motion.
    if (d.taking_over && !d.making && d.frames_shown > 0) {
        if (d.frames_shown != before && !d.gpu) d.weigh_cpu_frame(!was_idle || (d.handed_back && quick), display);
        if (d.device_needed || (d.options.device_when == DesktopOptions::DeviceWhen::first_frame && !d.handed_back))
            if (const GpuService* service = mlibs::compose::process().get(gpu_slot)) {
                mlibs::trace::Span begun("device.begin", "host");
                d.making = service->begin(d.device_options);
                if (d.handed_back) {
                    // Wanted again soon after it went: the next rest is twice as long, up to ten times the first.
                    const bool soon = std::chrono::steady_clock::now() - d.released_at < std::chrono::duration<double>(10 * d.options.device_rest);
                    d.rest = soon ? std::min(2 * d.rest, 10 * d.options.device_rest) : d.options.device_rest;
                    d.handed_back = false;
                }
            }
    }
}

}  // namespace

bool Desktop::step(bool wait) {
    Impl& h = *impl_;
    DesktopWindow::Impl& first = *h.windows.front()->impl_;
    if (!first.window && !first.ended) {
        if (auto r = open(); !r) {
            error("the window did not open: {}", r.error());
            h.exit_code = 1;
            return false;
        }
    }
    // The windows that are open now.
    std::vector<DesktopWindow::Impl*> live;
    for (const auto& w : h.windows)
        if (w->impl_->window && !w->impl_->ended) live.push_back(w->impl_.get());
    if (live.empty()) h.quitting = true;
    if (h.quitting) return false;
    // The loop sleeps when every window can, until the earliest of what they wait for.
    std::vector<Plan> plans;
    std::vector<platform::Window*> natives;
    std::vector<bool> was_idle;
    bool sleep = wait;
    std::optional<std::chrono::milliseconds> timeout;
    for (DesktopWindow::Impl* d : live) {
        plans.push_back(plan_of(*d, wait));
        natives.push_back(d->window.get());
        was_idle.push_back(d->idle);
        if (!plans.back().sleep) sleep = false;
        else if (plans.back().timeout) timeout = timeout ? std::min(*timeout, *plans.back().timeout) : *plans.back().timeout;
        // Gamepads once the application takes their input (an idle window polls no devices).
        if (d->runtime->gamepads_wanted()) platform::start_gamepads();
    }
    // Every window's events, each for the window it is for (the focused window's keys, the pointer's window's motion).
    std::vector<platform::Polled> polled = platform::poll(natives, sleep, timeout);
    // The system's appearance changed (SDL told it, or the portal's listener woke the loop): every runtime has it now.
    if (h.options.follow_system) {
        bool changed = false;
        if (std::ranges::any_of(polled, &platform::Polled::appearance)) {
            h.sdl_dark = platform::system_dark();
            changed = true;
        }
        if (h.system_preferences)
            if (auto read = h.system_preferences->take()) {
                h.portal = *read;
                changed = true;
            }
        if (changed)
            for (DesktopWindow::Impl* d : live) d->prefer();
    }
    for (std::size_t i = 0; i < live.size(); ++i) turn(*live[i], polled[i], was_idle[i], plans[i], !wait || live.size() == 1);
    // Each window whose new size has its frame on screen says so to the window manager, which waits for it (TB8).
    for (DesktopWindow::Impl* d : live)
        if (d->window) platform::answer_resize(*d->window);
    // A window that closed takes its children with it, and is let go: the application is told first (to dock what it showed).
    for (const auto& w : h.windows)
        if (w->impl_->ended || w->impl_->closed_at)
            for (const auto& child : h.windows)
                if (child->impl_->parent == w->impl_->id && !child->impl_->closed_at && !child->impl_->ended) child->impl_->close_requested = true;
    for (std::size_t i = 0; i < h.windows.size();) {
        DesktopWindow& w = *h.windows[i];
        if (!w.impl_->ended || !w.impl_->window) {
            ++i;
            continue;
        }
        if (h.window_closed) h.window_closed(w);
        w.impl_->release_window();
        if (i == 0) ++i;  // the first window's object stays until the host ends: what a program reads of it afterwards is there
        else h.windows.erase(h.windows.begin() + static_cast<std::ptrdiff_t>(i));
    }
    if (std::ranges::none_of(h.windows, [](const auto& w) { return w->impl_->window != nullptr; })) h.quitting = true;
    return !h.quitting;
}

std::vector<std::string> preferred_locales() { return platform::preferred_locales(); }

}  // namespace omui
