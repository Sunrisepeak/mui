// SDL3 for omui.host.sdl3:platform. The one unit that uses SDL (imported
// as a module, mcpplibs.mwrap.sdl3; its macros as constants): everything
// leaves as openmui's own types.
module omui.host.sdl3;

import std;
import mcpplibs.mwrap.sdl3;
import omui.core;
import mrender.raster;
import mrender.vector;
import omui.view;
import mcpplibs.os;
import :platform;
using namespace mcpplibs::mwrap::sdl3::macros;

namespace omui::platform {

namespace {

// SDL is initialised while any window is open.
int            windows_open = 0;
int            holders = 0;  // hosts holding SDL for a device being made (platform::hold)
std::uint32_t  wake_event = 0;
bool           gamepads_started = false;
std::atomic<bool> sdl_ready{false};
bool           root_quieted = false;  // the root's XInput2 selection cleared since SDL's video came up (red 158)

constexpr std::array<std::pair<SDL_Keycode, Key>, 82> keymap{{
    {SDLK_A, Key::a}, {SDLK_B, Key::b}, {SDLK_C, Key::c}, {SDLK_D, Key::d}, {SDLK_E, Key::e}, {SDLK_F, Key::f},
    {SDLK_G, Key::g}, {SDLK_H, Key::h}, {SDLK_I, Key::i}, {SDLK_J, Key::j}, {SDLK_K, Key::k}, {SDLK_L, Key::l},
    {SDLK_M, Key::m}, {SDLK_N, Key::n}, {SDLK_O, Key::o}, {SDLK_P, Key::p}, {SDLK_Q, Key::q}, {SDLK_R, Key::r},
    {SDLK_S, Key::s}, {SDLK_T, Key::t}, {SDLK_U, Key::u}, {SDLK_V, Key::v}, {SDLK_W, Key::w}, {SDLK_X, Key::x},
    {SDLK_Y, Key::y}, {SDLK_Z, Key::z},
    {SDLK_0, Key::digit0}, {SDLK_1, Key::digit1}, {SDLK_2, Key::digit2}, {SDLK_3, Key::digit3}, {SDLK_4, Key::digit4},
    {SDLK_5, Key::digit5}, {SDLK_6, Key::digit6}, {SDLK_7, Key::digit7}, {SDLK_8, Key::digit8}, {SDLK_9, Key::digit9},
    {SDLK_F1, Key::f1}, {SDLK_F2, Key::f2}, {SDLK_F3, Key::f3}, {SDLK_F4, Key::f4}, {SDLK_F5, Key::f5}, {SDLK_F6, Key::f6},
    {SDLK_F7, Key::f7}, {SDLK_F8, Key::f8}, {SDLK_F9, Key::f9}, {SDLK_F10, Key::f10}, {SDLK_F11, Key::f11}, {SDLK_F12, Key::f12},
    {SDLK_RETURN, Key::enter}, {SDLK_KP_ENTER, Key::enter}, {SDLK_ESCAPE, Key::escape}, {SDLK_BACKSPACE, Key::backspace},
    {SDLK_TAB, Key::tab}, {SDLK_SPACE, Key::space}, {SDLK_MINUS, Key::minus}, {SDLK_EQUALS, Key::equal},
    {SDLK_LEFTBRACKET, Key::left_bracket}, {SDLK_RIGHTBRACKET, Key::right_bracket}, {SDLK_BACKSLASH, Key::backslash},
    {SDLK_SEMICOLON, Key::semicolon}, {SDLK_APOSTROPHE, Key::apostrophe}, {SDLK_GRAVE, Key::grave}, {SDLK_COMMA, Key::comma},
    {SDLK_PERIOD, Key::period}, {SDLK_SLASH, Key::slash}, {SDLK_INSERT, Key::insert}, {SDLK_DELETE, Key::delete_},
    {SDLK_HOME, Key::home}, {SDLK_END, Key::end}, {SDLK_PAGEUP, Key::page_up}, {SDLK_PAGEDOWN, Key::page_down},
    {SDLK_LEFT, Key::left}, {SDLK_RIGHT, Key::right}, {SDLK_UP, Key::up}, {SDLK_DOWN, Key::down},
    {SDLK_CAPSLOCK, Key::caps_lock}, {SDLK_PRINTSCREEN, Key::print_screen}, {SDLK_SCROLLLOCK, Key::scroll_lock},
    {SDLK_PAUSE, Key::pause}, {SDLK_APPLICATION, Key::menu}, {SDLK_LSHIFT, Key::shift}, {SDLK_LCTRL, Key::control},
}};

Key key_of(SDL_Keycode k) {
    switch (k) {
        case SDLK_RSHIFT: return Key::shift;
        case SDLK_RCTRL: return Key::control;
        case SDLK_LALT:
        case SDLK_RALT: return Key::alt;
        case SDLK_LGUI:
        case SDLK_RGUI: return Key::meta;
        default: break;
    }
    for (const auto& [sdl, key] : keymap)
        if (sdl == k) return key;
    return Key::unknown;
}

SDL_Keycode keycode_of(Key k) {
    switch (k) {
        case Key::alt: return SDLK_LALT;
        case Key::meta: return SDLK_LGUI;
        default: break;
    }
    for (const auto& [sdl, key] : keymap)
        if (key == k) return sdl;
    return SDLK_UNKNOWN;
}

Modifiers mods_of(SDL_Keymod m) {
    Modifiers out;
    if (m & SDL_KMOD_SHIFT) out = out | Modifier::shift;
    if (m & SDL_KMOD_CTRL) out = out | Modifier::ctrl;
    if (m & SDL_KMOD_ALT) out = out | Modifier::alt;
    if (m & SDL_KMOD_GUI) out = out | Modifier::meta;
    return out;
}

SDL_Keymod keymod_of(Modifiers m) {
    SDL_Keymod out = SDL_KMOD_NONE;
    if (m.has(Modifier::shift)) out |= SDL_KMOD_LSHIFT;
    if (m.has(Modifier::ctrl)) out |= SDL_KMOD_LCTRL;
    if (m.has(Modifier::alt)) out |= SDL_KMOD_LALT;
    if (m.has(Modifier::meta)) out |= SDL_KMOD_LGUI;
    return out;
}

MouseButton button_of(std::uint8_t b) {
    switch (b) {
        case SDL_BUTTON_LEFT: return MouseButton::left;
        case SDL_BUTTON_RIGHT: return MouseButton::right;
        case SDL_BUTTON_MIDDLE: return MouseButton::middle;
        case SDL_BUTTON_X1: return MouseButton::back;
        case SDL_BUTTON_X2: return MouseButton::forward;
        default: return MouseButton::none;
    }
}

std::uint8_t sdl_button_of(MouseButton b) {
    switch (b) {
        case MouseButton::left: return SDL_BUTTON_LEFT;
        case MouseButton::right: return SDL_BUTTON_RIGHT;
        case MouseButton::middle: return SDL_BUTTON_MIDDLE;
        case MouseButton::back: return SDL_BUTTON_X1;
        case MouseButton::forward: return SDL_BUTTON_X2;
        case MouseButton::none: break;
    }
    return 0;
}

std::uint32_t buttons_of(SDL_MouseButtonFlags state) {
    std::uint32_t out = 0;
    for (int b = 1; b <= 5; ++b)
        if (state & SDL_BUTTON_MASK(b)) out |= 1u << (b - 1);
    return out;
}

constexpr float wheel_line = 40;  // logical pixels per wheel notch

// ── gamepads: SDL's standard mapping (its database of devices) to the spec's set ──
std::optional<GamepadButton> pad_button_of(std::uint8_t b) {
    switch (static_cast<SDL_GamepadButton>(b)) {
        case SDL_GAMEPAD_BUTTON_SOUTH: return GamepadButton::south;
        case SDL_GAMEPAD_BUTTON_EAST: return GamepadButton::east;
        case SDL_GAMEPAD_BUTTON_WEST: return GamepadButton::west;
        case SDL_GAMEPAD_BUTTON_NORTH: return GamepadButton::north;
        case SDL_GAMEPAD_BUTTON_BACK: return GamepadButton::back;
        case SDL_GAMEPAD_BUTTON_GUIDE: return GamepadButton::guide;
        case SDL_GAMEPAD_BUTTON_START: return GamepadButton::start;
        case SDL_GAMEPAD_BUTTON_LEFT_STICK: return GamepadButton::left_stick;
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return GamepadButton::right_stick;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return GamepadButton::left_shoulder;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return GamepadButton::right_shoulder;
        case SDL_GAMEPAD_BUTTON_DPAD_UP: return GamepadButton::dpad_up;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return GamepadButton::dpad_down;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return GamepadButton::dpad_left;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return GamepadButton::dpad_right;
        default: return std::nullopt;  // paddles, touchpad, misc: not in the standard set
    }
}

std::optional<GamepadAxis> pad_axis_of(std::uint8_t a) {
    switch (static_cast<SDL_GamepadAxis>(a)) {
        case SDL_GAMEPAD_AXIS_LEFTX: return GamepadAxis::left_x;
        case SDL_GAMEPAD_AXIS_LEFTY: return GamepadAxis::left_y;
        case SDL_GAMEPAD_AXIS_RIGHTX: return GamepadAxis::right_x;
        case SDL_GAMEPAD_AXIS_RIGHTY: return GamepadAxis::right_y;
        case SDL_GAMEPAD_AXIS_LEFT_TRIGGER: return GamepadAxis::left_trigger;
        case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: return GamepadAxis::right_trigger;
        default: return std::nullopt;
    }
}

// The open gamepads (SDL's joystick instance id is the event's device: one
// connection, never reused) and what the reader made of them.
struct Pads {
    std::vector<std::pair<SDL_JoystickID, SDL_Gamepad*>> open;
    GamepadReader                                         reader;

