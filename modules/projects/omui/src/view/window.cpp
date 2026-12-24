module omui.view;

import std;
import omui.core;

namespace omui {

namespace {

constexpr std::array<std::string_view, 4> state_names{"normal", "maximized", "minimized", "fullscreen"};

// What can be operated keeps the pointer: its actions other than reading.
bool operable(const spec::SemanticNode& n) {
    return std::ranges::any_of(n.actions, [](const spec::ActionDesc& a) { return a.effect != Effect::read; });
}

}  // namespace

std::string_view name(WindowState s) noexcept { return state_names[static_cast<std::size_t>(s)]; }

Window::Window()
    : state_name(signal(std::string("normal"))), is_active(signal(true)), is_closing(signal(false)), is_framework(signal(false)),
      is_transparent(signal(true)), is_shown(signal(true)), is_tiled(signal(false)),
      bar_room(signal(Value{}.set("start", 0.0).set("end", 0.0))), tools_changes(signal(0)) {}

void Window::attach(WindowHost* host, Verbs& verbs) {
    host_ = host;
    is_framework.set(host && host->framework_drawn());
    auto add = [&](std::string name, std::string summary, std::function<void(WindowHost&, const Value&)> fn) {
        if (verbs.find(name)) return;
        (void)verbs.add({name, std::move(summary), Effect::reversible, "", {}}, [this, fn = std::move(fn)](const Value& args) -> VerbResult {
            if (!host_) return std::unexpected(std::string("no window: the interface is not shown in one"));
            fn(*host_, args);
            return Value{};
        });
    };
    add("window.minimize", "Minimize the window", [](WindowHost& h, const Value&) { h.minimize(); });
    add("window.toggle_maximize", "Maximize the window, or restore it", [](WindowHost& h, const Value&) { h.toggle_maximize(); });
    add("window.fullscreen", "Show the window fullscreen ({\"on\": false} leaves it)", [](WindowHost& h, const Value& a) {
        h.set_fullscreen(a.get("on") ? a.get("on")->as_bool(true) : true);
    });
    add("window.close", "Close the window (the application may keep it to save first)", [](WindowHost& h, const Value&) { h.request_close(); });
    if (!verbs.find("window.menu"))
        (void)verbs.add({"window.menu", "Show the system's menu of the window at a point ({\"x\", \"y\"})", Effect::reversible, "",
                         {{"x", "number"}, {"y", "number"}}},
                        [this](const Value& args) -> VerbResult {
                            if (!host_) return std::unexpected(std::string("no window: the interface is not shown in one"));
                            const Value* x = args.get("x");
                            const Value* y = args.get("y");
                            if (!host_->show_menu({static_cast<float>(x ? x->as_double() : 0), static_cast<float>(y ? y->as_double() : 0)}))
                                return std::unexpected(std::string("this system has no menu of a window"));
                            return Value{};
                        });
    if (!verbs.find("window.frame"))
        (void)verbs.add({"window.frame", "Draw the window's frame in the interface ({\"framework\": true}) or have the system draw it",
                         Effect::reversible, "", {{"framework", "bool"}}},
                        [this](const Value& args) -> VerbResult {
                            if (!host_) return std::unexpected(std::string("no window: the interface is not shown in one"));
                            const bool on = args.get("framework") ? args.get("framework")->as_bool(true) : !host_->framework_drawn();
                            if (!host_->set_framework_drawn(on)) return std::unexpected(std::string("this window cannot change who draws its frame"));
                            is_framework.set(host_->framework_drawn());
                            return Value(host_->framework_drawn());
                        });
}

void Window::set_state(WindowState s) { state_name.set(std::string(name(s))); }
void Window::set_active(bool active) { is_active.set(active); }
void Window::set_closing(bool closing) { is_closing.set(closing); }
void Window::set_transparent(bool transparent) { is_transparent.set(transparent); }
void Window::set_shown(bool shown) {
    if (is_shown.peek() != shown) is_shown.set(shown);
}
void Window::set_tiled(bool tiled) {
    if (is_tiled.peek() != tiled) is_tiled.set(tiled);
}
void Window::set_tools(std::function<View()> build) {
    tools_ = std::move(build);
    tools_changes.set(tools_changes.peek() + 1);
}
void Window::set_bar_room(float start, float end) {
    Value next = Value{}.set("start", static_cast<double>(start)).set("end", static_cast<double>(end));
    if (bar_room.peek() != next) bar_room.set(std::move(next));
}

WindowState Window::state() const {
    const std::string s = state_name.peek();
    for (std::size_t i = 0; i < state_names.size(); ++i)
        if (state_names[i] == s) return static_cast<WindowState>(i);
    return WindowState::normal;
}
bool Window::active() const { return is_active.peek(); }
bool Window::closing() const { return is_closing.peek(); }
bool Window::framework_drawn() const { return is_framework.peek(); }
bool Window::transparent() const { return is_transparent.peek(); }
bool Window::shown() const { return is_shown.peek(); }
bool Window::tiled() const { return is_tiled.peek(); }
float Window::room_start() const {
    const Value* s = bar_room.get().get("start");
    return s ? static_cast<float>(s->as_double()) : 0.0f;
}
float Window::room_end() const {
    const Value* e = bar_room.get().get("end");
    return e ? static_cast<float>(e->as_double()) : 0.0f;
}

namespace {
thread_local Window* scoped = nullptr;
}

Window& window() {
    if (scoped) return *scoped;
    thread_local Window w;
    return w;
}

WindowScope::WindowScope(Window& window) noexcept : before_(std::exchange(scoped, &window)) {}
WindowScope::~WindowScope() { scoped = before_; }

bool window_drags_at(const Services& services, Point p) {
    // The runtime is the one implementation of Services (runtime.cppm).
    const Runtime& rt = static_cast<const Runtime&>(services);
    return window_area_at(rt, p, rt.size()) == WindowArea::drag;
}

WindowArea window_area_at(const Runtime& rt, Point p, Size size, float margin) {
    // From the deepest node out: whether something under the point can be
    // operated, is marked to drag, or is a frame that says what it is.
    bool operated = false, marked = false, framed = false;
    std::optional<WindowArea> frame;
    for (NodeId n = rt.hit_test(p); rt.valid(n); n = rt.parent(n)) {
        const ComponentType& type = rt.type(n);
        if (type.window_area && !framed) {
            framed = true;
            const Rect b = rt.bounds(n);
            frame = type.window_area(rt.instance_of(n, type), {p.x - b.x, p.y - b.y}, {b.width, b.height});
        }
        if (framed) continue;
        if (!operated && operable(rt.semantic_node(n))) operated = true;
        if (!operated && rt.get(n, "window_area").as_string() == "drag") marked = true;
    }
    const auto resizing = [](WindowArea a) { return a != WindowArea::client && a != WindowArea::drag; };
    if (window().state() != WindowState::normal && frame && resizing(*frame)) frame = WindowArea::client;
    // A frame's edges resize, whatever reaches them; without a frame, the window's do.
    if (frame && resizing(*frame)) return *frame;
    if (!framed && window().state() == WindowState::normal && margin > 0) {
        const bool left = p.x < margin, right = p.x >= size.width - margin, top = p.y < margin, bottom = p.y >= size.height - margin;
        if (top && left) return WindowArea::resize_top_left;
        if (top && right) return WindowArea::resize_top_right;
        if (bottom && left) return WindowArea::resize_bottom_left;
        if (bottom && right) return WindowArea::resize_bottom_right;
        if (top) return WindowArea::resize_top;
        if (bottom) return WindowArea::resize_bottom;
        if (left) return WindowArea::resize_left;
        if (right) return WindowArea::resize_right;
    }
    if (operated) return WindowArea::client;
    if (frame) return *frame;
    return marked ? WindowArea::drag : WindowArea::client;
}

}  // namespace omui
