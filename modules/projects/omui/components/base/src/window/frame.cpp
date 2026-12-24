module omui.ui.window;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;

namespace omui {  // names this file uses unqualified, from their owner
using mlibs::log::warn;
}

namespace omui {

using parts::mix;

namespace {

constexpr float standard_width = 46;  // a standard button: as wide as Windows' own
constexpr float traffic_size = 12;     // a circle's diameter
constexpr float traffic_gap = 8;
constexpr float edge_inset = 12;       // the buttons' distance from the title bar's ends (traffic)

// The texts the frame shows or names, as keys with the English text in the
// source catalog and Chinese beside it.
constexpr std::string_view messages_en = R"({"$format": "messages@1", "messages": {"window": {"minimize": "Minimize", "maximize": "Maximize", "restore": "Restore", "close": "Close", "tools": "Window tools"}}})";
constexpr std::string_view messages_zh_hans = R"({"$format": "messages@1", "messages": {"window": {"minimize": "最小化", "maximize": "最大化", "restore": "还原", "close": "关闭", "tools": "窗口工具"}}})";
constexpr std::string_view messages_zh_hant = R"({"$format": "messages@1", "messages": {"window": {"minimize": "最小化", "maximize": "最大化", "restore": "還原", "close": "關閉", "tools": "視窗工具"}}})";

std::string_view kind_name(CaptionButtonKind k) {
    switch (k) {
        case CaptionButtonKind::minimize: return "minimize";
        case CaptionButtonKind::maximize: return "maximize";
        case CaptionButtonKind::restore: return "restore";
        case CaptionButtonKind::close: break;
    }
    return "close";
}

// The traffic lights' colours (macOS's), and the grey of an inactive window's.
Color traffic_color(CaptionButtonKind k, bool active, const Theme& theme) {
    if (!active) return theme.color(theme.dark ? "#4b5563" : "#d1d5db");
    switch (k) {
        case CaptionButtonKind::close: return theme.color("#ff5f57");
        case CaptionButtonKind::minimize: return theme.color("#febc2e");
        case CaptionButtonKind::maximize:
        case CaptionButtonKind::restore: break;
    }
    return theme.color("#28c840");
}

mrender::Paint solid(Color c) { return mrender::Paint::solid(c); }

// A property of the frame's options as it is now.
double number(const Prop<double>& p, double fallback) { return p.is_set() ? untracked([&] { return p.source().current(); }).as_double(fallback) : fallback; }

}  // namespace

// ── window_frame ─────────────────────────────────────────────────────────

void WindowFrame::mounted() {
    active_ = window().active() ? 1 : 0;
    title_.set_text(props.title);
    title_.set_style("label");
    // The window's state decides the frame's shape and its buttons: what the
    // watch reads, it follows (the first run only subscribes).
    bool first = true;
    watch_ = Watch([this, first]() mutable {
        (void)window().state_name.get();
        (void)window().is_framework.get();
        (void)window().is_active.get();
        (void)window().is_transparent.get();
        (void)window().is_tiled.get();
        (void)window().tools_changes.get();
        if (std::exchange(first, false)) return;
        untracked([this] {
            services().restyle(node());
            services().recompose(node());
            services().invalidate_paint(node());
            tell_window();
        });
    });
    tell_window();
}

void WindowFrame::prop_changed(WindowFrameProp p) {
    if (p == WindowFrameProp::title) title_.set_text(props.title);
    if (!attached()) return;
    switch (p) {
        case WindowFrameProp::title: services().invalidate_paint(node()); break;
        case WindowFrameProp::radius:
        case WindowFrameProp::corners: services().invalidate_paint(node()); break;
        default:
            services().restyle(node());
            services().recompose(node());
            services().invalidate_paint(node());
            tell_window();
    }
}

void WindowFrame::restyle() {
    title_.set_style("label");
    if (attached()) tell_window();
}

bool WindowFrame::drawn() const { return window().framework_drawn(); }

float WindowFrame::shadow_reach(const WindowFrameProps& p) {
    const WindowState state = window().state();
    const bool none = state == WindowState::maximized || state == WindowState::fullscreen || window().tiled() || !window().transparent() ||
                      window().system_edge();
    return none ? 0.0f : static_cast<float>(std::max(0.0, p.shadow));
}

bool WindowFrame::square() {
    const WindowState state = window().state();
    return state == WindowState::maximized || state == WindowState::fullscreen || window().tiled() || window().system_edge() ||
           !window().transparent();  // an opaque window has nothing to show in a rounded corner
}

bool WindowFrame::buttons_at_start() const {
    return props.controls == WindowFrameControls::start || (props.controls == WindowFrameControls::system && window().controls_at_start());
}

bool WindowFrame::traffic() const {
    return props.look == WindowFrameLook::traffic || (props.look == WindowFrameLook::system && window().controls_at_start());
}

bool WindowFrame::has_buttons() const {
    return drawn() && props.controls != WindowFrameControls::none && window().state() != WindowState::fullscreen;
}

float WindowFrame::buttons_room() const {
    if (!has_buttons()) return 0;
    const Theme& theme = services().theme();
    const int count = 1 + (props.minimizable ? 1 : 0) + (props.maximizable ? 1 : 0);
    return traffic() ? 2 * edge_inset + static_cast<float>(count) * theme.scaled(traffic_size) + static_cast<float>(count - 1) * traffic_gap
                     : static_cast<float>(count) * theme.scaled(standard_width);
}

void WindowFrame::tell_window() {
    float start = 0, end = 0;
    (buttons_at_start() ? start : end) = buttons_room();
    // The host's tools are always at the end.
    if (const NodeId tools = services().find(services().path(node()) + "/tools"); tools != NodeId{}) end += services().bounds(tools).width;
    const bool moved = window().room_start() != start || window().room_end() != end;
    window().set_bar_room(start, end);
    if (moved && !props.bar) services().invalidate_paint(node());  // the title is placed in the room left
    if (WindowHost* host = window().host()) {
        host->set_shadow_reach(inset());
        if (!has_buttons() || !props.maximizable) host->set_maximize_button({});
    }
}

float WindowFrame::inset() const { return drawn() ? shadow_reach(props) : 0.0f; }

Insets WindowFrame::content_insets(const WindowFrameProps& p) {
    const float bar = static_cast<float>(std::max(0.0, p.title_bar));
    if (!window().framework_drawn()) return p.bar ? Insets{bar, 0, 0, 0} : Insets{};
    const float i = shadow_reach(p);
    const bool titled = p.bar || window().state() != WindowState::fullscreen;
    return {i + (titled ? bar : 0), i, i, i};
}

Rect WindowFrame::title_bar() const {
    if (!attached() || !titled()) return {};
    const Rect b = services().bounds(node());
    const float i = inset();
    return {i, i, std::max(0.0f, b.width - 2 * i), static_cast<float>(props.title_bar)};
}

bool WindowFrame::titled() const { return (drawn() || props.bar) && window().state() != WindowState::fullscreen; }

void WindowFrame::style(const Theme&, mlibs::layout::Style& s) const {
    s.direction = mlibs::layout::Direction::column;
    const float i = inset();
    // A bar is in the flow, as the first child; a title is painted above the content.
    const bool titled = drawn() && !props.bar && window().state() != WindowState::fullscreen;
    s.padding = {i + (titled ? static_cast<float>(props.title_bar) : 0), i, i, i};
}

void WindowFrame::paint(PaintContext& ctx) const {
    const Theme& t = ctx.theme;
    if (!drawn()) {
        // A native window: the system draws the frame; the bar keeps its surface.
        const Rect bar = title_bar();
        if (!props.bar || bar.height <= 0) return;
        ctx.list.fill_rect(bar, solid(t.color("surface_variant")));
        ctx.list.fill_rect({bar.x, bar.y + bar.height - 1, bar.width, 1}, t.color("border"), mrender::PixelAlign::device);
        return;
    }
    active_ = window().active() ? 1.0 : 0.0;
    const float active = static_cast<float>(active_);
    const float i = inset();
    const Rect edge{i, i, std::max(0.0f, ctx.size.width - 2 * i), std::max(0.0f, ctx.size.height - 2 * i)};
    const float r = square() ? 0 : static_cast<float>(std::max(0.0, props.radius));
    CornerRadii radii = CornerRadii::all(r).fitted({edge.width, edge.height});
    if (props.corners == WindowFrameCorners::top) radii.bottom_left = radii.bottom_right = 0;
    if (i > 0) {
        // Deeper for the active window, as the systems draw it.
        const Color shadow = t.color("#0f172a / 0.30");
        ctx.list.box_shadow(edge, radii, {0, i * 0.25f}, i * (0.6f + 0.4f * active), 0, Color{shadow.r, shadow.g, shadow.b, shadow.a * (0.55f + 0.45f * active)});
    }
    // The bar in its own colours, where the application has given it some (the scope `bar`), and nothing of the window's
    // under it: a round corner's half-covered pixels would show it.
    const Rect bar = title_bar();
    const Theme* const own = props.bar ? services().scope_theme("bar") : nullptr;
    const Theme& over = own ? *own : t;
    CornerRadii top = radii, under = radii;
    top.bottom_left = top.bottom_right = 0;
    if (bar.height > 0) under.top_left = under.top_right = 0;
    const Rect body{edge.x, edge.y + bar.height, edge.width, std::max(0.0f, edge.height - bar.height)};
    ctx.list.fill_round_rect(body, under, solid(t.color("background", Color::white())));
    if (bar.height > 0) {
        ctx.list.fill_round_rect(bar, top, solid(own ? over.color("surface_variant") : mix(t.color("surface_variant"), t.color("surface"), 1 - active)));
        if (!own) ctx.list.fill_rect({bar.x, bar.y + bar.height - 1, bar.width, 1}, t.color("border"), mrender::PixelAlign::device);
        if (!props.bar && !props.title.empty()) {
            const Color text = mix(t.color("text_muted"), t.color("text"), active);
            const Size s = title_.measure(ctx.services, text);
            // Centred on the window, as macOS and GNOME do; never under the buttons or the host's tools.
            const float start = untracked([] { return window().room_start(); }), end = untracked([] { return window().room_end(); });
            float x = bar.x + (bar.width - s.width) / 2;
            if (end > 0) x = std::min(x, bar.x + bar.width - end - s.width - 8);
            if (start > 0) x = std::max(x, bar.x + start + 8);
            title_.paint(ctx, {std::max(bar.x + 8, x), bar.y + (bar.height - s.height) / 2}, text);
        }
    }
    // The line round it: a bar of its own colours is its own edge.
    if (own) ctx.list.push_clip(body);
    ctx.list.stroke_round_rect({edge.x + 0.5f, edge.y + 0.5f, edge.width - 1, edge.height - 1}, radii, 1,
                               solid(mix(t.color("border"), t.color("border_strong"), active * 0.5f)), mrender::PixelAlign::device);
    if (own) ctx.list.pop_clip();
}

void WindowFrame::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.title;  // the window's name (S-6)
}