    void close_all() {
        for (auto& [id, pad] : open) SDL_CloseGamepad(pad);
        open.clear();
        reader = {};
    }
};
Pads pads;

}  // namespace

struct Window {
    SDL_Window*             window = nullptr;
    SDL_Renderer*           renderer = nullptr;
    SDL_Texture*            texture = nullptr;
    int                     tw = 0, th = 0;
    bool                    framebuffer = false;  // frames copied into the window's surface (no renderer)
    bool                    shown = false;        // a frame is there (read back from it)
    SDL_Surface*            surface = nullptr;    // the framebuffer the frame shown last went into
    std::vector<SDL_Rect>   bands;                // the bands sent last
    std::unordered_map<std::string, SDL_Cursor*> cursors;
    std::string             shape = "default";
    bool                    typing = false;
    std::deque<std::string> synthesized_text;  // text of synthesized events, alive until polled
    std::vector<InputEvent> synthesized_pads;  // gamepad events as given, delivered at the next poll
    std::function<WindowArea(Point)> hit;      // a frameless window's parts (set_hit_test)
    WindowArea              pointed = WindowArea::client;  // what `hit` said last, and where (logical pixels)
    Point                   pointed_at{};
    // X11: the last two presses the server told, the newer last, and when the one last answered was (its milliseconds).
    std::array<std::optional<system::Press>, 2> presses{};
    unsigned long           answered = 0;
    std::uint32_t           reach = 0;         // the shadow's reach told to the window manager, pixels
    bool                    alpha = false;     // X11: made with a visual that has an alpha channel
    system::X11             x11{};             // X11: the window's display and id
    std::uint64_t           counter = 0;       // ... its resize handshake's counter (platform.cppm)
    std::int64_t            asked = 0;         // ... the number the manager said, until the window has its new size
    std::int64_t            due = 0;           // ... the new size is there: the frame to be drawn answers it
    std::int64_t            answering = 0;     // ... taken with the turn's events, set once its frame is shown
    std::uint32_t           ground = 0;        // ... what the server shows where no frame is (0: nothing said)

    // Window coordinates → logical pixels.
    [[nodiscard]] float to_logical() const {
        const float density = SDL_GetWindowPixelDensity(window);
        const float scale = SDL_GetWindowDisplayScale(window);
        return scale > 0 ? density / scale : 1.0f;
    }
};

namespace {

// The windows that answer the X11 resize handshake: what SDL's event hook reads for each (on the thread that pumps).
std::vector<Window*> listening;

bool x11_events(void*, XEvent* event) {
    for (Window* w : listening) {
        // One press may be told twice — by the mouse and by its device, the one held back while the window manager looks at
        // it — however far apart the two arrive: it is told by when it was made.
        if (const auto press = system::press_news(w->x11, event); press && (!w->presses[1] || w->presses[1]->at != press->at))
            w->presses = {w->presses[1], press};
        const system::ResizeNews news = system::resize_news(w->x11, event);
        if (news.asked) w->asked = *news.asked;
        if (news.configured && w->asked) {
            w->due = std::exchange(w->asked, 0);
            wake();  // a size that changes nothing sends no event of SDL's
        }
    }
    return true;  // SDL reads it too
}

}  // namespace

void WindowDeleter::operator()(Window* w) const noexcept {
    if (!w) return;
    if (std::erase(listening, w) > 0) system::resize_forget(w->x11, w->counter);
    for (auto& [name, c] : w->cursors) SDL_DestroyCursor(c);
    if (w->texture) SDL_DestroyTexture(w->texture);
    if (w->renderer) SDL_DestroyRenderer(w->renderer);
    if (w->window) SDL_DestroyWindow(w->window);
    delete w;
    --windows_open;
    stop();
}

std::expected<void, std::string> start(std::string_view video_driver) {
    if (sdl_ready) return {};
    // A driver the program names wins over SDL_VIDEO_DRIVER in the
    // environment (CI's offscreen): macOS's GPU windows need cocoa's
    // Metal views whatever the rest of the run uses.
    const std::string driver(video_driver);
    if (!driver.empty()) SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, driver.c_str(), SDL_HINT_OVERRIDE);
    SDL_SetHint(SDL_HINT_IME_IMPLEMENTED_UI, "composition");  // omui draws the preedit itself
    const bool initialised = SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
    if (!driver.empty()) SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
    if (!initialised) return std::unexpected(std::format("SDL_Init: {}", SDL_GetError()));
    wake_event = SDL_RegisterEvents(1);
    sdl_ready = true;
    return {};
}

// Gamepads, hot-plugged, through SDL's mapping database: started when the application takes their input; the pads
// already connected come as added events. A machine without the subsystem (or without permission) simply has none.
void start_gamepads() {
    if (!sdl_ready || gamepads_started) return;
    gamepads_started = true;
    (void)SDL_InitSubSystem(SDL_INIT_GAMEPAD);
}

void hold() { ++holders; }

void release() {
    if (holders > 0) --holders;
    stop();
}

// What this host brought up of SDL is given back, no more: others in the program hold parts of it by SDL's own count (a
// device made beside the window's holds its video, and the driver's library with it), and SDL ends with the last of them.
void stop() {
    if (!sdl_ready || windows_open != 0 || holders != 0) return;
    pads.close_all();
    if (gamepads_started) SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    sdl_ready = gamepads_started = root_quieted = false;
    SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
    if (SDL_WasInit(0) == 0) SDL_Quit();
}

namespace {

// The video drivers whose windows keep a framebuffer in memory (else a renderer, as asked).
constexpr std::array framebuffer_drivers{std::string_view("offscreen"), std::string_view("x11"), std::string_view("windows"),
                                         std::string_view("dummy"), std::string_view("emscripten")};

std::string_view video_driver() {
    const char* name = SDL_GetCurrentVideoDriver();
    return name ? std::string_view(name) : std::string_view();
}

}  // namespace

bool claims_see_through() { return video_driver() == "x11"; }

bool own_framebuffer() { return sdl_ready && std::ranges::contains(framebuffer_drivers, video_driver()); }

void release_framebuffer(Window& w) {
    if (!w.framebuffer) return;
    (void)SDL_DestroyWindowSurface(w.window);
    w.surface = nullptr;
    w.framebuffer = false;
    w.shown = false;  // nothing to read back from it any more
}

bool take_framebuffer(Window& w) {
    if (!w.framebuffer) w.framebuffer = !w.renderer && own_framebuffer();
    return w.framebuffer;
}

