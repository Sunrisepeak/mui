module omui.ui.base;

import std;
import omui.core;
import omui.view;

namespace omui {

using parts::mix;

namespace {

constexpr float item_h = 32, item_pad = 10, shortcut_gap = 24;
constexpr float more_size = 28;

}  // namespace

// ── menu ──

void Menu::mounted() {
    open_ = props.open ? 1 : 0;
    was_open_ = props.open;
}

void Menu::style(const Theme&, mlibs::layout::Style& s) const {
    s.display = props.open ? mlibs::layout::Display::flex : mlibs::layout::Display::none;
    s.direction = mlibs::layout::Direction::column;
    s.padding = Insets::all(4);
    s.min_width = mlibs::layout::pt(180);
    s.border = Insets::all(1);
}

void Menu::opened() {
    // The first item that can take focus takes it (menus are keyboard-first).
    for (NodeId c : services().children(node()))
        if (!services().get(c, "disabled").as_bool()) {
            services().focus(c);
            break;
        }
}

NodeId Menu::trigger() const {
    const NodeId parent = services().parent(node());
    NodeId before = parent;
    for (NodeId c : services().children(parent)) {
        if (c == node()) break;
        before = c;
    }
    return before;
}

void Menu::prop_changed(MenuProp p) {
    if (p != MenuProp::open || !attached()) return;
    services().restyle(node());
    services().invalidate_semantics(node());
    if (props.open == was_open_) return;
    was_open_ = props.open;
    if (props.open) {
        open_ = 0;
        open_ = 1;
        opened();
    } else {
        // Focus goes back to the menu's button.
        const NodeId anchor = trigger();
        services().focus(anchor);  // whose closing it is: another participant focusing the button holds nothing back
        emit_closed();
    }
}

void Menu::close() {
    if (!props.open) return;
    services().set(node(), "open", Value(false));  // the bound signal learns it; prop_changed does the rest
    if (props.open) {
        props.open = false;  // unbound: it is closed all the same
        prop_changed(MenuProp::open);
    }
}

ActResult Menu::dismiss(ActContext&) {
    close();
    return ActResult::done();
}

void Menu::paint(PaintContext& ctx) const {
    parts::raised(ctx, "medium", 8, static_cast<float>(std::clamp(open_, 0.0, 1.0)));
}

void Menu::semantics(SemanticsContext&, spec::SemanticNode& node) const { node.states.set(State::expanded, props.open); }

// ── item ──

void MenuItem::mounted() {
    label_.set_style("body");
    label_.set_text(props.text);
    shortcut_.set_style("caption");
    shortcut_.set_text(props.shortcut);
}

void MenuItem::prop_changed(MenuItemProp p) {
    if (p == MenuItemProp::text) label_.set_text(props.text);
    if (p == MenuItemProp::shortcut) shortcut_.set_text(props.shortcut);
    if (attached() && (p == MenuItemProp::text || p == MenuItemProp::shortcut)) services().invalidate_layout(node());
}

void MenuItem::style(const Theme& theme, mlibs::layout::Style& s) const {
    s.padding = {0, theme.scaled(item_pad), 0, theme.scaled(item_pad)};
    s.min_height = mlibs::layout::pt(theme.scaled(item_h));
}

Size MenuItem::measure(MeasureContext& m, std::optional<float>, std::optional<float>, mlibs::layout::Available, mlibs::layout::Available) {
    const Size t = label_.measure(m.services, m.services.theme().color("text"));
    float w = std::ceil(t.width);
    if (!props.shortcut.empty()) w += shortcut_gap + std::ceil(shortcut_.measure(m.services, m.services.theme().color("text_muted")).width);
    return {w, std::ceil(t.height)};
}

void MenuItem::paint(PaintContext& ctx) const {
    const Theme& th = ctx.theme;
    const bool off = props.disabled || ctx.state.disabled;
    const bool lit = !off && (ctx.state.hovered || ctx.state.focused || ctx.state.pressed);
    if (lit)
        ctx.list.fill_round_rect({0, 0, ctx.size.width, ctx.size.height}, CornerRadii::all(ctx.theme.corner("small", 4)),
                                 mrender::Paint::solid(ctx.state.pressed ? th.color("surface_pressed") : th.color("surface_variant")));
    const Color c = off ? th.color("text_disabled") : th.color("text");
    const Size t = label_.measure(ctx.services, c);
    label_.paint(ctx, {ctx.content.x, ctx.content.y + (ctx.content.height - t.height) / 2}, c);
    if (!props.shortcut.empty()) {
        const Color sc = th.color("text_muted");
        const Size s = shortcut_.measure(ctx.services, sc);
        shortcut_.paint(ctx, {ctx.content.right() - s.width, ctx.content.y + (ctx.content.height - s.height) / 2}, sc);
    }
}

void MenuItem::paint_over(PaintContext&) const {}  // the highlight shows focus

bool MenuItem::on_event(EventContext&, const InputEvent& e) {
    const auto* k = std::get_if<KeyEvent>(&e);
    if (!k || k->kind != KeyKind::down || (k->key != Key::down && k->key != Key::up && k->key != Key::home && k->key != Key::end))
        return false;
    // Up and Down walk the items, skipping disabled ones, round the ends.
    std::vector<NodeId> items;
    for (NodeId c : services().children(services().parent(node())))
        if (!services().get(c, "disabled").as_bool()) items.push_back(c);
    if (items.empty()) return true;
    auto it = std::ranges::find(items, node());
    std::size_t i = it == items.end() ? 0 : static_cast<std::size_t>(it - items.begin());
    services().focus(items[parts::stepped(k->key, i, items.size())]);
    return true;
}

void MenuItem::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.text;
    if (!props.shortcut.empty() && node.description.empty()) node.description = props.shortcut;
    if (props.disabled) node.states.set(State::disabled);
}