std::vector<Element> WindowFrame::compose() {
    std::vector<Element> out;
    const float i = inset();
    const float h = static_cast<float>(props.title_bar);
    // The host's own tools (window().set_tools): at the end of the bar, before the buttons there, in the bar's colours.
    if (const auto& build = window().tools(); build && titled()) {
        Element tools = row({.id = "tools", .height = Dim(h), .padding = Edges(0.0f, 8.0f), .gap = 4.0f, .align = "center"}, {build()});
        tools.prop("role", Source{Value("toolbar"), {}, {}});
        tools.prop("theme_scope", Source{Value("bar"), {}, {}});  // an application's own colours for its bar, where it has such a scope
        tools.prop("label", tr("window.tools"));
        tools.prop("position", Source{Value("absolute"), {}, {}});
        tools.prop("top", Source{Value(static_cast<double>(i)), {}, {}});
        tools.prop("right", Source{Value(static_cast<double>(i + (buttons_at_start() ? 0 : buttons_room()))), {}, {}});
        out.push_back(std::move(tools));
    }
    if (!has_buttons()) return out;
    const bool circles = traffic();
    const bool start = buttons_at_start();
    const std::string look = circles ? "traffic" : "standard";
    const bool active = window().active();
    auto button = [&](std::string id, std::string kind, std::string verb) {
        Element b;
        b.type = &component_type<CaptionButton>();
        b.id = std::move(id);
        b.prop("look", Source{Value(look), {}, {}});
        b.prop("active", Source{Value(active), {}, {}});
        b.prop("verb", Source{Value(std::move(verb)), {}, {}});
        // Its name in the person's language, following a change of language.
        b.prop("label", tr(std::format("window.{}", kind)));
        b.prop("kind", Source{Value(std::move(kind)), {}, {}});
        return b;
    };
    std::vector<Element> buttons;
    const std::string maximize = window().state() == WindowState::maximized ? "restore" : "maximize";
    if (props.minimizable) buttons.push_back(button("minimize", "minimize", "window.minimize"));
    if (props.maximizable) buttons.push_back(button("maximize", maximize, "window.toggle_maximize"));
    buttons.push_back(button("close", "close", "window.close"));
    // macOS's order at the start: close, minimize, maximize.
    if (start) std::ranges::rotate(buttons, buttons.end() - 1);
    Element bar = row({.id = "controls", .height = Dim(h), .gap = circles ? traffic_gap : 0.0f, .align = "center"}, std::move(buttons));
    bar.prop("theme_scope", Source{Value("bar"), {}, {}});
    // Lit to the frame's round corner, not past it.
    if (const double r = square() ? 0 : std::max(0.0, props.radius); !circles && r > 0)
        bar.prop("clip", Source{Value(true), {}, {}}).prop("radii", Source{Value(Value::List{Value(start ? r : 0.0), Value(start ? 0.0 : r), Value(0.0), Value(0.0)}), {}, {}});
    bar.prop("position", Source{Value("absolute"), {}, {}});
    bar.prop("top", Source{Value(static_cast<double>(i)), {}, {}});
    bar.prop(start ? "left" : "right", Source{Value(static_cast<double>(i + (circles ? edge_inset : 0))), {}, {}});
    out.push_back(std::move(bar));
    return out;
}