namespace {

// A window surface that holds a whole frame is marked: SDL makes a new one, blank, when the window's size changes, and
// sent as it is (at the next exposure) it would show black where the window has been made larger.
constexpr const char* holding = "omui.holds_a_frame";

// The window's surface, of the window's size now. SDL keeps a surface it made while it holds it valid, but the image
// behind it (X11's: shared memory) has the size the window had when it was made: where the two differ, sending the whole
// window asks the server for more than the image holds (BadValue from MIT-SHM, which ends the program), so it is made
// again. A surface made anew holds no frame: nothing of it has been shown.
SDL_Surface* window_surface(Window& w) {
    SDL_Surface* surface = SDL_GetWindowSurface(w.window);
    int width = 0, height = 0;
    if (surface && SDL_GetWindowSizeInPixels(w.window, &width, &height) && (surface->w != width || surface->h != height)) {
        (void)SDL_DestroyWindowSurface(w.window);
        surface = SDL_GetWindowSurface(w.window);
    }
    if (surface && !SDL_GetBooleanProperty(SDL_GetSurfaceProperties(surface), holding, false)) w.shown = false;
    return surface;
}

// Red 158: SDL's X11 driver asks the X server at its start for XInput2's raw motion, raw buttons and raw touches on
// the root window, for every master device (SDL_x11xinput2.c, X11_InitXinput2; SDL 3.4.18 and its main of
// 2026-11): every movement of the pointer anywhere on the desktop is sent to the program and wakes its loop, which
// has nothing to do with it. SDL needs them for two things only: its relative mode (the pointer locked: the hand's
// movement is read from raw motion) and the cache of SDL_GetGlobalMouseState, which this host does not use. A
// window's own input comes through the window's own selection (its motion, buttons, wheel, touches, enter and leave,
// and the implicit grab of a press that follows a drag outside it). So once SDL's video is up the root's selection
// for the master devices is cleared, and raw motion is asked for again only while the pointer is locked. The
// selection is XInput2's (libXi, which SDL has loaded for itself), spoken here as pass_through speaks the Shape
// extension; upstream SDL is to select them only while they are needed (README).
struct RootSelection {
    struct Mask {  // XIEventMask
        int            deviceid;
        int            mask_len;
        unsigned char* mask;
    };
    unsigned long (*default_root)(void*) = nullptr;              // XDefaultRootWindow: the root's XID
    int (*select)(void*, unsigned long, Mask*, int) = nullptr;   // XISelectEvents
    int (*flush)(void*) = nullptr;                               // XFlush
};

const RootSelection* root_selection() {
    namespace library = mcpplibs::os::library;
    static const auto xi = library::open("libXi.so.6");
    static const auto x11 = library::open("libX11.so.6");
    static const RootSelection found = [] {
        RootSelection made;
        if (!xi || !x11) return made;
        made.select = reinterpret_cast<int (*)(void*, unsigned long, RootSelection::Mask*, int)>(xi->symbol("XISelectEvents"));
        made.default_root = reinterpret_cast<unsigned long (*)(void*)>(x11->symbol("XDefaultRootWindow"));
        made.flush = reinterpret_cast<int (*)(void*)>(x11->symbol("XFlush"));
        return made;
    }();
    return found.select && found.default_root && found.flush ? &found : nullptr;
}

// A window about to be shown says it does not want the keyboard (EWMH: _NET_WM_USER_TIME of 0 — "the window is not to be
// focused when it is mapped"), which SDL's X11 driver leaves unsaid (SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN has no effect in
// its X11_ShowWindow). Elsewhere SDL's hint does it (Windows, macOS), or the compositor decides (Wayland).
void ask_no_keyboard(SDL_Window* window) {
    if (video_driver() != "x11" || !window) return;
    namespace library = mcpplibs::os::library;
    static const auto x11 = library::open("libX11.so.6");
    if (!x11) return;
    const auto intern = reinterpret_cast<unsigned long (*)(void*, const char*, int)>(x11->symbol("XInternAtom"));
    const auto change = reinterpret_cast<int (*)(void*, unsigned long, unsigned long, unsigned long, int, int, const unsigned char*, int)>(x11->symbol("XChangeProperty"));
    const SDL_PropertiesID props = SDL_GetWindowProperties(window);
    void* display = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
    const auto id = static_cast<unsigned long>(SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
    if (!intern || !change || !display || !id) return;
    constexpr unsigned long cardinal = 6;  // XA_CARDINAL
    constexpr unsigned long never = 0;
    change(display, id, intern(display, "_NET_WM_USER_TIME", 0), cardinal, 32, 0, reinterpret_cast<const unsigned char*>(&never), 1);
}

system::X11 x11_of(SDL_Window* window) {
    const SDL_PropertiesID props = SDL_GetWindowProperties(window);
    return {SDL_GetPointerProperty(props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr),
            static_cast<unsigned long>(SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0))};
}

void* hwnd_of(SDL_Window* window) { return SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr); }
void* nswindow_of(SDL_Window* window) { return SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr); }

// A window without the system's frame: macOS keeps the system's own with its title bar clear over the content, Windows
// keeps its frame's shadow and corners; elsewhere the window has none and shows what is behind what the interface leaves clear.
void system_edge(SDL_Window* window) {
    if (video_driver() == "cocoa") system::cocoa_frame(nswindow_of(window), true);
    if (video_driver() == "windows") system::keep_shadow(hwnd_of(window));
}

// Where a run beside a person's work puts its windows (`OMUI_OPEN_AT=x,y`), where a display has that place.
std::optional<std::array<int, 2>> open_at() {
    const auto asked = mcpplibs::os::env::get("OMUI_OPEN_AT");
    if (!asked) return std::nullopt;
    std::array<int, 2> at{};
    const char* const end = asked->data() + asked->size();
    const auto first = std::from_chars(asked->data(), end, at[0]);
    if (first.ec != std::errc{} || first.ptr == end || *first.ptr != ',' || std::from_chars(first.ptr + 1, end, at[1]).ec != std::errc{}) return std::nullopt;
    int count = 0;
    bool there = false;
    if (SDL_DisplayID* displays = SDL_GetDisplays(&count)) {
        for (int index = 0; index < count; ++index)
            if (SDL_Rect bounds; SDL_GetDisplayBounds(displays[index], &bounds))
                there = there || (at[0] >= bounds.x && at[1] >= bounds.y && at[0] < bounds.x + bounds.w && at[1] < bounds.y + bounds.h);
        SDL_free(displays);
    }
    return there ? std::optional(at) : std::nullopt;
}

// The root's XInput2 selection for the master devices: raw motion while `locked`, else none. Whether it was set.
bool select_root_motion(SDL_Window* window, bool locked) {
    if (video_driver() != "x11" || !window) return false;
    const RootSelection* selection = root_selection();
    void* display = SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
    if (!selection || !display) return false;
    constexpr int all_master_devices = 1;  // XIAllMasterDevices
    constexpr int raw_motion = 17;         // XI_RawMotion
    std::array<unsigned char, 4> bits{};
    if (locked) bits[raw_motion >> 3] = static_cast<unsigned char>(1u << (raw_motion & 7));
    RootSelection::Mask mask{all_master_devices, static_cast<int>(bits.size()), bits.data()};
    const unsigned long root = selection->default_root(display);
    const bool selected = selection->select(display, root, &mask, 1) == 0;
    (void)selection->flush(display);
    return selected;
}

}  // namespace

