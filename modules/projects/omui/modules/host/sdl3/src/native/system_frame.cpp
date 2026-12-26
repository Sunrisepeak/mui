// What a window asks of the system beyond SDL (D-459, TB1, TB8): where the shadow the interface draws ends, whether the
// window manager tiled the window, the system's own edge and maximize button where the system keeps them, and X11's
// resize handshake and ground. Each system through its own library, opened when needed (no system header is included
// here); the handles are SDL's, taken in sdl.cpp.
module omui.host.sdl3;

import std;
import mcpplibs.os;
import :platform;

namespace omui::platform::system {

namespace library = mcpplibs::os::library;

// ── X11 ──
namespace {

struct Xlib {
    unsigned long (*intern)(void*, const char*, int) = nullptr;  // XInternAtom
    int (*change)(void*, unsigned long, unsigned long, unsigned long, int, int, const unsigned char*, int) = nullptr;
    int (*get)(void*, unsigned long, unsigned long, long, long, int, unsigned long, unsigned long*, int*, unsigned long*,
               unsigned long*, unsigned char**) = nullptr;  // XGetWindowProperty
    unsigned long (*owner)(void*, unsigned long) = nullptr;  // XGetSelectionOwner
    int (*release)(void*) = nullptr;                         // XFree
    int (*flush)(void*) = nullptr;
    unsigned long (*root)(void*) = nullptr;                             // XDefaultRootWindow
    int (*send)(void*, unsigned long, int, long, void*) = nullptr;      // XSendEvent
    int (*attributes)(void*, unsigned long, unsigned long, void*) = nullptr;  // XChangeWindowAttributes
};

// XSetWindowAttributes, as far as this file sets them.
struct WindowAttributes {
    unsigned long background_pixmap;
    unsigned long background_pixel;
    unsigned long border_pixmap;
    unsigned long border_pixel;
    int           bit_gravity;
    int           win_gravity;
    int           backing_store;
    unsigned long backing_planes;
    unsigned long backing_pixel;
    int           save_under;
    long          event_mask;
    long          do_not_propagate_mask;
    int           override_redirect;
    unsigned long colormap;
    unsigned long cursor;
};
constexpr unsigned long cw_back_pixel = 1ul << 1;    // CWBackPixel
constexpr unsigned long cw_bit_gravity = 1ul << 4;   // CWBitGravity
constexpr int           north_west_gravity = 1;  // NorthWestGravity

const Xlib* xlib() {
    static const auto x11 = library::open("libX11.so.6");
    static const Xlib found = [] {
        Xlib made;
        if (!x11) return made;
        made.intern = reinterpret_cast<decltype(made.intern)>(x11->symbol("XInternAtom"));
        made.change = reinterpret_cast<decltype(made.change)>(x11->symbol("XChangeProperty"));
        made.get = reinterpret_cast<decltype(made.get)>(x11->symbol("XGetWindowProperty"));
        made.owner = reinterpret_cast<decltype(made.owner)>(x11->symbol("XGetSelectionOwner"));
        made.release = reinterpret_cast<decltype(made.release)>(x11->symbol("XFree"));
        made.flush = reinterpret_cast<decltype(made.flush)>(x11->symbol("XFlush"));
        made.root = reinterpret_cast<decltype(made.root)>(x11->symbol("XDefaultRootWindow"));
        made.send = reinterpret_cast<decltype(made.send)>(x11->symbol("XSendEvent"));
        made.attributes = reinterpret_cast<decltype(made.attributes)>(x11->symbol("XChangeWindowAttributes"));
        return made;
    }();
    return found.intern && found.change && found.get && found.owner && found.release && found.flush && found.root && found.send ? &found : nullptr;
}

constexpr unsigned long atom_type = 4;      // XA_ATOM
constexpr unsigned long cardinal_type = 6;  // XA_CARDINAL

// The values of a 32-bit property of a window (Xlib hands each as a long).
std::vector<unsigned long> values(const Xlib& x, const X11& w, const char* name, unsigned long type) {
    unsigned long actual = 0, count = 0, left = 0;
    int format = 0;
    unsigned char* data = nullptr;
    std::vector<unsigned long> out;
    if (x.get(w.display, w.window, x.intern(w.display, name, 0), 0, 32, 0, type, &actual, &format, &count, &left, &data) != 0) return out;
    if (data && format == 32) out.assign(reinterpret_cast<const unsigned long*>(data), reinterpret_cast<const unsigned long*>(data) + count);
    if (data) x.release(data);
    return out;
}

// XSync's counter values (XSyncValue).
struct SyncValue {
    int      hi = 0;
    unsigned lo = 0;
};

constexpr SyncValue sync_value(std::int64_t v) noexcept {
    return {static_cast<int>(v >> 32), static_cast<unsigned>(static_cast<std::uint64_t>(v) & 0xffffffffu)};
}

struct Xsync {
    int (*query)(void*, int*, int*) = nullptr;                        // XSyncQueryExtension
    int (*initialize)(void*, int*, int*) = nullptr;                   // XSyncInitialize
    unsigned long (*create)(void*, SyncValue) = nullptr;              // XSyncCreateCounter
    int (*set)(void*, unsigned long, SyncValue) = nullptr;            // XSyncSetCounter
    int (*destroy)(void*, unsigned long) = nullptr;                   // XSyncDestroyCounter
    int (*protocols)(void*, unsigned long, unsigned long**, int*) = nullptr;  // XGetWMProtocols (libX11)
    int (*declare)(void*, unsigned long, unsigned long*, int) = nullptr;      // XSetWMProtocols (libX11)
};

const Xsync* xsync() {
    static const auto xext = library::open("libXext.so.6");
    static const auto x11 = library::open("libX11.so.6");
    static const Xsync found = [] {
        Xsync made;
        if (!xext || !x11) return made;
        made.query = reinterpret_cast<decltype(made.query)>(xext->symbol("XSyncQueryExtension"));
        made.initialize = reinterpret_cast<decltype(made.initialize)>(xext->symbol("XSyncInitialize"));
        made.create = reinterpret_cast<decltype(made.create)>(xext->symbol("XSyncCreateCounter"));
        made.set = reinterpret_cast<decltype(made.set)>(xext->symbol("XSyncSetCounter"));
        made.destroy = reinterpret_cast<decltype(made.destroy)>(xext->symbol("XSyncDestroyCounter"));
        made.protocols = reinterpret_cast<decltype(made.protocols)>(x11->symbol("XGetWMProtocols"));
        made.declare = reinterpret_cast<decltype(made.declare)>(x11->symbol("XSetWMProtocols"));
        return made;
    }();
    return found.query && found.initialize && found.create && found.set && found.destroy && found.protocols && found.declare ? &found : nullptr;
}

// An X event as far as the handshake reads it (XClientMessageEvent, XConfigureEvent).
struct ClientMessage {
    int           type;
    unsigned long serial;
    int           send_event;
    void*         display;
    unsigned long window;
    unsigned long message_type;
    int           format;
    long          data[5];
};

struct Configure {
    int           type;
    unsigned long serial;
    int           send_event;
    void*         display;
    unsigned long event;
    unsigned long window;
};

struct ButtonPress {  // XButtonEvent
    int           type;
    unsigned long serial;
    int           send_event;
    void*         display;
    unsigned long window, root, subwindow;
    unsigned long time;
    int           x, y, x_root, y_root;
    unsigned      state, button;
};

struct GenericEvent {  // XGenericEventCookie
    int           type;
    unsigned long serial;
    int           send_event;
    void*         display;
    int           extension, evtype;
    unsigned      cookie;
    void*         data;
};

struct DevicePress {  // XIDeviceEvent, as far as this file reads it
    int           type;
    unsigned long serial;
    int           send_event;
    void*         display;
    int           extension, evtype;
    unsigned long time;
    int           deviceid, sourceid, detail;
    unsigned long root, event, child;
    double        root_x, root_y, event_x, event_y;
};

constexpr int button_press = 4;       // ButtonPress, and XInput2's XI_ButtonPress
constexpr int generic_event = 35;     // GenericEvent
constexpr int client_message = 33;    // ClientMessage
constexpr int configure_notify = 22;  // ConfigureNotify

}  // namespace

std::optional<unsigned long> alpha_visual() {
    static const auto x11 = library::open("libX11.so.6");
    if (!x11) return std::nullopt;
    const auto open = reinterpret_cast<void* (*)(const char*)>(x11->symbol("XOpenDisplay"));
    const auto screen = reinterpret_cast<int (*)(void*)>(x11->symbol("XDefaultScreen"));
    const auto match = reinterpret_cast<int (*)(void*, int, int, int, void*)>(x11->symbol("XMatchVisualInfo"));
    const auto close = reinterpret_cast<int (*)(void*)>(x11->symbol("XCloseDisplay"));
    if (!open || !screen || !match || !close) return std::nullopt;
    void* display = open(nullptr);
    if (!display) return std::nullopt;
    struct VisualInfo {  // XVisualInfo
        void*         visual;
        unsigned long id;
        int           screen, depth, kind;
        unsigned long red, green, blue;
        int           colormap_size, bits_per_rgb;
    } found{};
    constexpr int true_colour = 4;  // TrueColor
    const bool there = match(display, screen(display), 32, true_colour, &found) != 0;
    close(display);
    return there ? std::optional(found.id) : std::nullopt;
}

void name_window(const X11& w, std::string_view title) {
    const Xlib* x = xlib();
    if (!x || !w.display || !w.window) return;
    x->change(w.display, w.window, x->intern(w.display, "_NET_WM_NAME", 0), x->intern(w.display, "UTF8_STRING", 0), 8, 0,
              reinterpret_cast<const unsigned char*>(title.data()), static_cast<int>(title.size()));
    x->flush(w.display);
}

std::uint64_t resize_counter(const X11& w) {
    const Xlib* x = xlib();
    const Xsync* sync = xsync();
    if (!x || !sync || !w.display || !w.window) return 0;
    int event = 0, error = 0, major = 3, minor = 1;
    if (!sync->query(w.display, &event, &error) || !sync->initialize(w.display, &major, &minor)) return 0;
    const unsigned long counter = sync->create(w.display, sync_value(0));
    if (!counter) return 0;
    x->change(w.display, w.window, x->intern(w.display, "_NET_WM_SYNC_REQUEST_COUNTER", 0), cardinal_type, 32, 0,
              reinterpret_cast<const unsigned char*>(&counter), 1);
    // The protocol beside those SDL declared (WM_DELETE_WINDOW, _NET_WM_PING).
    unsigned long* declared = nullptr;
    int count = 0;
    std::vector<unsigned long> protocols;
    if (sync->protocols(w.display, w.window, &declared, &count) && declared) protocols.assign(declared, declared + count);
    if (declared) x->release(declared);
    protocols.push_back(x->intern(w.display, "_NET_WM_SYNC_REQUEST", 0));
    sync->declare(w.display, w.window, protocols.data(), static_cast<int>(protocols.size()));
    x->flush(w.display);
    return counter;
}

void resize_answer(const X11& w, std::uint64_t counter, std::int64_t value) {
    const Xlib* x = xlib();
    const Xsync* sync = xsync();
    if (!x || !sync || !w.display || !counter) return;
    sync->set(w.display, static_cast<unsigned long>(counter), sync_value(value));
    x->flush(w.display);
}

void resize_forget(const X11& w, std::uint64_t counter) {
    const Xsync* sync = xsync();
    if (sync && w.display && counter) sync->destroy(w.display, static_cast<unsigned long>(counter));
}

ResizeNews resize_news(const X11& w, const void* event) {
    const Xlib* x = xlib();
    if (!x || !event || !w.display) return {};
    const int type = *static_cast<const int*>(event);
    if (type == client_message) {
        const auto& m = *static_cast<const ClientMessage*>(event);
        if (m.window != w.window || m.format != 32 || m.message_type != x->intern(w.display, "WM_PROTOCOLS", 0) ||
            static_cast<unsigned long>(m.data[0]) != x->intern(w.display, "_NET_WM_SYNC_REQUEST", 0))
            return {};
        const auto low = static_cast<std::uint64_t>(m.data[2]) & 0xffffffffu;
        const auto high = static_cast<std::uint64_t>(m.data[3]) & 0xffffffffu;
        return {static_cast<std::int64_t>((high << 32) | low), false};
    }
    if (type == configure_notify && static_cast<const Configure*>(event)->window == w.window) return {std::nullopt, true};
    return {};
}

std::optional<Press> press_news(const X11& w, const void* event) {
    if (!event || !w.display) return std::nullopt;
    const int type = *static_cast<const int*>(event);
    if (type == button_press) {
        const auto& press = *static_cast<const ButtonPress*>(event);
        if (press.window == w.window && press.button == 1) return Press{press.time, static_cast<double>(press.x), static_cast<double>(press.y)};
    }
    // (XInput2's is the one generic event with a press in it that this program takes, and SDL has read its data.)
    if (type == generic_event) {
        const auto& told = *static_cast<const GenericEvent*>(event);
        if (told.evtype != button_press || !told.data) return std::nullopt;
        const auto& press = *static_cast<const DevicePress*>(told.data);
        if (press.type == generic_event && press.evtype == button_press && press.event == w.window && press.detail == 1) return Press{press.time, press.event_x, press.event_y};
    }
    return std::nullopt;
}

void ground(const X11& w, std::uint32_t argb) {
    const Xlib* x = xlib();
    if (!x || !x->attributes || !w.display || !w.window) return;
    WindowAttributes attributes{};
    attributes.background_pixel = argb;
    attributes.bit_gravity = north_west_gravity;
    x->attributes(w.display, w.window, cw_back_pixel | cw_bit_gravity, &attributes);
    x->flush(w.display);
}

void frame_extents(const X11& w, std::uint32_t reach) {
    const Xlib* x = xlib();
    if (!x || !w.display || !w.window) return;
    const std::array<unsigned long, 4> extents{reach, reach, reach, reach};  // left, right, top, bottom
    x->change(w.display, w.window, x->intern(w.display, "_GTK_FRAME_EXTENTS", 0), cardinal_type, 32, 0,
              reinterpret_cast<const unsigned char*>(extents.data()), 4);
    x->flush(w.display);
}

bool tiled(const X11& w) {
    const Xlib* x = xlib();
    if (!x || !w.display || !w.window) return false;
    // Mutter says which edges of a window it holds (bits 0, 2, 4, 6); elsewhere a half is maximized one way alone.
    if (const auto edges = values(*x, w, "_GTK_EDGE_CONSTRAINTS", cardinal_type); !edges.empty() && (edges.front() & 0x55u) != 0) return true;
    const auto states = values(*x, w, "_NET_WM_STATE", atom_type);
    const auto has = [&](const char* name) { return std::ranges::contains(states, x->intern(w.display, name, 0)); };
    return has("_NET_WM_STATE_MAXIMIZED_VERT") != has("_NET_WM_STATE_MAXIMIZED_HORZ");
}

void cancel_move(const X11& w) {
    const Xlib* x = xlib();
    if (!x || !w.display || !w.window) return;
    struct ClientMessage {  // XClientMessageEvent, in an XEvent's 24 longs
        int                 type = 33;  // ClientMessage
        unsigned long       serial = 0;
        int                 send_event = 1;
        void*               display = nullptr;
        unsigned long       window = 0;
        unsigned long       message_type = 0;
        int                 format = 32;
        std::array<long, 5> data{};
    };
    union {
        ClientMessage        message;
        std::array<long, 24> whole;
    } event{.whole = {}};
    event.message = ClientMessage{.display = w.display, .window = w.window, .message_type = x->intern(w.display, "_NET_WM_MOVERESIZE", 0)};
    event.message.data = {0, 0, 11, 1, 1};  // _NET_WM_MOVERESIZE_CANCEL, the first button, from the application
    constexpr long to_the_manager = (1L << 19) | (1L << 20);  // SubstructureNotify | SubstructureRedirect
    x->send(w.display, x->root(w.display), 0, to_the_manager, &event);
    x->flush(w.display);
}

bool composited(const X11& w) {
    const Xlib* x = xlib();
    if (!x || !w.display) return true;  // unknown: as asked
    return x->owner(w.display, x->intern(w.display, "_NET_WM_CM_S0", 0)) != 0;
}

// ── Windows ──
// A borderless window of SDL's keeps the thick frame and caption styles with no non-client area, so the system gives it
// its snapping and its corners; the shadow needs a frame of one pixel kept with DWM. Snap layouts come up over what
// answers as the maximize button (HTMAXBUTTON): a window procedure before SDL's answers it there
// (https://learn.microsoft.com/en-us/windows/apps/desktop/modernize/ui/apply-snap-layout-menu).
namespace {

struct Point32 {
    std::int32_t x = 0, y = 0;
};
struct Margins {
    int left = 0, right = 0, top = 0, bottom = 0;
};
struct Tracking {  // TRACKMOUSEEVENT
    std::uint32_t size = sizeof(Tracking);
    std::uint32_t flags = 0;
    void*         window = nullptr;
    std::uint32_t hover = 0;
};

using Procedure = std::intptr_t (*)(void*, std::uint32_t, std::uintptr_t, std::intptr_t);

constexpr std::uint32_t wm_ncdestroy = 0x0082;
constexpr std::uint32_t wm_nchittest = 0x0084, wm_ncmousemove = 0x00A0, wm_nclbuttondown = 0x00A1, wm_nclbuttonup = 0x00A2,
                        wm_ncmouseleave = 0x02A2, wm_mousemove = 0x0200, wm_mouseleave = 0x02A3, wm_syscommand = 0x0112;
constexpr std::uintptr_t ht_max_button = 9, sc_maximize = 0xF030, sc_restore = 0xF120;
constexpr int            gwlp_wndproc = -4;

struct User32 {
    std::intptr_t (*set_long)(void*, int, std::intptr_t) = nullptr;                                     // SetWindowLongPtrW
    std::intptr_t (*call)(Procedure, void*, std::uint32_t, std::uintptr_t, std::intptr_t) = nullptr;     // CallWindowProcW
    int (*to_client)(void*, Point32*) = nullptr;                                                         // ScreenToClient
    int (*post)(void*, std::uint32_t, std::uintptr_t, std::intptr_t) = nullptr;                          // PostMessageW
    std::intptr_t (*send)(void*, std::uint32_t, std::uintptr_t, std::intptr_t) = nullptr;                // SendMessageW
    int (*zoomed)(void*) = nullptr;                                                                      // IsZoomed
    int (*track)(Tracking*) = nullptr;                                                                   // TrackMouseEvent
    int (*arranged)(void*) = nullptr;                                                                    // IsWindowArranged
};

const User32* user32() {
    static const auto dll = library::open("user32.dll");
    static const User32 found = [] {
        User32 made;
        if (!dll) return made;
        made.set_long = reinterpret_cast<decltype(made.set_long)>(dll->symbol("SetWindowLongPtrW"));
        made.call = reinterpret_cast<decltype(made.call)>(dll->symbol("CallWindowProcW"));
        made.to_client = reinterpret_cast<decltype(made.to_client)>(dll->symbol("ScreenToClient"));
        made.post = reinterpret_cast<decltype(made.post)>(dll->symbol("PostMessageW"));
        made.send = reinterpret_cast<decltype(made.send)>(dll->symbol("SendMessageW"));
        made.zoomed = reinterpret_cast<decltype(made.zoomed)>(dll->symbol("IsZoomed"));
        made.track = reinterpret_cast<decltype(made.track)>(dll->symbol("TrackMouseEvent"));
        made.arranged = reinterpret_cast<decltype(made.arranged)>(dll->symbol("IsWindowArranged"));
        return made;
    }();
    return found.set_long && found.call && found.to_client && found.post && found.send && found.zoomed && found.track ? &found : nullptr;
}

// Each window whose procedure answers the maximize button: SDL's procedure, and where the button is (client pixels).
struct Subclass {
    Procedure          before = nullptr;
    std::array<int, 4> button{};  // left, top, right, bottom; empty: none
};
std::unordered_map<void*, Subclass>& subclasses() {
    static std::unordered_map<void*, Subclass> made;
    return made;
}

std::intptr_t window_procedure(void* hwnd, std::uint32_t message, std::uintptr_t wparam, std::intptr_t lparam) {
    const User32* u = user32();
    const auto found = subclasses().find(hwnd);
    if (!u || found == subclasses().end()) return 0;
    const Subclass w = found->second;
    const auto screen = [lparam] {
        return Point32{static_cast<std::int16_t>(lparam & 0xffff), static_cast<std::int16_t>((lparam >> 16) & 0xffff)};
    };
    switch (message) {
        case wm_nchittest: {
            Point32 at = screen();
            u->to_client(hwnd, &at);
            if (at.x >= w.button[0] && at.x < w.button[2] && at.y >= w.button[1] && at.y < w.button[3]) return static_cast<std::intptr_t>(ht_max_button);
            break;
        }
        // Over the button the system sends non-client messages: the interface's hover is kept by moving the pointer as
        // its own, and a press is the system's command (the classic button is not drawn).
        case wm_ncmousemove:
            if (wparam == ht_max_button) {
                Point32 at = screen();
                u->to_client(hwnd, &at);
                Tracking tracking{.flags = 0x12, .window = hwnd};  // TME_LEAVE | TME_NONCLIENT
                u->track(&tracking);
                u->post(hwnd, wm_mousemove, 0, static_cast<std::intptr_t>((static_cast<std::uint32_t>(at.y) << 16) | (static_cast<std::uint32_t>(at.x) & 0xffff)));
            }
            break;
        case wm_ncmouseleave: u->post(hwnd, wm_mouseleave, 0, 0); break;
        case wm_nclbuttondown:
            if (wparam == ht_max_button) return 0;
            break;
        case wm_nclbuttonup:
            if (wparam == ht_max_button) {
                u->send(hwnd, wm_syscommand, u->zoomed(hwnd) ? sc_restore : sc_maximize, 0);
                return 0;
            }
            break;
        case wm_ncdestroy: subclasses().erase(found); break;
        default: break;
    }
    return u->call(w.before, hwnd, message, wparam, lparam);
}

}  // namespace

void maximize_button(void* hwnd, std::array<int, 4> at) {
    const User32* u = user32();
    if (!u || !hwnd) return;
    auto found = subclasses().find(hwnd);
    if (found == subclasses().end()) {
        if (at == std::array<int, 4>{}) return;
        found = subclasses().emplace(hwnd, Subclass{}).first;
        found->second.before = reinterpret_cast<Procedure>(u->set_long(hwnd, gwlp_wndproc, reinterpret_cast<std::intptr_t>(&window_procedure)));
    }
    found->second.button = at;
}

void keep_shadow(void* hwnd) {
    static const auto dwm = library::open("dwmapi.dll");
    if (!hwnd || !dwm) return;
    const auto extend = dwm->function<long(void*, const Margins*)>("DwmExtendFrameIntoClientArea");
    constexpr Margins one{0, 0, 1, 0};
    if (extend) extend(hwnd, &one);
}

bool arranged(void* hwnd) {
    const User32* u = user32();
    return u && hwnd && u->arranged && u->arranged(hwnd) != 0;
}

// ── macOS ──
// The window keeps the system's style — its shadow, corners, full screen and tiling — with its title bar transparent over
// the content and its three buttons hidden (the interface's own do what they do).
void cocoa_frame(void* window, bool framework) {
    auto send = reinterpret_cast<void* (*)(void*, void*)>(library::process_symbol("objc_msgSend"));
    auto selector = reinterpret_cast<void* (*)(const char*)>(library::process_symbol("sel_registerName"));
    if (!window || !send || !selector) return;
    const auto message = [&]<class... A>(void* to, const char* name, A... arguments) {
        return reinterpret_cast<void* (*)(void*, void*, A...)>(send)(to, selector(name), arguments...);
    };
    constexpr std::uintptr_t full_size_content = std::uintptr_t{1} << 15;  // NSWindowStyleMaskFullSizeContentView
    auto mask = reinterpret_cast<std::uintptr_t>(send(window, selector("styleMask")));
    mask = framework ? mask | full_size_content : mask & ~full_size_content;
    message(window, "setStyleMask:", mask);
    message(window, "setTitlebarAppearsTransparent:", static_cast<signed char>(framework));
    message(window, "setTitleVisibility:", static_cast<std::intptr_t>(framework ? 1 : 0));  // NSWindowTitleHidden
    for (std::intptr_t button = 0; button < 3; ++button)                                    // close, miniaturize, zoom
        if (void* one = message(window, "standardWindowButton:", button)) message(one, "setHidden:", static_cast<signed char>(framework));
}

}  // namespace omui::platform::system