bool WindowFrame::on_event(EventContext& ctx, const InputEvent& e) {
    // A double click on the title bar maximizes, or restores, and a right click asks the system for the window's menu
    // (where the system does not do it itself); an element of a bar that can be operated keeps its own.
    const auto* p = std::get_if<PointerEvent>(&e);
    if (!p || !drawn() || !title_bar().contains(ctx.local)) return false;
    const bool twice = p->kind == PointerKind::down && p->button == MouseButton::left && p->clicks == 2 && props.maximizable;
    const bool menu = p->kind == PointerKind::up && p->button == MouseButton::right;
    if (!twice && !menu) return false;
    const Rect box = services().bounds(node());
    const Point at{box.x + ctx.local.x, box.y + ctx.local.y};
    if (!window_drags_at(services(), at)) return false;
    if (twice) (void)run("window.toggle_maximize");
    else (void)run("window.menu", Value{}.set("x", at.x).set("y", at.y));
    return true;
}

std::optional<WindowArea> WindowFrame::window_area(Point local, Size size) const {
    if (!drawn()) return std::nullopt;
    if (window().state() == WindowState::normal) {
        // The shadow's reach and `resize` in from the edge resize the window.
        const float reach = inset() + static_cast<float>(std::max(0.0, props.resize));
        const bool left = local.x < reach, right = local.x >= size.width - reach;
        const bool top = local.y < reach, bottom = local.y >= size.height - reach;
        // Corners reach further along the edges, as the systems' do.
        const float corner = reach + static_cast<float>(props.radius);
        const bool near_left = local.x < corner, near_right = local.x >= size.width - corner;
        const bool near_top = local.y < corner, near_bottom = local.y >= size.height - corner;
        if ((top && near_left) || (left && near_top)) return WindowArea::resize_top_left;
        if ((top && near_right) || (right && near_top)) return WindowArea::resize_top_right;
        if ((bottom && near_left) || (left && near_bottom)) return WindowArea::resize_bottom_left;
        if ((bottom && near_right) || (right && near_bottom)) return WindowArea::resize_bottom_right;
        if (top) return WindowArea::resize_top;
        if (bottom) return WindowArea::resize_bottom;
        if (left) return WindowArea::resize_left;
        if (right) return WindowArea::resize_right;
    }
    if (title_bar().contains(local)) return WindowArea::drag;
    return std::nullopt;
}