std::expected<WindowPtr, std::string> open(const WindowOptions& o) {
    if (auto started = start(o.video_driver); !started) return std::unexpected(started.error());
    ++windows_open;
    WindowPtr w(new Window);
    SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (o.resizable) flags |= SDL_WINDOW_RESIZABLE;
    if (o.framework && video_driver() != "cocoa") flags |= SDL_WINDOW_BORDERLESS;
    // X11 shows what is behind a window where its visual has an alpha channel (below); SDL's own flag is not set there,
    // which would keep a GPU device from claiming it.
    if (o.framework && o.see_through && video_driver() != "cocoa" && video_driver() != "windows" && video_driver() != "x11")
        flags |= SDL_WINDOW_TRANSPARENT;
    if (!o.focusable) flags |= SDL_WINDOW_NOT_FOCUSABLE;
    const auto beside = open_at();
    const bool quiet = o.quiet || beside.has_value();
    if (quiet) SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    if (o.hidden || quiet) flags |= SDL_WINDOW_HIDDEN;  // (quiet: shown below, once it has said so)
    // The software renderer draws into the window's surface and needs no GPU
    // context; saying so stops SDL on macOS from implying OpenGL for any
    // driver that has it — the offscreen driver's is EGL, which macOS lacks.
    // The window's own framebuffer: where the video driver keeps one in memory (else a renderer, as asked).
    const std::string_view video = video_driver();
    const bool framebuffer = !o.gpu && o.framebuffer && std::ranges::contains(framebuffer_drivers, video);
    const bool software = !o.gpu && (o.render_driver == "software" || framebuffer);
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, o.title.c_str());
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, static_cast<Sint64>(o.size.width));
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, static_cast<Sint64>(o.size.height));
    if (const auto& at = o.position ? o.position : beside; at) {
        SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER, static_cast<Sint64>((*at)[0]));
        SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, static_cast<Sint64>((*at)[1]));
    }
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, static_cast<Sint64>(flags));
    // The window's graphics are someone else's: the software renderer draws
    // into its surface, and a GPU device claims it (Metal views, Vulkan
    // surfaces) — so SDL loads no default backend (OpenGL on macOS) for it.
    if (software || o.gpu) SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_EXTERNAL_GRAPHICS_CONTEXT_BOOLEAN, true);
    // A see-through window on X11: a visual with an alpha channel (where the server has one), which SDL chooses by
    // itself for OpenGL windows alone. The compositor blends what is drawn there, premultiplied, whoever draws it.
    const std::optional<unsigned long> alpha = o.framework && o.see_through && video == "x11" ? system::alpha_visual() : std::nullopt;
    if (alpha) SDL_SetHint(SDL_HINT_VIDEO_X11_WINDOW_VISUALID, std::to_string(*alpha).c_str());
    w->window = SDL_CreateWindowWithProperties(props);
    if (alpha) SDL_ResetHint(SDL_HINT_VIDEO_X11_WINDOW_VISUALID);
    w->alpha = alpha.has_value();
    SDL_DestroyProperties(props);
    if (!w->window) return std::unexpected(std::format("SDL_CreateWindow: {}", SDL_GetError()));
    // The size asked for is logical (DesktopOptions::size). Where window coordinates are the screen's pixels (X11,
    // Windows) a display scaled up takes as many more of them.
    if (const float density = SDL_GetWindowPixelDensity(w->window); density > 0) {
        if (const float per = SDL_GetWindowDisplayScale(w->window) / density; per > 1.001f)
            SDL_SetWindowSize(w->window, static_cast<int>(std::lround(o.size.width * per)), static_cast<int>(std::lround(o.size.height * per)));
    }
    // A child, and modal: the system keeps it with its parent (SDL's window parents), and the parent takes no input.
    if (o.parent && o.parent->window) {
        if (!SDL_SetWindowParent(w->window, o.parent->window)) mlibs::log::warn("the window's parent: {}", SDL_GetError());
        else if (o.modal && !SDL_SetWindowModal(w->window, true)) mlibs::log::warn("a modal window: {}", SDL_GetError());
    }
    if (o.framework) system_edge(w->window);
    if (video_driver() == "x11") {
        w->x11 = x11_of(w->window);
        system::name_window(w->x11, o.title);
        w->counter = system::resize_counter(w->x11);
        listening.push_back(w.get());
        SDL_SetX11EventHook(&x11_events, nullptr);
    }
    if (quiet) {
        ask_no_keyboard(w->window);
        if (!o.hidden) SDL_ShowWindow(w->window);
    }
    // The pointer's movement elsewhere on the desktop not sent to this program (red 158).
    if (!root_quieted) root_quieted = select_root_motion(w->window, false);
    // A software renderer draws into the window's framebuffer, which SDL by
    // default backs with an accelerated renderer — loading the GPU drivers
    // (EGL, GL, Vulkan) for a window that asked for none. Kept in memory where
    // the video driver has a framebuffer of its own; cocoa, Wayland, KMS/DRM
    // and Android have none, and there the accelerated one is the only one
    // (red 55: "Window framebuffer support not available" under cocoa).
    if (software) {
        if (std::ranges::contains(framebuffer_drivers, video)) SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0");
        else SDL_ResetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION);
    }
    if (o.gpu) return w;  // the GPU device claims it and presents
    if (framebuffer) {
        w->framebuffer = true;  // presents into its surface
        return w;
    }
    w->renderer = SDL_CreateRenderer(w->window, o.render_driver.empty() ? nullptr : o.render_driver.c_str());
    if (!w->renderer) return std::unexpected(std::format("SDL_CreateRenderer: {}", SDL_GetError()));
    if (o.vsync) SDL_SetRenderVSync(w->renderer, 1);
    return w;
}

// ── the window as a window (D-75) ──

WindowState state(Window& w) {
    const SDL_WindowFlags f = SDL_GetWindowFlags(w.window);
    if (f & SDL_WINDOW_FULLSCREEN) return WindowState::fullscreen;
    if (f & SDL_WINDOW_MINIMIZED) return WindowState::minimized;
    if (f & SDL_WINDOW_MAXIMIZED) return WindowState::maximized;
    return WindowState::normal;
}

void minimize(Window& w) { SDL_MinimizeWindow(w.window); }

void show(Window& w) { SDL_ShowWindow(w.window); }