ActResult MenuItem::activate(ActContext&) {
    emit_activated();
    // Choosing closes the menu (its verb, if any, runs after this).
    services().set(services().parent(node()), "open", Value(false));
    return ActResult::done();
}

// ── more ──

void More::style(const Theme& theme, mlibs::layout::Style& s) const {
    s.width = s.height = mlibs::layout::pt(std::max(24.0f, theme.scaled(more_size)));  // a pointer finds it (WCAG 2.5.8)
    s.shrink = 0;
    s.when_folded = true;
}

void More::prop_changed(MoreProp) {
    if (attached()) services().invalidate_semantics(node());
}

NodeId More::list() const {
    for (NodeId child : services().children(node()))
        if (parts::segment(services(), child) == "list") return child;
    return {};
}

bool More::listed() const {
    const NodeId menu = attached() ? list() : NodeId{};
    return menu && services().get(menu, "open").as_bool();
}

void More::laid_out() {
    std::vector<Left> now;
    const auto gather = [&](this const auto& self, NodeId at) -> void {
        if (services().pressable(at)) {
            const Value label = services().get(at, "label"), text = services().get(at, "text");
            const std::string_view name = label.as_string().empty() ? text.as_string() : label.as_string();
            if (!name.empty()) now.push_back({services().path(at), std::string(name), services().state(at).disabled});
            return;
        }
        for (NodeId inside : services().children(at)) self(inside);
    };
    // Of what its row left out itself, and what those of the row that fold too did.
    const auto left_in = [&](this const auto& self, NodeId holder) -> void {
        for (NodeId child : services().children(holder)) {
            if (child == node()) continue;
            if (services().folded(child)) gather(child);
            else self(child);
        }
    };
    left_in(services().parent(node()));
    if (now == left_) return;
    left_ = std::move(now);
    if (left_.empty() && listed()) services().set(list(), "open", Value(false));
    services().recompose(node());
    services().invalidate_semantics(node());
}

std::vector<Element> More::compose() {
    std::vector<Element> items;
    for (const Left& one : left_)
        items.push_back(menu_item({.id = std::string(std::string_view(one.path).substr(one.path.rfind('/') + 1)),
                                   .disabled = one.disabled,
                                   .text = one.name,
                                   .on_activated = [this, path = one.path] {
                                       if (const NodeId it = services().find(path)) (void)services().perform(it, "activate", {});
                                   }}));
    return {menu({.id = "list", .label = props.label}, std::move(items))};
}

ActResult More::activate(ActContext&) {
    const NodeId menu = list();
    if (!menu || left_.empty()) return ActResult::fail("nothing is left out");
    services().set(menu, "open", Value(!listed()));
    services().invalidate_paint(node());
    return ActResult::done();
}

void More::paint(PaintContext& ctx) const {
    const Theme& theme = ctx.theme;
    const bool open = listed();
    if (open || ctx.state.hovered || ctx.state.pressed)
        ctx.list.fill_round_rect({0, 0, ctx.size.width, ctx.size.height}, CornerRadii::all(theme.corner("small", 4)).fitted(ctx.size),
                                 mrender::Paint::solid(theme.color(open ? "accent_subtle" : "surface_pressed")));
    const mrender::Paint ink = mrender::Paint::solid(theme.color(open || ctx.state.hovered ? "text" : "text_muted"));
    const Point middle{ctx.size.width / 2, ctx.size.height / 2};
    constexpr float dot = 3, apart = 5;
    for (const float x : {-apart, 0.0f, apart})
        ctx.list.fill_round_rect({middle.x + x - dot / 2, middle.y - dot / 2, dot, dot}, CornerRadii::all(dot / 2), ink);
}

void More::paint_over(PaintContext& ctx) const {
    if (ctx.state.focused && ctx.state.focus_visible) parts::focus_ring(ctx, {0, 0, ctx.size.width, ctx.size.height}, CornerRadii::all(ctx.theme.corner("small", 4)));
}

void More::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
    std::string names;
    for (const Left& one : left_) names += (names.empty() ? "" : "; ") + one.name;
    if (node.description.empty()) node.description = std::move(names);
    node.states.set(State::collapsible).set(State::expanded, listed());
}

}  // namespace omui