void WindowFrame::laid_out() { tell_window(); }

ActResult WindowFrame::run(std::string_view verb, Value args) {
    Envelope e = services().verbs().invoke(verb, Invocation{std::move(args), {}, {}, false});
    if (e.exit_code().value_or(1) == 0) return ActResult::done();
    for (const auto& r : e.records())
        if (r.kind == spec::RecordKind::error)
            if (const Value* text = r.body.get("text")) return ActResult::fail(std::string(text->as_string()));
    return ActResult::fail(std::format("{} did not run", verb));
}

ActResult WindowFrame::minimize(ActContext&) { return run("window.minimize"); }
ActResult WindowFrame::toggle_maximize(ActContext&) { return run("window.toggle_maximize"); }
ActResult WindowFrame::close(ActContext&) { return run("window.close"); }

// ── caption_button ───────────────────────────────────────────────────────

void CaptionButton::mounted() { hover_ = 0; }

void CaptionButton::laid_out() {
    if (props.kind != CaptionButtonKind::maximize && props.kind != CaptionButtonKind::restore) return;
    if (WindowHost* host = window().host()) host->set_maximize_button(services().bounds(node()));
}

std::string_view CaptionButton::verb() const noexcept {
    switch (props.kind) {
        case CaptionButtonKind::minimize: return "window.minimize";
        case CaptionButtonKind::maximize:
        case CaptionButtonKind::restore: return "window.toggle_maximize";
        case CaptionButtonKind::close: break;
    }
    return "window.close";
}

