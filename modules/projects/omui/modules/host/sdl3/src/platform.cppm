// omui.host.sdl3:platform — the window, as the rest of the host sees it:
// no SDL type crosses this line (SDL lives in native/sdl.cpp).
module omui.host.sdl3:platform;

import std;
import omui.core;
import mrender.raster;
import mrender.vector;
import omui.view;

namespace omui::platform {

struct Window;  // SDL_Window, SDL_Renderer, the frame's texture

struct WindowOptions {
    std::string title;
    Size        size;
    std::optional<std::array<int, 2>> position;  // where it opens (none: where the system places it)
    bool        resizable = true;
    bool        vsync = true;
    std::string video_driver;
    std::string render_driver;
    bool        gpu = false;  // a GPU device claims the window: no SDL renderer
    // No system frame: the interface draws its own (D-75), over a window
    // that shows what is behind where it draws nothing (its shadow).
    bool        framework = false;
    // With `framework`: the window shows what is behind it, for corners and a shadow of the interface's own (Linux).
    // Without it the window is opaque and square. A GPU device cannot claim a see-through window (SDL).
    bool        see_through = false;
    // Made hidden, shown by `show` (UI Automation's adapter is attached to
    // a window before it is first shown).
    bool        hidden = false;
    // The CPU's frames copied into the window's own framebuffer (the video driver's: X11's shared memory, Windows',
    // the offscreen driver's), with no renderer: no graphics library loaded for frames the CPU already drew — where
    // there is no GPU, OpenGL would be a software one too (llvmpipe), slower to start and heavier to keep. Where the
    // driver has no framebuffer of its own (Wayland, macOS), a renderer as asked. It shows a frame at once (no
    // vsync): the host's loop holds itself to the rate (held_to_refresh).
    bool        framebuffer = false;
    // Opened without the keyboard: what the person types goes on where it went. Asked for by a run beside a person's work
    // (`OMUI_OPEN_AT=x,y`: a window with no place of its own opens there, where a display has that place, and quietly).
    bool        quiet = false;
    // Never given the keyboard (the window manager's input hint false): a window under test, which takes nothing from
    // the system's devices anyway.
    bool        focusable = true;
    // A child of this window (closes and minimises with it where the system has the notion), and modal: the parent
    // takes no input while it is open.
    Window*     parent = nullptr;
    bool        modal = false;
};

struct WindowDeleter {
    void operator()(Window* w) const noexcept;
};
using WindowPtr = std::unique_ptr<Window, WindowDeleter>;

// SDL brought up (video, events, gamepads) as a window's opening does, before any window: a GPU device can then be
// made on a thread of its own while the window and the first frame are prepared. Idempotent; `open` calls it.
std::expected<void, std::string> start(std::string_view video_driver);
// A host that brought SDL up for a device being made off this thread holds it until it lets go: while one holds it,
// neither another host's `stop` nor the last window closing quits SDL under that device's making.
void hold();
void release();  // its hold given back, then `stop`
// SDL let go when `start` brought it up, no window is open and no host holds it; else nothing.
void stop();

std::expected<WindowPtr, std::string> open(const WindowOptions& options);
// Whether a window of the video driver SDL is up with keeps a framebuffer of its own (X11, Windows, offscreen): the
// CPU's frames shown there need no renderer, so a GPU device can claim the window later (UI9).
[[nodiscard]] bool own_framebuffer();
// Whether a GPU device can claim a see-through window of the video driver SDL is up with: X11, where the window is
// see-through by its visual alone (SDL_GPU refuses the windows SDL itself made transparent).
[[nodiscard]] bool claims_see_through();
// The window's framebuffer let go, so that a GPU device claims the window: what it shows stays until the device
// presents (no renderer was made for it).
void release_framebuffer(Window& w);
// And back, once the device let the window go: the CPU's next frame is shown in it. False: this window keeps none.
bool take_framebuffer(Window& w);

struct Polled {
    std::vector<InputEvent>    events;
    bool                       quit = false;
    std::optional<WindowState> state;  // the system changed it
    std::optional<bool>        shown;  // whether any of it can be seen: hidden, minimized or covered, and back
    bool                       appearance = false;  // the system's light or dark appearance changed (system_dark)
};

// ── the window as a window (D-75) ──
[[nodiscard]] WindowState state(Window& w);
void show(Window& w);
// The system's own window: the HWND on Windows, the NSWindow on macOS
// (null elsewhere): what the accessibility adapter is attached to.
[[nodiscard]] void* native_window(Window& w);
void minimize(Window& w);
void toggle_maximize(Window& w);
void set_fullscreen(Window& w, bool on);
// With the system's frame, or without it (the interface's own).
void set_framed(Window& w, bool framed);
// Whether what the interface leaves transparent shows what is behind: the window says so and, on X11, a compositor runs.
[[nodiscard]] bool transparent(Window& w);
// Whether the window manager holds it at a side or a quarter of the screen.
[[nodiscard]] bool tiled(Window& w);
// The system's menu of the window at a point (logical pixels); false where it has none.
bool window_menu(Window& w, Point at);
// Where the frame the interface draws begins, logical pixels in from the window's edge (its shadow's reach): X11's
// _GTK_FRAME_EXTENTS, by which the window manager snaps and tiles the frame.
void shadow_reach(Window& w, float reach);
// Where the interface draws its maximize button, logical pixels (empty: none): Windows answers that point as its button.
void maximize_button(Window& w, Rect at);
// The frame of the size the window manager last spoke of has been shown: it may show the window at that size (X11).
void answer_resize(Window& w);
// What the system shows of the window where no frame has reached yet, as when the window has just been made larger
// (X11: the window's background, the picture there is kept where it is).
void set_ground(Window& w, Color ground);
// What lies under a point (logical pixels), for the system's moving and
// resizing of a frameless window; none: the system's own. False when the
// system cannot ask.
bool set_hit_test(Window& w, std::function<WindowArea(Point)> hit);
// Input goes to what lies beneath the window (or back to it); false when
// the system cannot (Wayland, offscreen).
bool pass_through(Window& w, bool on);
// The pending events of the windows, translated, each for the window it is for (the one it names: the pointer's, the
// keyboard focus's; what names none — the appearance, a gamepad — goes to the window with the focus, else the first;
// the program's quit to all): one `Polled` for each window, in order. With `wait`, sleeps up to `timeout` (none: until
// an event) for the first one.
std::vector<Polled> poll(std::span<Window* const> windows, bool wait, std::optional<std::chrono::milliseconds> timeout);
// Whether the system's keyboard focus is in the window.
[[nodiscard]] bool has_keyboard_focus(Window& w);

[[nodiscard]] Size  logical_size(Window& w);
// The window's place on the screen in logical units: its frame (the system's decorations included) and its content —
// where assistive technology says a node is on the screen (AT-SPI's screen coordinates); none where the system tells
// no place (SDL cannot ask it).
[[nodiscard]] std::optional<std::pair<Rect, Rect>> screen_bounds(Window& w);
// What rhi::sdl::Options::window takes.
[[nodiscard]] std::uint32_t window_id(Window& w);
[[nodiscard]] float pixel_scale(Window& w);
// The refresh rate of the display the window is on (Hz; 0 when it says none).
[[nodiscard]] double refresh_hz(Window& w);
// Whether a present waits for the display's refresh, as a renderer's and a GPU's do when vsync is asked: a window's
// own framebuffer shows a frame at once, and the loop holds itself to the rate.
[[nodiscard]] bool held_to_refresh(Window& w);
// The frame shown. `rows`: only those bands changed since the frame shown last (a window's own framebuffer copies
// and sends no more: what the CPU's frame costs is its change, not its size); none: the whole frame.
void present(Window& w, const mrender::raster::Surface& frame, std::optional<std::span<const mrender::RowSpan>> rows = std::nullopt);
// The frame the window already shows, sent into its own framebuffer one band of rows at a time, top to bottom: the
// framebuffer is whole, as after `present`, once the band ending at the last row is sent.
void present_band(Window& w, const mrender::raster::Surface& frame, mrender::RowSpan band);
// Whether events wait to be polled: asked between slices of work that is given up for them.
[[nodiscard]] bool input_waiting();
void text_input(Window& w, std::optional<Rect> caret);
void cursor(Window& w, std::string_view shape);
[[nodiscard]] std::string clipboard();
void set_clipboard(std::string_view text);
// The pointer kept to the focused window and reporting only its movement, or let go; whether the system did.
bool lock_pointer(bool held);
// The system's handler of an address (the browser, the mail program).
bool open_url(std::string_view url);
// A file given to the person: written to their Downloads folder (else their
// home), a number added to its name when one is there already.
bool save_download(std::string_view name, std::string_view bytes);
// The system's file chooser (SDL3's: the desktop portal, Win32's, Cocoa's) over
// the window; `chosen` is called once, on any thread (none: cancelled, or it
// could not be shown). False: no chooser here.
bool choose_files(Window& w, const Runtime::FileChoice& choice, Runtime::FilesChosen chosen);
// A tray icon with a menu, replacing the one before (none: removed); choosing
// an entry calls `chosen` with its verb. False: no tray here.
bool tray(const std::vector<Runtime::MenuEntry>& entries, std::string_view tooltip, std::function<void(std::string_view verb)> chosen);
// Wakes a poll that sleeps (from any thread).
void wake();
// Starts gamepads (SDL's subsystem, hot-plugged through its mapping database), once: only when the application
// takes gamepad input (Runtime::gamepads_wanted) — the subsystem watches for devices, and where the system gives it
// no notice of them (no /dev/input) it wakes the loop every three seconds to look.
void start_gamepads();
// Whether the person prefers a dark appearance, as SDL reads the system's setting (Windows, macOS); none where it says
// nothing (this build's Linux: SDL has no D-Bus here, and mpal reads the desktop portal instead).
[[nodiscard]] std::optional<bool> system_dark();
// The person's languages as the system states them, best first, as BCP 47
// tags (SDL's preferred locales: the settings on Windows and macOS).
[[nodiscard]] std::vector<std::string> preferred_locales();
void synthesize(Window& w, std::span<const InputEvent> events);
std::expected<mrender::raster::Surface, std::string> read_back(Window& w);

// What SDL does not say to a system (native/system_frame.cpp), by the handles SDL gives.
namespace system {
struct X11 {
    void*         display = nullptr;
    unsigned long window = 0;
};
void frame_extents(const X11& w, std::uint32_t reach);
[[nodiscard]] bool tiled(const X11& w);
[[nodiscard]] bool composited(const X11& w);
// A visual with an alpha channel (32 bits, true colour) of the default screen; none where the server has none.
[[nodiscard]] std::optional<unsigned long> alpha_visual();
// The move the window manager was asked for by the press just heard is called off (EWMH's _NET_WM_MOVERESIZE_CANCEL).
void cancel_move(const X11& w);
void maximize_button(void* hwnd, std::array<int, 4> at);  // left, top, right, bottom, client pixels; all 0: none
void keep_shadow(void* hwnd);
[[nodiscard]] bool arranged(void* hwnd);
void cocoa_frame(void* window, bool framework);
// X11's resize handshake (_NET_WM_SYNC_REQUEST): before the window manager changes the window's size it says a number,
// and it shows the window at that size once the window has set its counter to it (TB8).
// A window's title said to the window manager in UTF-8. SDL gives it none where the X library finds no data for the
// process's locale (a libX11 of its own tree): the desktop then lists the window without a name.
void name_window(const X11& w, std::string_view title);
[[nodiscard]] std::uint64_t resize_counter(const X11& w);  // made and declared to the manager; 0: none to be had
void resize_answer(const X11& w, std::uint64_t counter, std::int64_t value);
void resize_forget(const X11& w, std::uint64_t counter);
struct ResizeNews {
    std::optional<std::int64_t> asked;              // the manager's number for a size to come
    bool                        configured = false;  // the window's size (or place) changed
};
[[nodiscard]] ResizeNews resize_news(const X11& w, const void* event);  // what an X event says of this window
// A press of the first button in this window as an X event tells it: when the server heard it (its milliseconds, the
// same in every event that tells the press) and where, in the window's pixels.
struct Press {
    unsigned long at = 0;
    double        x = 0, y = 0;
};
[[nodiscard]] std::optional<Press> press_news(const X11& w, const void* event);
// What the server shows where no frame has reached (0xAARRGGBB), the picture there is kept at the top left.
void ground(const X11& w, std::uint32_t argb);
}  // namespace system

}  // namespace omui::platform