void* native_window(Window& w) {
    const SDL_PropertiesID props = SDL_GetWindowProperties(w.window);
    const char* name = SDL_GetCurrentVideoDriver();
    const std::string_view driver = name ? name : "";
    if (driver == "windows") return SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
    if (driver == "cocoa") return SDL_GetPointerProperty(props, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
    return nullptr;
}

void toggle_maximize(Window& w) {
    if (SDL_GetWindowFlags(w.window) & SDL_WINDOW_MAXIMIZED) SDL_RestoreWindow(w.window);
    else SDL_MaximizeWindow(w.window);
}

void set_fullscreen(Window& w, bool on) { SDL_SetWindowFullscreen(w.window, on); }

void set_framed(Window& w, bool framed) {
    if (video_driver() == "cocoa") system::cocoa_frame(nswindow_of(w.window), !framed);
    else SDL_SetWindowBordered(w.window, framed);
    if (framed) (void)set_hit_test(w, {});
    else if (video_driver() == "windows") system::keep_shadow(hwnd_of(w.window));
}

bool transparent(Window& w) {
    if (video_driver() == "x11") return w.alpha && system::composited(x11_of(w.window));
    return (SDL_GetWindowFlags(w.window) & SDL_WINDOW_TRANSPARENT) != 0;
}

bool tiled(Window& w) {
    if (video_driver() == "x11") return system::tiled(x11_of(w.window));
    if (video_driver() == "windows") return system::arranged(hwnd_of(w.window));
    return false;
}

bool window_menu(Window& w, Point at) {
    const float k = w.to_logical();
    return SDL_ShowWindowSystemMenu(w.window, static_cast<int>(std::lround(at.x / k)), static_cast<int>(std::lround(at.y / k)));
}

void shadow_reach(Window& w, float reach) {
    if (video_driver() != "x11") return;
    const auto pixels = static_cast<std::uint32_t>(std::lround(std::max(0.0f, reach) * pixel_scale(w)));
    if (pixels == w.reach) return;
    w.reach = pixels;
    system::frame_extents(x11_of(w.window), pixels);
}

void answer_resize(Window& w) {
    if (w.answering) system::resize_answer(w.x11, w.counter, std::exchange(w.answering, 0));
}

void set_ground(Window& w, Color ground) {
    if (video_driver() != "x11") return;
    const auto byte = [](float v) { return static_cast<std::uint32_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    const std::uint32_t argb = 0xff000000u | (byte(ground.r) << 16) | (byte(ground.g) << 8) | byte(ground.b);
    if (argb == w.ground) return;
    w.ground = argb;
    system::ground(w.x11, argb);
}

void maximize_button(Window& w, Rect at) {
    if (video_driver() != "windows") return;
    const float k = w.to_logical();
    const auto pixel = [k](float v) { return static_cast<int>(std::lround(v / k)); };
    const bool none = at.width <= 0 || at.height <= 0;
    system::maximize_button(hwnd_of(w.window), none ? std::array<int, 4>{}
                                                    : std::array<int, 4>{pixel(at.x), pixel(at.y), pixel(at.x + at.width), pixel(at.y + at.height)});
}

namespace {

SDL_HitTestResult hit_area(SDL_Window*, const SDL_Point* area, void* data) {
    Window& w = *static_cast<Window*>(data);
    if (!w.hit) return SDL_HITTEST_NORMAL;
    const float k = w.to_logical();
    w.pointed_at = {static_cast<float>(area->x) * k, static_cast<float>(area->y) * k};
    w.pointed = w.hit(w.pointed_at);
    switch (w.pointed) {
        case WindowArea::drag: return SDL_HITTEST_DRAGGABLE;
        case WindowArea::resize_top_left: return SDL_HITTEST_RESIZE_TOPLEFT;
        case WindowArea::resize_top: return SDL_HITTEST_RESIZE_TOP;
        case WindowArea::resize_top_right: return SDL_HITTEST_RESIZE_TOPRIGHT;
        case WindowArea::resize_right: return SDL_HITTEST_RESIZE_RIGHT;
        case WindowArea::resize_bottom_right: return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
        case WindowArea::resize_bottom: return SDL_HITTEST_RESIZE_BOTTOM;
        case WindowArea::resize_bottom_left: return SDL_HITTEST_RESIZE_BOTTOMLEFT;
        case WindowArea::resize_left: return SDL_HITTEST_RESIZE_LEFT;
        case WindowArea::client: break;
    }
    return SDL_HITTEST_NORMAL;
}

}  // namespace

bool set_hit_test(Window& w, std::function<WindowArea(Point)> hit) {
    w.hit = std::move(hit);
    return SDL_SetWindowHitTest(w.window, w.hit ? &hit_area : nullptr, &w);
}

// Input to what lies beneath: what each system calls it, through its own
// libraries, loaded when needed (no system header is included here).
bool pass_through(Window& w, bool on) {
    namespace library = mcpplibs::os::library;
    const SDL_PropertiesID props = SDL_GetWindowProperties(w.window);
    const char* name = SDL_GetCurrentVideoDriver();
    const std::string_view driver = name ? name : "";
    if (driver == "windows") {
        // A layered window that is transparent to the mouse (WS_EX_LAYERED |
        // WS_EX_TRANSPARENT), kept fully visible (SetLayeredWindowAttributes).
        constexpr int gwl_exstyle = -20;
        constexpr std::intptr_t ws_ex_transparent = 0x20, ws_ex_layered = 0x80000;
        constexpr std::uint32_t lwa_alpha = 0x2;
        static const auto user32 = library::open("user32.dll");
        void* hwnd = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
        if (!hwnd || !user32) return false;
        auto get = user32->function<std::intptr_t(void*, int)>("GetWindowLongPtrW");
        auto set = user32->function<std::intptr_t(void*, int, std::intptr_t)>("SetWindowLongPtrW");
        auto layered = user32->function<int(void*, std::uint32_t, std::uint8_t, std::uint32_t)>("SetLayeredWindowAttributes");
        if (!get || !set || !layered) return false;
        const std::intptr_t style = get(hwnd, gwl_exstyle);
        if (on) {
            set(hwnd, gwl_exstyle, style | ws_ex_layered | ws_ex_transparent);
            layered(hwnd, 0, 255, lwa_alpha);
        } else {
            set(hwnd, gwl_exstyle, style & ~ws_ex_transparent);
        }
        return true;
    }
    if (driver == "cocoa") {
        // [window setIgnoresMouseEvents:on]
        void* window = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
        auto send = reinterpret_cast<void (*)(void*, void*, signed char)>(library::process_symbol("objc_msgSend"));
        auto selector = reinterpret_cast<void* (*)(const char*)>(library::process_symbol("sel_registerName"));
        if (!window || !send || !selector) return false;
        send(window, selector("setIgnoresMouseEvents:"), on ? 1 : 0);
        return true;
    }
    if (driver == "x11") {
        // An empty input shape (the X Shape extension), or the default again.
        constexpr int shape_input = 2, shape_set = 0, unsorted = 0;
        static const auto xext = library::open("libXext.so.6");
        void* display = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
        const auto window = static_cast<unsigned long>(SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
        if (!display || !window || !xext) return false;
        auto rectangles = xext->function<void(void*, unsigned long, int, int, int, void*, int, int, int)>("XShapeCombineRectangles");
        auto mask = xext->function<void(void*, unsigned long, int, int, int, unsigned long, int)>("XShapeCombineMask");
        auto flush = reinterpret_cast<int (*)(void*)>(library::process_symbol("XFlush"));
        if (!rectangles || !mask) return false;
        if (on) rectangles(display, window, shape_input, 0, 0, nullptr, 0, shape_set, unsorted);
        else mask(display, window, shape_input, 0, 0, 0, shape_set);
        if (flush) flush(display);
        return true;
    }
    return false;  // Wayland has no way for a client to say it (SDL's protocols), offscreen nothing beneath
}

std::vector<std::string> preferred_locales() {
    std::vector<std::string> out;
    int count = 0;
    SDL_Locale** locales = SDL_GetPreferredLocales(&count);
    if (!locales) return out;
    for (int i = 0; i < count; ++i) {
        if (!locales[i] || !locales[i]->language) continue;
        out.push_back(locales[i]->country ? std::format("{}-{}", locales[i]->language, locales[i]->country) : std::string(locales[i]->language));
    }
    SDL_free(locales);
    return out;
}

std::optional<bool> system_dark() {
    if (!sdl_ready) return std::nullopt;
    switch (SDL_GetSystemTheme()) {
        case SDL_SYSTEM_THEME_DARK: return true;
        case SDL_SYSTEM_THEME_LIGHT: return false;
        default: return std::nullopt;
    }
}

double refresh_hz(Window& w) {
    const SDL_DisplayID display = SDL_GetDisplayForWindow(w.window);
    const SDL_DisplayMode* mode = display ? SDL_GetCurrentDisplayMode(display) : nullptr;
    return mode && mode->refresh_rate > 0 ? static_cast<double>(mode->refresh_rate) : 0.0;
}

bool held_to_refresh(Window& w) { return !w.framebuffer; }

bool has_keyboard_focus(Window& w) { return SDL_GetKeyboardFocus() == w.window; }

std::uint32_t window_id(Window& w) { return static_cast<std::uint32_t>(SDL_GetWindowID(w.window)); }

Size logical_size(Window& w) {
    int pw = 0, ph = 0;
    SDL_GetWindowSizeInPixels(w.window, &pw, &ph);
    const float s = pixel_scale(w);
    return {static_cast<float>(pw) / s, static_cast<float>(ph) / s};
}

std::optional<std::pair<Rect, Rect>> screen_bounds(Window& w) {
    int x = 0, y = 0, width = 0, height = 0;
    if (!SDL_GetWindowPosition(w.window, &x, &y) || !SDL_GetWindowSize(w.window, &width, &height)) return std::nullopt;
    int top = 0, left = 0, bottom = 0, right = 0;
    if (!SDL_GetWindowBordersSize(w.window, &top, &left, &bottom, &right)) top = left = bottom = right = 0;  // none told
    // SDL's window coordinates are the screen's in its pixels where the system has them (X11): logical, as the rest.
    const float k = SDL_GetWindowPixelDensity(w.window) / pixel_scale(w);
    const auto logical = [k](int at, int across, int before, int after) {
        return std::pair{static_cast<float>(at - before) * k, static_cast<float>(across + before + after) * k};
    };
    const auto [frame_x, frame_width] = logical(x, width, left, right);
    const auto [frame_y, frame_height] = logical(y, height, top, bottom);
    return std::pair{Rect{frame_x, frame_y, frame_width, frame_height},
                     Rect{static_cast<float>(x) * k, static_cast<float>(y) * k, static_cast<float>(width) * k, static_cast<float>(height) * k}};
}

float pixel_scale(Window& w) {
    const float s = SDL_GetWindowDisplayScale(w.window);
    return s > 0 ? s : 1.0f;
}

// A drop of files being gathered (SDL tells each file, then that the drop is complete).
std::vector<std::string> dropping;
Point                    dropped_at;

namespace {

// One of SDL's events as openmui's, for the window it is for (`out` is that window's).
void translate(Window& w, Polled& out, const SDL_Event& e) {
    const float k = w.to_logical();
    auto point = [&](float x, float y) { return Point{x * k, y * k}; };
    switch (e.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            out.events.push_back(CloseRequestEvent{});
            out.quit = true;
            break;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
        case SDL_EVENT_WINDOW_RESIZED:
            out.events.push_back(ResizeEvent{logical_size(w), pixel_scale(w)});
            break;
        case SDL_EVENT_WINDOW_MAXIMIZED:
        case SDL_EVENT_WINDOW_MINIMIZED:
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
        case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
            out.state = state(w);
            out.shown = *out.state != WindowState::minimized;
            break;
        // Seen or not: hidden or covered whole, and shown again (a minimized window is said above).
        case SDL_EVENT_WINDOW_HIDDEN:
        case SDL_EVENT_WINDOW_OCCLUDED: out.shown = false; break;
        case SDL_EVENT_WINDOW_SHOWN: out.shown = true; break;
        case SDL_EVENT_SYSTEM_THEME_CHANGED: out.appearance = true; break;
        case SDL_EVENT_WINDOW_EXPOSED:
            // What the server lost of the window (no compositor keeps it): the frame shown, sent again whole.
            if (w.framebuffer && w.shown && window_surface(w) && w.shown) (void)SDL_UpdateWindowSurface(w.window);
            out.shown = true;  // part of it can be seen again (after being covered whole)
            break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED: out.events.push_back(FocusEvent{true}); break;
        case SDL_EVENT_WINDOW_FOCUS_LOST: out.events.push_back(FocusEvent{false}); break;
        // X11: SDL takes a press on a part that moves the window for the window manager and tells only that there was one,
        // so two of them close together and soon are the interface's double click (Windows and macOS do it themselves).
        case SDL_EVENT_WINDOW_HIT_TEST: {
            if (video_driver() != "x11" || w.pointed != WindowArea::drag) break;
            const auto& [before, press] = w.presses;
            if (!press || press->at == w.answered) break;  // the same press told again
            w.answered = press->at;
            const char* hint = SDL_GetHint(SDL_HINT_MOUSE_DOUBLE_CLICK_TIME);
            unsigned long within = 500;
            if (hint) (void)std::from_chars(hint, hint + std::string_view(hint).size(), within);
            if (!before || press->at - before->at > within || std::abs(press->x - before->x) > 8 || std::abs(press->y - before->y) > 8) break;
            // (The one before was on the bar too, not on something of it that has gone since or stands beside.)
            if (const float k = w.to_logical(); w.hit && w.hit({static_cast<float>(before->x) * k, static_cast<float>(before->y) * k}) != WindowArea::drag) break;
            w.presses[0].reset(), w.presses[1] = system::Press{press->at, -1e6, -1e6};  // a third press soon after begins anew
            // SDL asked for a move by this press too. The manager holding it while the window changes size keeps the
            // pointer past the release and takes the next press (mutter): the move is called off first.
            system::cancel_move(x11_of(w.window));
            PointerEvent p;
            p.kind = PointerKind::down;
            p.position = w.pointed_at;
            p.button = MouseButton::left;
            p.buttons = 1;
            p.clicks = 2;
            p.mods = mods_of(SDL_GetModState());
            out.events.push_back(p);
            p.kind = PointerKind::up;
            p.buttons = 0;
            out.events.push_back(p);
            break;
        }
        case SDL_EVENT_WINDOW_MOUSE_LEAVE: {
            PointerEvent p;
            p.kind = PointerKind::leave;
            out.events.push_back(p);
            break;
        }
        case SDL_EVENT_MOUSE_MOTION: {
            if (e.motion.which == SDL_TOUCH_MOUSEID) break;  // touches arrive as fingers
            PointerEvent p;
            p.kind = PointerKind::move;
            p.position = point(e.motion.x, e.motion.y);
            p.movement = point(e.motion.xrel, e.motion.yrel);  // what the hand did: all there is under a pointer lock
            p.buttons = buttons_of(e.motion.state);
            p.mods = mods_of(SDL_GetModState());
            out.events.push_back(p);
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            if (e.button.which == SDL_TOUCH_MOUSEID) break;
            PointerEvent p;
            p.kind = e.button.down ? PointerKind::down : PointerKind::up;
            p.position = point(e.button.x, e.button.y);
            p.button = button_of(e.button.button);
            p.buttons = buttons_of(SDL_GetMouseState(nullptr, nullptr));
            p.clicks = e.button.clicks;
            p.mods = mods_of(SDL_GetModState());
            out.events.push_back(p);
            break;
        }
        case SDL_EVENT_MOUSE_WHEEL: {
            WheelEvent wv;
            const float flip = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0f : 1.0f;
            wv.position = point(e.wheel.mouse_x, e.wheel.mouse_y);
            // A notch is a line; a trackpad's fractions are pixels already.
            wv.precise = e.wheel.x != static_cast<float>(e.wheel.integer_x) || e.wheel.y != static_cast<float>(e.wheel.integer_y);
            const float unit = wv.precise ? 1.0f : wheel_line;
            wv.delta = {e.wheel.x * flip * unit, -e.wheel.y * flip * unit};
            wv.mods = mods_of(SDL_GetModState());
            out.events.push_back(wv);
            break;
        }
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_CANCELED: {
            PointerEvent p;
            p.type = PointerType::touch;
            p.kind = e.type == SDL_EVENT_FINGER_DOWN ? PointerKind::down
                   : e.type == SDL_EVENT_FINGER_UP ? PointerKind::up
                   : e.type == SDL_EVENT_FINGER_CANCELED ? PointerKind::cancel
                                                         : PointerKind::move;
            const Size s = logical_size(w);
            p.position = {e.tfinger.x * s.width, e.tfinger.y * s.height};
            p.pointer = static_cast<std::uint32_t>(e.tfinger.fingerID);
            p.pressure = e.tfinger.pressure;
            p.button = MouseButton::left;
            out.events.push_back(p);
            break;
        }
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            KeyEvent k;
            k.kind = e.key.down ? KeyKind::down : KeyKind::up;
            k.key = key_of(e.key.key);
            k.mods = mods_of(e.key.mod);
            k.repeat = e.key.repeat;
            if (k.key != Key::unknown) out.events.push_back(k);
            break;
        }
        case SDL_EVENT_TEXT_INPUT:
            if (e.text.text && *e.text.text) out.events.push_back(TextEvent{e.text.text});
            break;
        // Files dragged from the system: where they are while dragged, then all of them at once when let go.
        case SDL_EVENT_DROP_BEGIN: dropping.clear(); break;
        case SDL_EVENT_DROP_POSITION: {
            FileDropEvent f;
            f.kind = FileDropEvent::Kind::over;
            f.position = point(e.drop.x, e.drop.y);
            out.events.push_back(std::move(f));
            break;
        }
        case SDL_EVENT_DROP_FILE:
            if (e.drop.data) dropping.emplace_back(e.drop.data);
            dropped_at = point(e.drop.x, e.drop.y);
            break;
        case SDL_EVENT_DROP_COMPLETE: {
            FileDropEvent f;
            f.kind = dropping.empty() ? FileDropEvent::Kind::leave : FileDropEvent::Kind::drop;
            f.position = dropping.empty() ? point(e.drop.x, e.drop.y) : dropped_at;
            f.files = std::exchange(dropping, {});
            out.events.push_back(std::move(f));
            break;
        }
        case SDL_EVENT_TEXT_EDITING: {
            PreeditEvent pe;
            pe.text = e.edit.text ? e.edit.text : "";
            if (e.edit.start >= 0) {
                // SDL counts characters; openmui counts bytes.
                auto byte_at = [&](std::int32_t chars) {
                    std::size_t i = 0;
                    for (std::int32_t c = 0; c < chars && i < pe.text.size(); ++c) {
                        ++i;
                        while (i < pe.text.size() && (static_cast<unsigned char>(pe.text[i]) & 0xc0) == 0x80) ++i;
                    }
                    return static_cast<std::int32_t>(i);
                };
                pe.cursor_begin = byte_at(e.edit.start);
                pe.cursor_end = byte_at(e.edit.start + std::max(0, e.edit.length));
            }
            out.events.push_back(pe);
            break;
        }
        case SDL_EVENT_GAMEPAD_ADDED:
            if (SDL_Gamepad* pad = SDL_OpenGamepad(e.gdevice.which)) {
                pads.open.emplace_back(e.gdevice.which, pad);
                const char* n = SDL_GetGamepadName(pad);
                pads.reader.connect(e.gdevice.which, n ? n : "", out.events);
            }
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            pads.reader.disconnect(e.gdevice.which, out.events);
            for (auto it = pads.open.begin(); it != pads.open.end(); ++it)
                if (it->first == e.gdevice.which) {
                    SDL_CloseGamepad(it->second);
                    pads.open.erase(it);
                    break;
                }
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            if (const auto b = pad_button_of(e.gbutton.button)) pads.reader.button(e.gbutton.which, *b, e.gbutton.down, out.events);
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            // Sticks −32768 … 32767 (y down, as the spec's), triggers 0 … 32767.
            if (const auto a = pad_axis_of(e.gaxis.axis))
                pads.reader.axis(e.gaxis.which, *a, std::max(-1.0f, static_cast<float>(e.gaxis.value) / 32767.0f), out.events);
            break;
        default:
            break;  // the wake event, and what openmui does not use
    }
}

}  // namespace

std::vector<Polled> poll(std::span<Window* const> windows, bool wait, std::optional<std::chrono::milliseconds> timeout) {
    std::vector<Polled> out(windows.size());
    SDL_Event e;
    bool have = false;
    if (wait) {
        if (timeout) have = SDL_WaitEventTimeout(&e, static_cast<std::int32_t>(std::clamp<std::int64_t>(timeout->count(), 0, 1 << 30)));
        else have = SDL_WaitEvent(&e);
    } else {
        have = SDL_PollEvent(&e);
    }
    // Each event goes to the window it is for (SDL says: the one the pointer is over, the keyboard's focus, the one the
    // event names); what names none — the system's appearance, a gamepad — to the window that has the keyboard focus, else
    // the first, and the program's quit to all of them.
    const auto index_of = [&](const SDL_Window* sdl) -> std::optional<std::size_t> {
        for (std::size_t i = 0; i < windows.size(); ++i)
            if (windows[i]->window == sdl) return i;
        return std::nullopt;
    };
    while (have) {
        if (e.type == SDL_EVENT_QUIT) {
            for (std::size_t i = 0; i < windows.size(); ++i) translate(*windows[i], out[i], e);
        } else if (!windows.empty()) {
            std::optional<std::size_t> target = index_of(SDL_GetWindowFromEvent(&e));
            if (!target) target = index_of(SDL_GetKeyboardFocus());
            translate(*windows[target.value_or(0)], out[target.value_or(0)], e);
        }
        have = SDL_PollEvent(&e);
    }
    for (std::size_t i = 0; i < windows.size(); ++i) {
        Window& w = *windows[i];
        if (w.due) w.answering = std::exchange(w.due, 0);
        w.synthesized_text.clear();
        if (!w.synthesized_pads.empty()) {
            out[i].events.insert(out[i].events.end(), w.synthesized_pads.begin(), w.synthesized_pads.end());
            w.synthesized_pads.clear();
        }
    }
    return out;
}

void present(Window& w, const mrender::raster::Surface& frame, std::optional<std::span<const mrender::RowSpan>> rows) {
    if (frame.width() <= 0 || frame.height() <= 0) return;
    if (w.framebuffer) {
        // The frame's bytes (R, G, B, A) as the window's surface keeps its pixels (X11's: B, G, R, x), then shown — the
        // changed bands only, where the surface still holds the frame before (the same one, of the same size).
        SDL_Surface* surface = window_surface(w);
        if (!surface) return;
        const int width = std::min(surface->w, frame.width()), height = std::min(surface->h, frame.height());
        const bool whole = !rows || !w.shown || surface != w.surface || surface->w != frame.width() || surface->h != frame.height();
        const bool locked = SDL_MUSTLOCK(surface) && SDL_LockSurface(surface);
        const auto convert = [&](int top, int bottom) {
            (void)SDL_ConvertPixels(width, bottom - top, SDL_PIXELFORMAT_RGBA32, frame.row(top), frame.width() * 4, surface->format,
                                    static_cast<std::uint8_t*>(surface->pixels) + static_cast<std::ptrdiff_t>(top) * surface->pitch, surface->pitch);
        };
        w.bands.clear();
        if (whole) convert(0, height);
        else
            for (const mrender::RowSpan band : *rows) {
                const int top = std::clamp(band.top, 0, height), bottom = std::clamp(band.bottom, top, height);
                if (bottom <= top) continue;
                convert(top, bottom);
                w.bands.push_back(SDL_Rect{0, top, width, bottom - top});
            }
        if (locked) SDL_UnlockSurface(surface);
        if (whole) (void)SDL_UpdateWindowSurface(w.window);
        else if (!w.bands.empty()) (void)SDL_UpdateWindowSurfaceRects(w.window, w.bands.data(), static_cast<int>(w.bands.size()));
        w.surface = surface;
        w.shown = true;
        SDL_SetBooleanProperty(SDL_GetSurfaceProperties(surface), holding, true);
        return;
    }
    if (!w.renderer) return;
    if (!w.texture || w.tw != frame.width() || w.th != frame.height()) {
        if (w.texture) SDL_DestroyTexture(w.texture);
        // RGBA32 is R, G, B, A in memory on every platform: the surface's bytes.
        w.texture = SDL_CreateTexture(w.renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, frame.width(), frame.height());
        if (!w.texture) return;
        SDL_SetTextureBlendMode(w.texture, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(w.texture, SDL_SCALEMODE_NEAREST);
        w.tw = frame.width();
        w.th = frame.height();
    }
    SDL_UpdateTexture(w.texture, nullptr, frame.row(0), frame.width() * 4);
    SDL_RenderClear(w.renderer);
    SDL_RenderTexture(w.renderer, w.texture, nullptr, nullptr);
    SDL_RenderPresent(w.renderer);
}

void present_band(Window& w, const mrender::raster::Surface& frame, mrender::RowSpan band) {
    if (!w.framebuffer) return;
    SDL_Surface* surface = window_surface(w);
    if (!surface) return;
    const int width = std::min(surface->w, frame.width()), height = std::min(surface->h, frame.height());
    const int top = std::clamp(band.top, 0, height), bottom = std::clamp(band.bottom, top, height);
    if (bottom <= top) return;
    const bool locked = SDL_MUSTLOCK(surface) && SDL_LockSurface(surface);
    (void)SDL_ConvertPixels(width, bottom - top, SDL_PIXELFORMAT_RGBA32, frame.row(top), frame.width() * 4, surface->format,
                            static_cast<std::uint8_t*>(surface->pixels) + static_cast<std::ptrdiff_t>(top) * surface->pitch, surface->pitch);
    if (locked) SDL_UnlockSurface(surface);
    const SDL_Rect sent{0, top, width, bottom - top};
    (void)SDL_UpdateWindowSurfaceRects(w.window, &sent, 1);
    w.shown = bottom == height && surface->w == frame.width() && surface->h == frame.height();
    if (!w.shown) return;
    w.surface = surface;
    SDL_SetBooleanProperty(SDL_GetSurfaceProperties(surface), holding, true);
}

bool input_waiting() {
    SDL_PumpEvents();
    return SDL_HasEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
}

void text_input(Window& w, std::optional<Rect> caret) {
    if (!caret) {
        if (w.typing) SDL_StopTextInput(w.window);
        w.typing = false;
        return;
    }
    const float k = w.to_logical();
    SDL_Rect r{static_cast<int>(caret->x / k), static_cast<int>(caret->y / k), std::max(1, static_cast<int>(caret->width / k)),
               std::max(1, static_cast<int>(caret->height / k))};
    SDL_SetTextInputArea(w.window, &r, 0);
    if (!w.typing) SDL_StartTextInput(w.window);
    w.typing = true;
}

void cursor(Window& w, std::string_view shape) {
    if (shape == w.shape) return;
    w.shape = std::string(shape);
    SDL_SystemCursor id = SDL_SYSTEM_CURSOR_DEFAULT;
    if (shape == "text") id = SDL_SYSTEM_CURSOR_TEXT;
    else if (shape == "pointer") id = SDL_SYSTEM_CURSOR_POINTER;
    else if (shape == "grab" || shape == "move") id = SDL_SYSTEM_CURSOR_MOVE;
    else if (shape == "not_allowed") id = SDL_SYSTEM_CURSOR_NOT_ALLOWED;
    else if (shape == "ew_resize") id = SDL_SYSTEM_CURSOR_EW_RESIZE;
    else if (shape == "ns_resize") id = SDL_SYSTEM_CURSOR_NS_RESIZE;
    else if (shape == "crosshair") id = SDL_SYSTEM_CURSOR_CROSSHAIR;
    else if (shape == "wait") id = SDL_SYSTEM_CURSOR_WAIT;
    auto it = w.cursors.find(w.shape);
    if (it == w.cursors.end()) it = w.cursors.emplace(w.shape, SDL_CreateSystemCursor(id)).first;
    if (it->second) SDL_SetCursor(it->second);
}

std::string clipboard() {
    char* t = SDL_GetClipboardText();
    std::string out = t ? t : "";
    SDL_free(t);
    return out;
}

void set_clipboard(std::string_view text) { SDL_SetClipboardText(std::string(text).c_str()); }

bool open_url(std::string_view url) { return SDL_OpenURL(std::string(url).c_str()); }

// The pointer kept to the window that has the keyboard (SDL's relative mode: hidden, held in place, reporting
// only how far the hand moved), or let go. Whether SDL did.
bool lock_pointer(bool held) {
    SDL_Window* window = SDL_GetKeyboardFocus();
    if (!window) window = SDL_GetMouseFocus();
    if (!window) return false;
    // SDL's relative mode reads the hand's movement from raw motion on the root (red 158): asked for while locked.
    if (held && root_quieted) (void)select_root_motion(window, true);
    const bool done = SDL_SetWindowRelativeMouseMode(window, held);
    if ((!held || !done) && root_quieted) (void)select_root_motion(window, false);
    return done;
}

namespace {

// A file choice in flight: its answer, and the filters' text SDL reads until it answers.
struct Choosing {
    Runtime::FilesChosen               chosen;
    std::vector<std::string>           names, patterns;
    std::vector<SDL_DialogFileFilter>  filters;
    std::string                        start;
};

void answered(void* userdata, const char* const* files, int) {
    const std::unique_ptr<Choosing> choosing(static_cast<Choosing*>(userdata));
    std::vector<std::filesystem::path> paths;
    if (!files) mlibs::log::warn("the file chooser could not be shown: {}", SDL_GetError());
    else
        for (const char* const* file = files; *file; ++file) paths.push_back(mcpplibs::os::fs::from_utf8(*file));
    choosing->chosen(std::move(paths));
}

// The tray, and each entry's verb (an entry's callback is given its index).
struct Tray {
    SDL_Tray*                    tray = nullptr;
    std::vector<std::string>     verbs;
    std::vector<std::uintptr_t>  indices;
    std::function<void(std::string_view)> chosen;
};
Tray the_tray;

void tray_chosen(void* userdata, SDL_TrayEntry*) {
    const auto index = reinterpret_cast<std::uintptr_t>(userdata);
    if (index < the_tray.verbs.size() && the_tray.chosen) the_tray.chosen(the_tray.verbs[index]);
}

}  // namespace

bool choose_files(Window& w, const Runtime::FileChoice& choice, Runtime::FilesChosen chosen) {
    if (!w.window) return false;
    auto choosing = std::make_unique<Choosing>();
    choosing->chosen = std::move(chosen);
    for (const Runtime::FileFilter& filter : choice.filters) {
        choosing->names.push_back(filter.name);
        choosing->patterns.push_back(filter.pattern);
    }
    for (std::size_t index = 0; index < choosing->names.size(); ++index)
        choosing->filters.push_back({choosing->names[index].c_str(), choosing->patterns[index].c_str()});
    std::filesystem::path start = choice.start;
    if (choice.kind == Runtime::FileChoice::Kind::save && !choice.name.empty()) start /= mcpplibs::os::fs::from_utf8(choice.name);
    choosing->start = start.empty() ? std::string() : mcpplibs::os::fs::utf8(start);
    const char* where = choosing->start.empty() ? nullptr : choosing->start.c_str();
    const SDL_DialogFileFilter* filters = choosing->filters.empty() ? nullptr : choosing->filters.data();
    const int count = static_cast<int>(choosing->filters.size());
    Choosing* given = choosing.release();  // the answer frees it
    switch (choice.kind) {
    case Runtime::FileChoice::Kind::open: SDL_ShowOpenFileDialog(&answered, given, w.window, filters, count, where, choice.many); break;
    case Runtime::FileChoice::Kind::save: SDL_ShowSaveFileDialog(&answered, given, w.window, filters, count, where); break;
    case Runtime::FileChoice::Kind::folder: SDL_ShowOpenFolderDialog(&answered, given, w.window, where, false); break;
    }
    return true;
}

bool tray(const std::vector<Runtime::MenuEntry>& entries, std::string_view tooltip, std::function<void(std::string_view verb)> chosen) {
    if (the_tray.tray) {
        SDL_DestroyTray(the_tray.tray);
        the_tray = {};
    }
    if (entries.empty()) return true;
    the_tray.tray = SDL_CreateTray(nullptr, std::string(tooltip).c_str());
    if (!the_tray.tray) return false;
    the_tray.chosen = std::move(chosen);
    SDL_TrayMenu* menu = SDL_CreateTrayMenu(the_tray.tray);
    for (const Runtime::MenuEntry& entry : entries) {
        const auto index = static_cast<std::uintptr_t>(the_tray.verbs.size());
        the_tray.verbs.push_back(entry.verb);
        SDL_TrayEntry* item = SDL_InsertTrayEntryAt(menu, -1, entry.label.c_str(),
                                                    entry.checked ? (SDL_TRAYENTRY_CHECKBOX | SDL_TRAYENTRY_CHECKED) : SDL_TRAYENTRY_BUTTON);
        if (item) SDL_SetTrayEntryCallback(item, &tray_chosen, reinterpret_cast<void*>(index));
    }
    return true;
}

bool save_download(std::string_view name, std::string_view bytes) {
    const char* folder = SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS);
    if (!folder) folder = SDL_GetUserFolder(SDL_FOLDER_HOME);
    if (!folder) return false;
    const auto utf8 = [](std::string_view text) { return std::filesystem::path(std::u8string(text.begin(), text.end())); };
    const std::filesystem::path directory = utf8(folder), wanted = utf8(name);
    std::filesystem::path target = directory / wanted;
    for (int number = 2; std::filesystem::exists(target) && number < 1000; ++number)
        target = directory / (wanted.stem().u8string() + std::u8string(u8" (") + utf8(std::to_string(number)).u8string() + u8")" + wanted.extension().u8string());
    std::ofstream out(target, std::ios::binary);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(out);
}

void wake() {
    if (!sdl_ready) return;
    SDL_Event e{};
    e.type = wake_event;
    SDL_PushEvent(&e);
}

void synthesize(Window& w, std::span<const InputEvent> events) {
    const float k = w.to_logical();
    const SDL_WindowID id = SDL_GetWindowID(w.window);
    for (const InputEvent& ev : events) {
        SDL_Event e{};
        bool push = true;
        std::visit(
            [&](const auto& x) {
                using T = std::remove_cvref_t<decltype(x)>;
                if constexpr (std::same_as<T, PointerEvent>) {
                    if (x.kind == PointerKind::move) {
                        e.type = SDL_EVENT_MOUSE_MOTION;
                        e.motion.windowID = id;
                        e.motion.x = x.position.x / k;
                        e.motion.y = x.position.y / k;
                    } else if (x.kind == PointerKind::down || x.kind == PointerKind::up) {
                        e.type = x.kind == PointerKind::down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
                        e.button.windowID = id;
                        e.button.button = sdl_button_of(x.button == MouseButton::none ? MouseButton::left : x.button);
                        e.button.down = x.kind == PointerKind::down;
                        e.button.clicks = x.clicks;
                        e.button.x = x.position.x / k;
                        e.button.y = x.position.y / k;
                    } else {
                        push = false;
                    }
                } else if constexpr (std::same_as<T, WheelEvent>) {
                    e.type = SDL_EVENT_MOUSE_WHEEL;
                    e.wheel.windowID = id;
                    e.wheel.x = -x.delta.x / wheel_line;
                    e.wheel.y = -x.delta.y / wheel_line;
                    e.wheel.integer_x = static_cast<int>(e.wheel.x);
                    e.wheel.integer_y = static_cast<int>(e.wheel.y);
                    e.wheel.mouse_x = x.position.x / k;
                    e.wheel.mouse_y = x.position.y / k;
                    e.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
                } else if constexpr (std::same_as<T, KeyEvent>) {
                    e.type = x.kind == KeyKind::down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
                    e.key.windowID = id;
                    e.key.key = keycode_of(x.key);
                    e.key.mod = keymod_of(x.mods);
                    e.key.down = x.kind == KeyKind::down;
                    e.key.repeat = x.repeat;
                } else if constexpr (std::same_as<T, TextEvent>) {
                    w.synthesized_text.push_back(x.text);
                    e.type = SDL_EVENT_TEXT_INPUT;
                    e.text.windowID = id;
                    e.text.text = w.synthesized_text.back().c_str();
                } else if constexpr (std::same_as<T, CloseRequestEvent>) {
                    e.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
                    e.window.windowID = id;
                } else if constexpr (std::same_as<T, GamepadEvent>) {
                    // No device of SDL's: delivered at the next poll as given; the wake makes a sleeping loop poll.
                    w.synthesized_pads.push_back(x);
                    e.type = wake_event;
                } else {
                    push = false;
                }
            },
            ev);
        if (push) SDL_PushEvent(&e);
    }
}

std::expected<mrender::raster::Surface, std::string> read_back(Window& w) {
    if (w.framebuffer) {
        // The window's surface keeps the frame shown last: its pixels back as R, G, B, A.
        SDL_Surface* surface = w.shown ? window_surface(w) : nullptr;
        if (!w.shown) surface = nullptr;  // made anew since: blank
        if (!surface) return std::unexpected("nothing shown yet");
        mrender::raster::Surface out(surface->w, surface->h);
        const bool locked = SDL_MUSTLOCK(surface) && SDL_LockSurface(surface);
        const bool converted = SDL_ConvertPixels(surface->w, surface->h, surface->format, surface->pixels, surface->pitch,
                                                 SDL_PIXELFORMAT_RGBA32, out.row(0), surface->w * 4);
        if (locked) SDL_UnlockSurface(surface);
        if (!converted) return std::unexpected(std::format("SDL_ConvertPixels: {}", SDL_GetError()));
        return out;
    }
    if (!w.renderer || !w.texture) return std::unexpected("nothing shown yet");
    // Draw the last frame again and read it before presenting (a presented
    // back buffer may be gone).
    SDL_RenderClear(w.renderer);
    SDL_RenderTexture(w.renderer, w.texture, nullptr, nullptr);
    SDL_Surface* s = SDL_RenderReadPixels(w.renderer, nullptr);
    if (!s) return std::unexpected(std::format("SDL_RenderReadPixels: {}", SDL_GetError()));
    SDL_Surface* rgba = SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(s);
    if (!rgba) return std::unexpected(std::format("SDL_ConvertSurface: {}", SDL_GetError()));
    mrender::raster::Surface out(rgba->w, rgba->h);
    for (int y = 0; y < rgba->h; ++y)
        std::memcpy(out.row(y), static_cast<const std::uint8_t*>(rgba->pixels) + static_cast<std::ptrdiff_t>(y) * rgba->pitch,
                    static_cast<std::size_t>(rgba->w) * 4);
    SDL_DestroySurface(rgba);
    return out;
}

}  // namespace omui::platform