void CaptionButton::style(const Theme& theme, mlibs::layout::Style& s) const {
    if (props.look == CaptionButtonLook::traffic) {
        s.width = s.height = mlibs::layout::pt(theme.scaled(traffic_size));
    } else {
        s.width = mlibs::layout::pt(theme.scaled(standard_width));
        s.height = mlibs::layout::Length::percent(100);
    }
}

void CaptionButton::paint(PaintContext& ctx) const {
    const Theme& t = ctx.theme;
    hover_ = ctx.state.hovered || ctx.state.pressed ? 1.0 : 0.0;
    const float h = static_cast<float>(hover_);
    const Rect box{0, 0, ctx.size.width, ctx.size.height};
    const Point c = box.center();
    const bool close = props.kind == CaptionButtonKind::close;
    if (props.look == CaptionButtonLook::traffic) {
        const float r = std::min(box.width, box.height) / 2;
        Color fill = traffic_color(props.kind, props.active || h > 0, t);
        if (ctx.state.pressed) fill = mix(fill, Color::black(), 0.2f);
        ctx.list.fill_path(mrender::Path{}.add_circle(c, r), mrender::FillRule::nonzero, solid(fill));
        ctx.list.stroke_path(mrender::Path{}.add_circle(c, r - 0.25f), {.width = 0.5f}, solid(mix(fill, Color::black(), 0.18f)));
        if (h > 0) {
            // The glyph shows while the pointer is over it.
            const Color g = Color{0, 0, 0, 0.55f * h};
            const float k = r * 0.45f;
            mrender::Path p;
            switch (props.kind) {
                case CaptionButtonKind::close:
                    p.move_to({c.x - k, c.y - k}).line_to({c.x + k, c.y + k}).move_to({c.x + k, c.y - k}).line_to({c.x - k, c.y + k});
                    break;
                case CaptionButtonKind::minimize: p.move_to({c.x - k * 1.2f, c.y}).line_to({c.x + k * 1.2f, c.y}); break;
                case CaptionButtonKind::maximize:
                case CaptionButtonKind::restore:
                    p.move_to({c.x - k, c.y}).line_to({c.x + k, c.y}).move_to({c.x, c.y - k}).line_to({c.x, c.y + k});
                    break;
            }
            ctx.list.stroke_path(p, {.width = 1.2f, .cap = mrender::LineCap::round}, solid(g));
        }
    } else {
        const Color over = close ? t.color("danger") : t.color("surface_pressed");
        if (h > 0) ctx.list.fill_rect(box, Color{over.r, over.g, over.b, over.a * h * (ctx.state.pressed ? 1.0f : 0.85f)});
        const Color base = mix(t.color("text_muted"), t.color("text"), props.active ? 1.0f : 0.0f);
        const Color g = close ? mix(base, t.color("on_danger"), h) : base;
        const float k = t.scaled(5);
        const float x0 = std::round(c.x) + 0.5f, y0 = std::round(c.y) + 0.5f;
        mrender::Path p;
        switch (props.kind) {
            case CaptionButtonKind::minimize: p.move_to({x0 - k, y0}).line_to({x0 + k, y0}); break;
            case CaptionButtonKind::maximize: p.add_rect({x0 - k, y0 - k, 2 * k, 2 * k}); break;
            case CaptionButtonKind::restore:
                p.add_rect({x0 - k, y0 - k + 2, 2 * k - 2, 2 * k - 2});
                p.move_to({x0 - k + 2, y0 - k}).line_to({x0 + k, y0 - k}).line_to({x0 + k, y0 + k - 2});
                break;
            case CaptionButtonKind::close:
                p.move_to({x0 - k, y0 - k}).line_to({x0 + k, y0 + k}).move_to({x0 + k, y0 - k}).line_to({x0 - k, y0 + k});
                break;
        }
        ctx.list.stroke_path(p, {.width = 1}, solid(g));
    }
}

