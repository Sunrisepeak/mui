// omui.view:window — the window an interface is shown in (D-75), as the
// interface sees it: its state (normal, maximized, minimized, fullscreen),
// whether it is active, whether it is closing, and whether its frame is the
// interface's own (framework-drawn) or the system's. What can be done to it —
// minimize, maximize, fullscreen, close — is a verb each (`window.*`), so a
// title bar's button, a shortcut and an agent all do it the same way; a host
// implements them (WindowHost). For a framework-drawn frame the host asks
// what lies under a point (window_area_at): the edges resize, a node marked
// `window_area: "drag"` moves the window, anything that can be operated is
// the interface's.
export module omui.view:window;

import std;
import omui.core;
import :runtime;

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

    // Read by views (signals: what reads them follows the window).
    [[nodiscard]] WindowState state() const;
    [[nodiscard]] bool active() const;
    [[nodiscard]] bool closing() const;
    [[nodiscard]] bool framework_drawn() const;
    [[nodiscard]] bool transparent() const;
    [[nodiscard]] bool shown() const;
    Signal<std::string> state_name;  // "normal", "maximized", "minimized", "fullscreen"
    Signal<bool>        is_active;
    Signal<bool>        is_closing;
    Signal<bool>        is_framework;
    Signal<bool>        is_transparent;
    Signal<bool>        is_shown;

private:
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

}  // namespace omui
