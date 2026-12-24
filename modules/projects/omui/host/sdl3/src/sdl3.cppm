// omui.host.sdl3 — openmui on the desktop (plan §8.2).
//
//     omui::Desktop d({.title = "Notes", .app = "org.example.notes"});
//     d.mount("main", notes());
//     return d.run();
//
// A Desktop is the process's host: it owns its windows, each a `DesktopWindow` with a runtime on the interactive
// clock of its own — its own semantic tree, focus, device and agent endpoint — and the first of them is the one
// `DesktopOptions` describes. Each turn of its loop gathers the windows' events (each window gets its own), serves
// each agent's requests, runs a frame for every window that has one to run, and shows it when it changed; between
// turns it sleeps until an event, the next timer, or an agent's request, and paces animation by the display's refresh.
// What a single-window program writes (`d.mount(...)`, `d.run()`) is the first window's, as it always was.
//
// Frames are drawn by the GPU renderer into a texture the window's swapchain
// shows (omui.rhi on SDL_GPU), or by the CPU renderer into a surface
// streamed to the window — the same pixels (mrender's tests hold the
// two together). A directory of effect files (mrender.effect) is loaded with
// the window and loaded again, between frames, when a file in it changes:
// an effect's shader edited while the program runs shows on the next frame.
export module omui.host.sdl3;

import std;
export import omui.core;
export import omui.view;
export import omui.semantic;
export import omui.agent;
export import omui.accessibility;
export import mrender.raster;
export import mrender.effect;
export import :gpu;