void CaptionButton::paint_over(PaintContext& ctx) const {
    if (ctx.state.focused && ctx.state.focus_visible) {
        const Rect box{0, 0, ctx.size.width, ctx.size.height};
        const float r = props.look == CaptionButtonLook::traffic ? std::min(box.width, box.height) / 2 : 0;
        parts::focus_ring(ctx, box, CornerRadii::all(r));
    }
}

void CaptionButton::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (!node.name.empty()) return;
    node.name = props.label.empty() ? translate(std::format("window.{}", kind_name(props.kind)), Value{}) : props.label;
}

ActResult CaptionButton::activate(ActContext&) {
    emit_activated();
    return ActResult::done();
}

Element window_bar(View bar, double height, double radius) {
    if (!std::ranges::any_of(bar.props, [](const auto& property) { return property.first == "grow"; })) bar.prop("grow", Source{Value(1.0), {}, {}});
    // As wide as its window, whatever it holds: what has no room in it is the bar's own to leave out.
    bar.prop("min_width", Source{Value(0.0), {}, {}}).prop("shrink", Source{Value(1.0), {}, {}});
    Element wrapper = row({.id = "bar", .height = Dim(static_cast<float>(height)), .align = "stretch", .clip = true}, {std::move(bar)});
    // Rounded as the frame's top corners, so that what the bar paints stays inside them.
    wrapper.prop("radii", derive([radius] {
        const Window& shown = window();
        (void)shown.state_name.get();
        (void)shown.is_framework.get();
        (void)shown.is_tiled.get();
        (void)shown.is_transparent.get();
        if (!shown.framework_drawn() || WindowFrame::square()) return Value{};
        const double r = std::max(0.0, radius);
        return Value(Value::List{Value(r), Value(r), Value(0.0), Value(0.0)});
    }));
    return wrapper;
}

