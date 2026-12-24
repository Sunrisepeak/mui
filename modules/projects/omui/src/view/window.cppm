// omui.view:window — the window an interface is shown in (D-75), as the
// interface sees it: its state (normal, maximized, minimized, fullscreen),
// whether it is active, whether it is closing, and whether its frame is the
// interface's own (framework-drawn) or the system's. What can be done to it —
// minimize, maximize, fullscreen, close — is a verb each (`window.*`), so a
// title bar's button, a shortcut and an agent all do it the same way; a host
// implements them (WindowHost). For a framework-drawn frame the host asks
// what lies under a point (window_area_at): the edges resize, a node marked
// `window_area: "drag"` moves the window, anything that can be operated is
// the interface's. A title bar an application fills with its own elements
// keeps clear of the window's buttons by `bar_room`.
export module omui.view:window;

import std;
import omui.core;
import :runtime;
import :element;

export namespace omui {

enum class WindowState : std::uint8_t { normal, maximized, minimized, fullscreen };
[[nodiscard]] std::string_view name(WindowState s) noexcept;

// What a host does for the interface's window.
class WindowHost {
public:
    virtual ~WindowHost() = default;
    [[nodiscard]] virtual bool framework_drawn() const noexcept = 0;
    virtual void minimize() = 0;
    virtual void toggle_maximize() = 0;
    virtual void set_fullscreen(bool on) = 0;
    // As the system's close button: the application decides (it may keep
    // the window open to save), then the window closes.
    virtual void request_close() = 0;
    // Input goes to what lies beneath the window (while it dissolves on
    // closing); false when the system cannot.
    virtual bool pass_through(bool on) = 0;
    // Draws the frame itself (true) or has the system draw it; false when
    // this host cannot switch.
    virtual bool set_framework_drawn(bool) { return false; }

    // ── what a frame the interface draws asks of its system ──
    // Whether the system puts a window's buttons at the start of its title bar (macOS), and draws them as circles.
    [[nodiscard]] virtual bool controls_at_start() const noexcept { return false; }
    // Whether the system draws the shadow and corners of a window without its frame (macOS, Windows): the interface
    // then draws none.
    [[nodiscard]] virtual bool system_edge() const noexcept { return false; }
    // The system's menu of the window (move, resize, always on top …) at a point of the interface; false: none here.
    virtual bool show_menu(Point) { return false; }
    // How far in from the window's edge the frame the interface draws begins (its shadow's reach), logical pixels: the
    // system snaps and tiles the frame, not the shadow.
    virtual void set_shadow_reach(float) {}
    // Where the interface draws its maximize button, logical pixels (empty: none): a system that offers layouts from a
    // window's maximize button (Windows' snap layouts) is told what answers as one.
    virtual void set_maximize_button(Rect) {}
};

// The window of the interface being run on this thread. A thread shows one interface, and `window()` is its window;
// a host that shows several on one thread (omui.host.sdl3's windows: each has its own runtime) makes a `Window` for
// each and runs each interface — its mounts, its frames, what its agent asks — under a `WindowScope`, so that what
// the interface reads of its window (a frame component's state, `window.close`) is its own.
class Window {
public:
    Window();

    // A host shows the interface in a window: its verbs are added to
    // `verbs` (once) and do what the host does; state follows the host.
    void attach(WindowHost* host, Verbs& verbs);
    void detach() noexcept { host_ = nullptr; }
    [[nodiscard]] WindowHost* host() const noexcept { return host_; }

    // Set by the host as the system reports it.
    void set_state(WindowState s);
    void set_active(bool active);
    void set_closing(bool closing);
    // Whether what the interface leaves transparent shows what is behind the
    // window (a frame's shadow needs it); true until a host says otherwise.
    void set_transparent(bool transparent);
    // Whether any of it can be seen — not minimized, hidden or covered, the
    // page's tab not hidden: true until a host says otherwise. What plays
    // only to be seen (a show) holds while it is not.
    void set_shown(bool shown);
    // Whether the system holds the window at a side or a quarter of the screen (tiled): a frame has no shadow then.
    void set_tiled(bool tiled);
    // Set by the frame that draws the window's buttons: what they take at each end of the title bar, logical pixels.
    void set_bar_room(float start, float end);

    // The host program's own elements in the title bar (a development player's: what the design did, who is here), not
    // the application's: the frame builds them at the end of the bar, before the window's buttons, and counts their width
    // into `room_end`. An empty function takes them away.
    void set_tools(std::function<View()> build);
    [[nodiscard]] const std::function<View()>& tools() const noexcept { return tools_; }

    // Read by views (signals: what reads them follows the window).
    [[nodiscard]] WindowState state() const;
    [[nodiscard]] bool active() const;
    [[nodiscard]] bool closing() const;
    [[nodiscard]] bool framework_drawn() const;
    [[nodiscard]] bool transparent() const;
    [[nodiscard]] bool shown() const;
    [[nodiscard]] bool tiled() const;
    // The host's answers (false without one).
    [[nodiscard]] bool controls_at_start() const noexcept { return host_ && host_->controls_at_start(); }
    [[nodiscard]] bool system_edge() const noexcept { return host_ && host_->system_edge(); }
    // The room the window's buttons take at the two ends of a title bar that the application fills, as a bar reads it
    // to keep clear of them: {"start": s, "end": e}, logical pixels, both 0 where no buttons are drawn over it (a native
    // window, fullscreen, a page). `room_start` and `room_end` are its two numbers, followed as it changes.
    [[nodiscard]] float room_start() const;
    [[nodiscard]] float room_end() const;
    Signal<std::string> state_name;  // "normal", "maximized", "minimized", "fullscreen"
    Signal<bool>        is_active;
    Signal<bool>        is_closing;
    Signal<bool>        is_framework;
    Signal<bool>        is_transparent;
    Signal<bool>        is_shown;
    Signal<bool>        is_tiled;
    Signal<Value>       bar_room;  // a view document's host gives it to the document (a `"provided": true` signal)
    Signal<int>         tools_changes;  // counted up by set_tools: what shows the tools follows it

private:
    std::function<View()> tools_;
    WindowHost* host_ = nullptr;
};

// The window of the interface being run: the innermost `WindowScope`'s, else this thread's own.
[[nodiscard]] Window& window();

// While it lives, `window()` answers `window` on this thread. Scopes nest; each gives back what it found.
class WindowScope {
public:
    explicit WindowScope(Window& window) noexcept;
    ~WindowScope();
    WindowScope(const WindowScope&) = delete;
    WindowScope& operator=(const WindowScope&) = delete;

private:
    Window* before_;
};

// What lies under `p` (logical pixels) of a window `size` big, from the
// deepest node out: what can be operated is the interface's (a button in the
// title bar); a frame component says what its parts are (window_area); a
// node marked `window_area: "drag"` moves the window. Failing all of them, an
// edge `margin` wide resizes a normal window.
[[nodiscard]] WindowArea window_area_at(const Runtime& rt, Point p, Size size, float margin = 6);
// Whether a point of the interface moves its window: an empty part of its title bar, not what can be operated there nor
// an edge that resizes.
[[nodiscard]] bool window_drags_at(const Services& services, Point p);

}  // namespace omui