export namespace omui {

struct DesktopOptions {
    std::string             title = "openmui";
    Size                    size{960, 640};   // logical pixels
    // Where the window opens on the screen, in the system's units (X11's: the screen's pixels, every monitor in one
    // space); none: where the system places it (a window manager: on the pointer's monitor).
    std::optional<std::array<int, 2>> position;
    bool                    resizable = true;
    std::string             app = "openmui-app";  // the application id (the agent endpoint's name)
    bool                    agent = true;         // serve openmui.tree@0.1
    bool                    agent_input = true;   // agents may give input as a person's devices would (decided as their requests)
    // Input from the system's devices (D-419). Off for a window under test: what they give is dropped, so a real mouse
    // crossing it moves nothing, and what `input` sends as "system" is the only system input it sees.
    bool                    devices = true;
    // Serve the semantic tree to the platform's assistive technology (UI
    // Automation, NSAccessibility, AT-SPI): a screen reader reads it and asks
    // for its actions as the person's own input. Served by the service the
    // program installed (omui.accessibility.bridge; omui.sdk installs it);
    // without one it is not served (omui::accessibility::available()).
    bool                    accessibility = true;
    std::filesystem::path   agent_directory;      // default: agent::default_directory()
    std::string             agent_name;           // what agents reach it by (two of one application: another name); default: `app`
    Theme                   theme = Theme::light();
    mlibs::text::FontCollection* fonts = nullptr;
    bool                    reduce_motion = false;
    bool                    reduce_transparency = false;  // glass drawn as opaque panels
    // The person's appearance and motion as the system says them, read when the window opens and followed while it
    // runs: a dark appearance is Runtime::dark_preferred (a theme that follows it turns with it: omui.theme's schemes,
    // an application's dark theme), less motion adds to `reduce_motion`. Said by SDL on Windows and macOS, by the
    // desktop portal on Linux (mpal); where the system says nothing, light and full motion. Off: as the options say
    // (a test, a picture taken of a given look).
    bool                    follow_system = true;
    Color                   background = Color::white();
    bool                    vsync = true;
    std::string             video_driver;     // "" the platform's; "offscreen" in CI
    std::string             render_driver;    // "" the best; "software" for exact read-back
    bool                    parallel_raster = true;  // the CPU renderer draws bands of rows at the same time
    // Who draws the frames: the GPU when the machine has one (a software
    // rasteriser such as lavapipe or WARP is slower than the CPU renderer),
    // else the CPU; or either, insisted on (gpu: no device is an error).
    enum class Renderer : std::uint8_t { automatic, cpu, gpu };
    Renderer                renderer = Renderer::automatic;
    // When an `automatic` window whose first frames the CPU draws (UI9) begins its device (UI10): once its frames
    // need one (`needed`, the default) — the window has a megapixel or more (each full redraw sends 4 MB to the
    // display), or three of its last ten frames in motion took the CPU more than half the display's interval to draw
    // and show —, so that a window the CPU draws well enough (a dialog, a form, a counter) never loads the GPU's
    // driver; or as soon as its first frame is shown (`first_frame`, UI9's).
    enum class DeviceWhen : std::uint8_t { needed, first_frame };
    DeviceWhen              device_when = DeviceWhen::needed;
    // Seconds at rest after which an `automatic` window hands its device back (GP5; 0: never): the threads a GPU's
    // driver keeps for a device and its swapchain wake the process some hundred times a second, drawing or not. At
    // rest: no input, no motion wanted, and no change shown sooner than a quarter second after the one before (a
    // caret's blink and a clock's seconds are rest). What is on screen stays, shown from the window's own framebuffer;
    // the CPU draws the next change at once, and the device is begun again, as `device_when` says, only by motion.
    // Kept: a window that moves; one that insists on a renderer (`renderer`, `render_driver`), has effects or has no
    // framebuffer of its own (Wayland, macOS); a transparent one; one showing a picture drawn on the device (a world in
    // a viewport), which the CPU would draw differently and slowly; one whose frame the CPU cannot draw within two of
    // the display's refreshes. A device begun again soon after it went doubles the next rest, up to ten times this.
    // What it costs the loop: the CPU's trial and the reading back are in slices that input cancels, the device is
    // destroyed on a thread of its own, and only the driver's letting go of the window stays: 28–80 ms (RTX 4080 under
    // X11, a 1896 × 1030 list, load 55–70), which an event arriving just then waits for. Why 4: the longest first rest
    // that leaves a window silent within 5 s, so that moment comes as seldom as it can at first; with a device begun
    // again in 200–270 ms on its own thread and 70–190 ms of the loop's at the takeover, after a few returns it comes
    // once in half a minute at most.
    double                  device_rest = 4.0;
    // Each frame waited for until the device has drawn it, and its time told (`ShownFrame::device_ms`). SDL's devices
    // have no timestamps, so what is measured is from the frame's submission to its end; the thread waits meanwhile, so
    // a frame's cost is then the CPU's and the device's one after the other — a measurement's (D-402), not a window's.
    bool                    time_device = false;
    std::string             vulkan_library;   // the Vulkan loader the GPU device uses ("" the system's)
    // A directory of effects (mrender.effect): `*.effect.xdef.json`, or
    // `*.effect.xdef.ts` read through `effect_data`; loaded with the window,
    // loaded again when a file changes. Effects are drawn by the GPU renderer;
    // the CPU renderer draws their layers without them.
    std::filesystem::path   effects;
    // How an effect module is read as its JSON (the host program's evaluator:
    // the player's TypeScript). Empty: only `.effect.xdef.json` effects.
    std::function<std::expected<std::string, std::string>(const std::filesystem::path&)> effect_data;
    // Show a runtime that exists already rather than make one (the window
    // does not own it; it must outlive the desktop).
    Runtime*                runtime = nullptr;
    // Who draws the window's frame (D-75): the system (native), or the
    // interface (framework: no system frame; a window that shows what is
    // behind where the interface draws nothing; its parts move and resize it
    // through the system, window_area_at). window.frame switches at run time.
    enum class Frame : std::uint8_t { native, framework };
    Frame                   frame = Frame::native;
    // A framework-drawn window on Linux that keeps rounded corners and a shadow of its own where a GPU device may draw:
    // on X11 the device draws it see-through. Without it, and on Wayland (where SDL's device cannot claim a see-through
    // window), such a window is opaque and square, with a one-point line and the compositor's shadow (D-187). Where no
    // device may draw (`renderer` cpu, a program without the GPU path) it is see-through in any case.
    bool                    transparent_frame = false;
    // Closing a framework-drawn window: the window is closed at once — it
    // takes no more input, which goes to what is beneath — and dissolves for
    // this long (0, or reduced motion: it simply goes).
    double                  close_dissolve = 0.24;
    // A file that keeps what the window showed as it closed: opened again at the same size, it shows that from the moment it
    // is there until its first frame — what the application reads in between is not waited for before an empty window.
    // Without one, or of another size, it shows the theme's ground. (A window whose first frames the CPU draws; none
    // elsewhere. An empty path: nothing is kept.)
    std::filesystem::path   launch_picture;
};

// A window's number in the process: given when the host makes it, never given again in a run (the first is 1).
using WindowId = std::uint32_t;

// What one more window is opened with (`Desktop::open_window`). What it does not say is the host's: the first window's
// `DesktopOptions` — its theme, renderer, background, fonts, how it follows the system, and the process's agent and
// accessibility settings, which are the process's.
struct WindowOptions {
    // The window among the process's, as an agent and a layout find it again: the name of its agent endpoint
    // (`<app>.<name>`; the first window's is `<app>`), and its `describe`'s `window`. 1–32 of [a-z0-9_-], one name per
    // window in a run; empty: `w<id>`.
    std::string name;
    std::string title = "openmui";
    Size        size{640, 480};
    std::optional<std::array<int, 2>> position;  // as DesktopOptions::position
    bool        resizable = true;
    // A child: the window it belongs to. It closes with it, and where the system has the notion (SDL's window
    // parents; Wayland's xdg_toplevel parent, macOS's child windows, Windows' owned windows) it stays above it and goes
    // with it when it is minimised. A window without a parent is a window of its own: closing the first leaves it.
    std::optional<WindowId> parent;
    // A modal child: its parent takes no input (the system's modality: SDL_SetWindowModal) until it closes.
    bool        modal = false;
    // What it leaves out is the first window's: who draws its frame, its theme, and how its frames are drawn.
    std::optional<DesktopOptions::Frame>    frame;
    std::optional<Theme>                    theme;
    std::optional<DesktopOptions::Renderer> renderer;
    std::optional<Color>                    background;
    // Show a runtime that exists already rather than make one (as DesktopOptions::runtime): a window another's
    // interface moved to keeps its own.
    Runtime*    runtime = nullptr;
};

class Desktop;

// One window of the process: the system's window, its runtime and semantic tree, its device and its agent endpoint.
// Input goes to the window the system gives it (the pointer's, the focused one's) and to the runtime of that window
// alone; what an agent gives through a window's endpoint is that window's own input. Made by the host and owned by
// it: a pointer to one is good until `Desktop::on_window_closed` has been told of it.
class DesktopWindow {
public:
    DesktopWindow(const DesktopWindow&) = delete;
    DesktopWindow& operator=(const DesktopWindow&) = delete;
    ~DesktopWindow();