Element window_frame(WindowFrameOptions options, View bar, std::vector<Element> content, std::source_location where) {
    const WindowFrameProps fallback;
    content.insert(content.begin(), window_bar(std::move(bar), number(options.title_bar, fallback.title_bar), number(options.radius, fallback.radius)));
    options.bar = true;
    return window_frame(std::move(options), std::move(content), where);
}

FramedWindow::FramedWindow(Runtime& runtime, WindowFrameOptions options, std::string slot) : runtime_(&runtime), slot_(std::move(slot)) {
    mount(runtime, std::move(options), std::nullopt);
}

FramedWindow::FramedWindow(Runtime& runtime, WindowFrameOptions options, View bar, std::string slot) : runtime_(&runtime), slot_(std::move(slot)) {
    mount(runtime, std::move(options), std::move(bar));
}

void FramedWindow::mount(Runtime& runtime, WindowFrameOptions options, std::optional<View> bar) {
    // The properties the insets come from, as the frame will have them.
    props_.shadow = number(options.shadow, props_.shadow);
    props_.title_bar = number(options.title_bar, props_.title_bar);
    props_.radius = number(options.radius, props_.radius);
    if (options.corners.is_set() && untracked([&] { return options.corners.source().current(); }).as_string() == "top") props_.corners = WindowFrameCorners::top;
    props_.bar = bar.has_value();
    std::vector<Element> content;
    if (bar) {
        options.bar = true;
        content.push_back(window_bar(std::move(*bar), props_.title_bar, props_.radius));
    }
    runtime.mount_beneath("window", window_frame(std::move(options), std::move(content)));
    watch_ = Watch([this] {
        (void)window().state_name.get();
        (void)window().is_framework.get();
        (void)window().is_transparent.get();
        (void)window().is_tiled.get();
        const Insets insets = WindowFrame::content_insets(props_);
        const float r = WindowFrame::square() || !window().framework_drawn() ? 0.0f : static_cast<float>(std::max(0.0, props_.radius));
        const float under = props_.corners == WindowFrameCorners::top ? 0.0f : r;
        untracked([&] { runtime_->set_slot_insets(slot_, insets), runtime_->set_window_corners({r, r, under, under}); });
    });
}

FramedWindow::~FramedWindow() {
    watch_.dispose();
    runtime_->set_slot_insets(slot_, {}), runtime_->set_window_corners({});
    runtime_->unmount("window");
    window().set_bar_room(0, 0);
    if (WindowHost* host = window().host()) {
        host->set_shadow_reach(0);
        host->set_maximize_button({});
    }
}

void register_window_components() {
    register_type(component_type<WindowFrame>());
    register_type(component_type<CaptionButton>());
    static const bool texts = [] {
        Languages& l = languages();
        for (auto [tag, json] : {std::pair{"en", messages_en}, {"zh-Hans", messages_zh_hans}, {"zh-Hant", messages_zh_hant}})
            if (auto loc = mlibs::i18n::Locale::parse(tag))
                if (auto r = l.add_messages(*loc, json, std::format("omui.ui.window.{}.messages.xdef.json", tag)); !r)
                    for (const auto& d : r.error()) warn("{}", d.text());
        return true;
    }();
    (void)texts;
}

}  // namespace omui