    [[nodiscard]] WindowId id() const noexcept;
    // Empty for the first window.
    [[nodiscard]] const std::string& name() const noexcept;
    [[nodiscard]] std::optional<WindowId> parent() const noexcept;
    [[nodiscard]] bool modal() const noexcept;
    // Whether the system's keyboard focus is in this window (and so its runtime's focus is the person's).
    [[nodiscard]] bool focused() const noexcept;

    // Opens the window (`Desktop::step` opens the first when it is not open yet; `open_window` opens its own).
    std::expected<void, ViewFailure> open();
    [[nodiscard]] bool is_open() const noexcept;

    // The window's own interface: a node's address in it is the path from its slot, as in any runtime.
    [[nodiscard]] Runtime& runtime() noexcept;
    [[nodiscard]] semantic::Tree& tree() noexcept;
    NodeId mount(std::string_view slot, View view);
    // The interface's window, as its components read it (`omui::window()` while this window's interface runs).
    [[nodiscard]] omui::Window& interface_window() noexcept;

    // Closes the window as its close button does (window.close): at once, dissolving when the frame is the
    // interface's. Its children close with it.
    void close();
    // Whether the window is closing (closed, still dissolving).
    [[nodiscard]] bool closing() const noexcept;

    // Events as the platform would deliver them to this window: they go through the window's event queue and the
    // same translation as a person's input (automation, tests).
    void synthesize(std::span<const InputEvent> events);
    // What the window shows, read back (software rendering reads exactly).
    [[nodiscard]] std::expected<mrender::raster::Surface, ViewFailure> window_pixels();
    [[nodiscard]] float scale() const noexcept;
    // This window's agent endpoint (null: none served).
    [[nodiscard]] agent::Endpoint* endpoint() noexcept;
    // The tree as assistive technology was last told it; the adapter serving it (null: not served here, or turned off).
    [[nodiscard]] accessibility::Mirror* accessibility_mirror() noexcept;
    [[nodiscard]] accessibility::Adapter* accessibility_adapter() noexcept;
    [[nodiscard]] std::size_t frames_shown() const noexcept;
    // Whether the GPU renderer draws the frames (after open()).
    [[nodiscard]] bool gpu() const noexcept;
    // Whether a device is being made — or made, not yet taken — for a window whose frames the CPU draws meanwhile
    // (UI9, UI10): the loop takes it over between frames, woken by the device's thread.
    [[nodiscard]] bool gpu_pending() const noexcept;
    // The effect library of `effects` (null: none asked for).
    [[nodiscard]] mrender::effect::Library* effects() noexcept;

    struct Impl;

private:
    friend class Desktop;
    explicit DesktopWindow(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

// The process's host. Its single-window members (`mount`, `runtime`, `close`, `synthesize` …) are the first window's:
// a program with one window is written as it always was.
class Desktop {
public:
    explicit Desktop(DesktopOptions options = {});
    ~Desktop();
    Desktop(const Desktop&) = delete;
    Desktop& operator=(const Desktop&) = delete;

    // ── the windows ──
    // The first window: made with the host, opened by `open()` (or the loop's first turn).
    [[nodiscard]] DesktopWindow& main() noexcept;
    // One more window, opened at once, with a runtime and an agent endpoint of its own. Refused (ViewError::not_open)
    // naming the parent that is not an open window, a name another window has, a modal window without a parent.
    std::expected<DesktopWindow*, ViewFailure> open_window(WindowOptions options);
    // The open windows, the first first, in the order they were opened.
    [[nodiscard]] std::vector<DesktopWindow*> windows();
    [[nodiscard]] DesktopWindow* window(WindowId id) noexcept;
    // By its name (the first window's is empty).
    [[nodiscard]] DesktopWindow* window(std::string_view name) noexcept;
    // The window the system's keyboard focus is in; none while the program has none.
    [[nodiscard]] DesktopWindow* focused() noexcept;
    // The window that shows `slot` (a slot's name is its node's first address segment): a region of a workbench that
    // moves from one window to another is found by it, its address in the window the same.
    [[nodiscard]] DesktopWindow* window_of(std::string_view slot) noexcept;
    // ── moving a region between windows (the workbench's detach and dock) ──
    // The view at `slot` of `from` moved into a window of its own, opened for it: mounted there at the same slot — so
    // the address of a node in its window is the same, and so is its slot's `window_of` answer's — and unmounted
    // from `from`. What the view shows is the application's (its signals), so it carries over; focus and scroll
    // inside it begin again. Refused (ViewError::not_open) when `from` shows nothing at `slot`.
    std::expected<DesktopWindow*, ViewFailure> detach(DesktopWindow& from, std::string_view slot, WindowOptions options);
    // The same view moved back, or into any other window: mounted at `slot` of `to`, unmounted from `from`, which is
    // closed when it shows nothing else and is not the first window (`close_emptied`).
    std::expected<void, ViewFailure> attach(DesktopWindow& from, std::string_view slot, DesktopWindow& to, bool close_emptied = true);
    // Called when a window has closed, just before it is let go (its children were told first): the application
    // re-docks what it showed there. The window's pointer is good for this call alone.
    void on_window_closed(std::function<void(DesktopWindow&)> told);

    // ── the first window, as a program with one writes it ──
    std::expected<void, ViewFailure> open();
    [[nodiscard]] bool is_open() const noexcept;
    [[nodiscard]] Runtime& runtime() noexcept;
    [[nodiscard]] semantic::Tree& tree() noexcept;
    NodeId mount(std::string_view slot, View view);
    void close();
    [[nodiscard]] bool closing() const noexcept;
    void synthesize(std::span<const InputEvent> events);
    [[nodiscard]] std::expected<mrender::raster::Surface, ViewFailure> window_pixels();
    [[nodiscard]] float scale() const noexcept;
    [[nodiscard]] agent::Endpoint* endpoint() noexcept;
    [[nodiscard]] accessibility::Mirror* accessibility_mirror() noexcept;
    [[nodiscard]] accessibility::Adapter* accessibility_adapter() noexcept;
    [[nodiscard]] std::size_t frames_shown() const noexcept;
    [[nodiscard]] bool gpu() const noexcept;
    [[nodiscard]] bool gpu_pending() const noexcept;
    [[nodiscard]] mrender::effect::Library* effects() noexcept;

    // ── the loop ──
    // Runs until the last window closes or quit(); answers the exit code. Closing the first window leaves the windows
    // that are not its children open: the program ends with the last.
    int run();
    // One turn of the loop; `wait` sleeps until something happens in any window. False once quitting.
    bool step(bool wait = false);
    void quit(int code = 0);
    // Wakes a loop sleeping in step(true) — from any thread (after posting to a runtime's queue, say).
    void wake();

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

// The person's languages as the system's settings state them, best first
// (BCP 47 tags; empty when it says none).
[[nodiscard]] std::vector<std::string> preferred_locales();

}  // namespace omui
